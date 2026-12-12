## 1. Branch and baseline

- [x] 1.1 Log the active branch and target/base branch (`main`) per AGENTS.md §10; if on `main`, create `dev_d3d9_startup_race`, otherwise stay on the authorized branch. Verify with `git branch --show-current`.
- [x] 1.2 Re-read `src/app/main.cpp` `init()`, `src/app/hook/impl/d3d9_impl.cpp` (`init`, `initialize_runtime`, `render_frame`), and the D3D10/D3D11/OpenGL first-frame inits; confirm line references in `design.md` still match and record any drift in the PR notes.

## 2. Shared state and timing helpers

- [x] 2.1 Add `global::settings_ready` (`std::atomic_bool`, default `false`) and an attach timestamp to `src/app/global.hpp`/`global.cpp`; verify the project compiles with the declarations and definitions in both files.
- [x] 2.2 Capture the attach timestamp at the top of the worker bootstrap (`OnAttachImpl`) and add a small helper that formats "ms since attach" for log lines; verify via a debug log line showing a plausible small offset for the attach stage.

## 3. Reorder bootstrap (main.cpp)

- [x] 3.1 Move the renderer selection/arming block (D3D9 live capture and the Kiero D3D10/D3D11/OpenGL fallback, including the `renderer_hooks_armed` failure → `global::shutdown`) to immediately after `MH_Initialize()` and before the NFSU2 patches and `settings::init()`; verify with `log_level = debug` that "Renderer selected" precedes "Bootstrap stage: loading settings" and the `NFSU2 memory patches installed` line.
- [x] 3.2 Keep `MH_EnableHook(MH_ALL_HOOKS)`, its failure/cleanup path, and `arm_renderer_callback_watchdog()` at the end of `init()`; verify the package-load hook is still created and enabled and the watchdog is still armed only for the live D3D9 path.
- [x] 3.3 Set `global::settings_ready` (release) immediately after `settings::init()` returns, on every path that continues past it; verify with a debug "settings loaded" stage log.
- [x] 3.4 Add one `debug` stage log line (with ms offset) each for: attach, renderer armed, settings loaded, hooks enabled, and `sys_init` reached (extend the existing `sys_init_` line); verify exactly one line per stage per session and none per frame/tick.
- [ ] 3.5 Extend the watchdog error message with ms since attach and `sys_init=reached|not reached`, keeping the existing call-site/factory/device/frame fields and the fail-closed behavior; verify by forcing the watchdog (e.g. temporarily point the slot patch off in a local-only test build) and inspecting the message, then revert the test hack.

## 4. Gate first-frame init (renderers)

- [x] 4.1 In `d3d9_impl.cpp` `initialize_runtime()`, return early without logging or failing when `!global::settings_ready`, before the `hwnd` capture, `fail_renderer`, and `audio::init()`; verify by code inspection that `render_frame()` still sets `renderer_callback_seen` before calling it and that a deferred frame is retried on the next frame.
- [x] 4.2 Apply the same early return to the first-frame init in `d3d10_impl.cpp`, `d3d11_impl.cpp`, and `opengl3_impl.cpp` for consistency; verify all four compile and the init sequence (`audio::init()` then overlay/menus then backends) is otherwise unchanged.
- [ ] 4.3 Optionally add a temporary local-only artificial delay in `settings::init()` to force a frame callback during settings load; verify no error is logged, init runs once on a later frame with loaded settings, and the watchdog does not fire. Remove the delay before commit.

## 5. Documentation and changelog

- [x] 5.1 Update `docs/application-context.md` (Runtime Lifecycle, hook map, known boundaries): renderer armed before settings I/O, `settings_ready` gate on first-frame init, stage timing diagnostics, and the documented decision to defer pre-thread (`DllMain`) arming. Verify the doc matches the code and add no unrelated edits.
- [x] 5.2 Add to `CHANGELOG.md` under `## [Unreleased]` → `### Fixed`: fixed intermittent sessions with no custom music caused by arming the D3D9 capture after settings I/O; renderer capture is now armed before settings load, first-frame init waits for loaded settings, and the watchdog failure message and startup stages are logged with timing. Classification rationale: the live D3D9 capture shipped in `v0.6.0-alpha` on `main`, so this is a bug in base-branch functionality. Verify the entry sits in the existing Unreleased section without disturbing other entries.
- [x] 5.3 Check `README.md`, `CONFIGURATION.MD`, and `BUILDING.md` for startup-order claims; update only if inaccurate. Verify with a read-through (no INI keys or filenames change).

## 6. Validation

- [x] 6.1 Run `.\generate.bat` then `msbuild build\ECM-R.sln /t:Overlay /p:Configuration=Release /p:Platform=Win-x86 /m`; verify a clean Release | Win-x86 build and the deployed `.asi`, `ecm-r.x86.ini`, `bass.dll`, and `ecm-r/translations/en.ini` + `es.ini` layout.
- [x] 6.2 Run at least 20 cold starts of NFSU2 with `log_level = debug`; verify in every log that "renderer armed" precedes "settings loaded" and the call-site callback precedes `system-init hook reached`, and that no session ends with the watchdog error. Record the stage timings.
- [ ] 6.3 Repeat with a large playlist and, if available, a slow disk or cold cache; verify the same ordering and that music starts.
- [ ] 6.4 In-game regression pass: frontend → loading → racing → frontend; verify playlist context switching, loading-screen music stop/resume, pause/resume (hotkey and overlay), intro-movie and `IG_PlayMovie` muting, overlay toggle (F11), hotkeys (F8/F9/F10), first-chyron lockout, and language switching all behave as before.
- [x] 6.5 Run `openspec validate "fix-d3d9-startup-capture-race" --type change --strict` and `git diff --check`; verify both pass.
- [ ] 6.6 Do not claim the race is fixed from a single clean run; record the number of cold starts and outcomes in the PR notes and call out the residual `DllMain`-to-arm window if any session still shows a late arm.
