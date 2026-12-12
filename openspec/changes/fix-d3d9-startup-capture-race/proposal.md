## Why

Intermittently the game starts and is fully playable but ECM-R never plays music for the whole session. A debug log from a failing session (`14:37:25`) shows the SPEED2.EXE `Direct3DCreate9` import hook armed, `system-init hook reached`, and 30 s later the watchdog error `Renderer live callback was not observed within 30 seconds; call-site=not observed, factory=not observed, device=not observed, frame=not observed`, which sets `global::shutdown` and disables audio until the game restarts. In good sessions the call-site, factory, `CreateDevice`, and `EndScene` callbacks all arrive within the same second as `MinHook hooks enabled`, before `system-init hook reached`.

The most likely cause is a startup race: the game thread calls `Direct3DCreate9` before the ECM-R worker thread patches the import slot. Today the worker runs `settings::init()` (INI parse, playlist enumeration of dozens of files, translation load, possible INI rewrite, all disk I/O) before `impl::d3d9::init()` arms the hook, so the window is wider than needed. A device created before the patch cannot be recovered safely (no public D3D9 enumeration API), so the mitigation is to arm earlier, not to recover later.

## What Changes

- Arm the D3D9 renderer capture (import-slot patch) in the worker thread immediately after MinHook initialization, before `settings::init()` and before any other disk I/O, instead of after settings load.
- Keep the first-frame runtime init (`audio::init()`, `input::init_overlay()`, `menus::init()`, ImGui backends) gated until settings and localization have finished loading. The gate must be retryable on later frames so a frame callback arriving while settings are loading neither skips init permanently nor reads unloaded state.
- Make the renderer watchdog and the arm stage diagnosable: log bootstrap stage timing (ms since module attach) for attach, renderer armed, settings loaded, hooks enabled, first callback, and `sys_init`; include elapsed time and whether `sys_init` was already reached in the watchdog failure message.
- Evaluate (and document the decision in design) patching the import slot before the worker thread starts; do not adopt it unless the loader-lock risk is shown to be acceptable.
- Update `docs/application-context.md` lifecycle and hook-map sections and `CHANGELOG.md`.

Non-goals:
- The black-screen-at-launch case (reproduced without ECM-R; not an ECM-R defect).
- Starting music while `GameFlowState` is `None` before `sys_init` (cosmetic, not requested).
- Rapid skip/restart track behavior seen in unrelated logs.
- A user-facing popup/notification when the watchdog disables audio (would steal focus mid-session and needs new translation keys; log diagnostics only for now).
- Recovering from a device created before the patch.
- Any change to runtime filenames, INI keys, `[trax]` handling, hotkeys, or BASS loading.

## Capabilities

### New Capabilities
- `d3d9-renderer-startup-capture`: bootstrap ordering and gating requirements so the live D3D9 capture is armed before settings I/O, first-frame runtime init waits for loaded settings, and startup stages/failures are diagnosable.

### Modified Capabilities
<!-- None: openspec/specs/ has no existing capability for renderer startup. -->

## Impact

- Code: `src/app/main.cpp` (`init()` ordering, watchdog message, stage timing), `src/app/hook/impl/d3d9_impl.cpp` and its header (retryable settings-ready gate in `initialize_runtime`), `src/app/global.hpp`/`global.cpp` (settings-ready flag and attach timestamp), possibly `src/utils/logger/logger.hpp` (none expected).
- Affected states: `GameFlowState::None` only (startup window); no change to later transitions, playlist context, loading-screen stop, pause union, or chyron rules.
- Hooks: `Direct3DCreate9` import slot (`SPEED2.EXE`), `CreateDevice`/`Reset`/`Present`/`EndScene` live hooks, `sys_init` (`0x0057EDA3`), `NFSU2_MainLoop`, package-load hook enable timing. No new hook addresses.
- Persisted settings: none changed; `settings::init()` content and INI migration unchanged, only its position in startup order.
- Overlay flows: overlay/hotkey initialization still happens at first frame after audio init; first-chyron lockout unchanged.
- Docs: `docs/application-context.md`, `CHANGELOG.md`.
- Risk: MEDIUM (startup ordering across threads). Complexity: MODERATE.

## Changelog classification

- Base/target branch: `main` (current HEAD is `main`).
- The live D3D9 capture shipped in `## [v0.6.0-alpha]` on `main`, so it exists in the base branch.
- Planned entry under `## [Unreleased]` → `### Fixed`: fixed intermittent permanently silent sessions caused by arming the D3D9 capture after settings I/O; renderer capture now armed before settings load with first-frame init gated on loaded settings. Rationale: regression/bug of functionality already present in `main`, not an in-progress feature.
- No `### Added` or `### Changed` entry planned; the stage-timing diagnostics are part of the same fix.
