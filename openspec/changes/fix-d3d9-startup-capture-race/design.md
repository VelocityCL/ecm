## Context

See `proposal.md` for motivation. Current startup (`src/app/main.cpp`):

1. `DllMain` (`DLL_PROCESS_ATTACH`) creates a detached worker thread running `OnAttach` → `OnAttachImpl`: `AllocConsole`, `freopen`, `logger::init()`, then `init()`.
2. `init()`: `MH_Initialize` → NFSU2 memory patches and `sys_init` jump (`0x0057EDA3`), `NFSU2_MainLoop` jump (`0x005811E4`), package-load `MH_CreateHook` (`0x00537980`, enabled later) → **`settings::init()`** (INI parse/migration, `localization::init`, hotkeys, playlist enumeration + `[trax]` sync, possible INI rewrite) → renderer selection: `impl::d3d9::init()` patches the `SPEED2.EXE` `Direct3DCreate9` import slot (or the `GetProcAddress` slot fallback) → `MH_EnableHook(MH_ALL_HOOKS)` → `arm_renderer_callback_watchdog()` (30 s; on expiry sets `global::shutdown`).
3. The game thread later calls `Direct3DCreate9` → `hkDirect3DCreate9CallSite` → factory capture → `CreateDevice` hook → device hooks (`Reset`/`Present`/`EndScene`, each created and enabled individually). The first frame callback runs `initialize_runtime()` in `d3d9_impl.cpp`, which calls `audio::init()`, `input::init_overlay()`, `menus::init()`, then the ImGui backends. `initialize_runtime()` returns early without side effects when already initialized or shut down, and `render_frame()` calls it on every frame, so an early return is naturally retried next frame. `render_frame()` also sets `global::renderer_callback_seen` before calling it.

Evidence (log of failing session): arm stage and `MinHook hooks enabled` at 14:37:25, `system-init hook reached` at 14:37:26, no call-site/factory/device/frame callback, watchdog error at 14:37:55. The only way a patched IAT slot never sees a call that later never happens is that the call already happened before the patch. A device created before the patch cannot be enumerated through public D3D9 API (documented limit), so recovery is out of scope; the fix is to shrink the window.

Relevant `GameFlowState`: only `None` (startup). Later states, playlist context mapping, loading-screen stop, pause union, and chyron rules are unchanged.

## Goals / Non-Goals

**Goals:**
- Arm the D3D9 capture as early as practical on the worker thread, before settings I/O.
- Prevent the first frame from initializing audio/overlay against unloaded settings/localization once capture moves earlier.
- Leave a log trail that tells future bug reports whether the game's renderer creation preceded ECM-R's arm.

**Non-Goals:**
- No change to audio, playlist, pause, chyron, hotkey, overlay, persistence, or BASS behavior after init.
- No renderer-recovery path, no new hook addresses, no popup on watchdog failure, no change to the Kiero D3D10/D3D11/OpenGL branches beyond keeping them compiling.

## Decisions

### D1. Arm renderer immediately after `MH_Initialize`, before memory patches and `settings::init()`
Move the `GetModuleHandleA("d3d9.dll")` / `impl::d3d9::init()` block (and the Kiero fallback selection) from after `settings::init()` to right after `MH_Initialize()`. Keep the `MH_EnableHook(MH_ALL_HOOKS)` and watchdog arming at the end of `init()` (they only affect the package-load hook and the watchdog timing); individual D3D9 hooks are already enabled by their own bind helpers.
- Why: smallest change that removes the dominant variable-length cost (disk I/O, ~dozens of files, possible INI rewrite) from the window.
- Alternative: reorder only settings relative to arming but leave patches first. Rejected: patches are cheap but there is no reason to keep them ahead of the arm; arming first also keeps the "renderer armed" stage earliest.
- Non-D3D9 branches (Kiero D3D10/11/OpenGL) use the same relocated block; `renderer_hooks_armed` failure still sets `global::shutdown` after the move, now logged before settings. The `UNIVERSAL` game branch is untouched.

### D2. Retryable "settings ready" gate in the first-frame init
Add `global::settings_ready` (`std::atomic_bool`, defined next to `renderer_callback_seen` in `global.hpp`/`global.cpp`), set with release ordering right after `settings::init()` returns in `init()`. In `initialize_runtime()` (and the equivalent first-frame init in the D3D10/D3D11/OpenGL impls for consistency), return early when `!global::settings_ready.load(acquire)`, placed before any `fail_renderer`, `hwnd` capture, or `audio::init()` call, with no log output per frame.
- Why: with D1, a frame callback can theoretically arrive while `settings::init()` runs. `audio::init()` uses `localization::format` for BASS error popups and reads `audio::ingame_movie_muting`; `menus::init()`/`input::init_overlay()` read hotkeys and language. Deferral preserves identical post-init behavior.
- Because `render_frame()` already sets `renderer_callback_seen` before calling `initialize_runtime()`, deferred frames satisfy the watchdog (per spec scenario "Deferred frames do not trip the watchdog").
- Alternative: take a mutex held by `init()` during settings. Rejected: blocks the game's render thread for the duration of disk I/O and risks stutter; an atomic flag defers cheaply.
- Alternative: delay arming until after settings (status quo). Rejected: that is the bug.
- Failure case: if `settings::init()` never completes (exception/crash), init never runs; the crash filter handles the crash path and the watchdog is already satisfied. Accepted; unchanged from the crash path today.

### D3. Stage-timing diagnostics and richer watchdog message
Record an attach tick (e.g. `GetTickCount64` / `steady_clock` captured at the top of `DllMain` or `OnAttachImpl`) in `global`. Log one `debug`-level line per stage with ms offset: attach, renderer armed, settings loaded, hooks enabled, first renderer callback (first call to `render_frame`/first-frame log), `sys_init` reached. Extend the watchdog error with elapsed ms since attach and `sys_init=reached|not reached` (reading `global::sys_init`; only read for diagnostics).
- Why: the failing-log hypothesis cannot be proven from current output; this data lets a future log show whether the game's `sys_init` ran before the arm.
- Constraint: one line per stage per startup; no per-frame/per-tick logging (matches existing logging policy). Logging from `sys_init_` runs on the game thread; keep the existing `log_debug` there and append the offset.
- Alternative: user popup on watchdog failure. Rejected for this change (see proposal non-goals).

### D4. Pre-thread (DllMain) arming evaluated, deferred
Patching the import slot synchronously in `DllMain` before `CreateThread` would remove the residual window (thread start + `AllocConsole` + `freopen` + `logger::init`). Not adopted initially: `find_import_slot` resolves imports via `GetProcAddress`/module lookups and logs, which is unsafe under loader lock, and splitting a quiet patch-only path is a larger change with its own risk. Decision: ship D1–D3, use D3 timing from real logs to decide whether a follow-up change is justified. Implementation tasks include documenting this decision in `docs/application-context.md`.

## Risks / Trade-offs

- [Residual race remains between `DllMain` and the arm] → D3 timing shows its size; D4 is the follow-up if logs still show late arming.
- [Hooks enabled earlier overlap worker-thread setup (MinHook calls from game thread and worker concurrently)] → MinHook serializes its API internally; individual D3D9 bind helpers already run on the game thread today; verify no shared non-atomic state (`oCreateDevice`, provider pointer) is read before it is written (the provider is stored before the slot patch).
- [`MH_EnableHook(MH_ALL_HOOKS)` failure after arming calls `impl::d3d9::cleanup()` while the game may already be inside a hook] → same hazard exists today; keep cleanup semantics, log it, and do not widen it. Confirm cleanup remains safe with callbacks already captured.
- [Deferred init never runs if `settings_ready` is not set on an error path in `settings::init()`] → set the flag on all `init()` paths after `settings::init()` returns, including the failure path that sets `shutdown` (shutdown still blocks init, so no behavior change).
- [Reordering the Kiero (non-D3D9) branch alters when `renderer_hooks_armed` failure is logged] → behavior-equivalent; verify logs and shutdown behavior.
- [Cannot reproduce race deterministically] → validation relies on many cold starts, slow-disk/large-playlist runs, and log review; do not claim fix proof from a single clean run.

## Validation (summary; details in tasks.md)

`generate.bat` then `msbuild build\ECM-R.sln /t:Overlay /p:Configuration=Release /p:Platform=Win-x86 /m`. In-game: repeated cold starts with `log_level = debug`; confirm renderer-armed stage precedes settings stage and the call-site callback precedes `system-init hook reached`; large playlist/slow disk; frontend → loading → racing transitions, overlay (F11), hotkeys (F8/F9/F10), first-chyron lockout, loading-screen stop, pause/resume.

## Canonical files

`src/app/main.cpp`, `src/app/hook/impl/d3d9_impl.cpp` (+ header), `src/app/hook/impl/d3d10_impl.cpp`, `d3d11_impl.cpp`, `opengl3_impl.cpp` (gate only), `src/app/global.hpp`, `src/app/global.cpp`, `docs/application-context.md`, `CHANGELOG.md`.
