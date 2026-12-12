## Purpose

Defines how ECM-R captures the game's live Direct3D 9 renderer during startup so that audio and overlay initialization reliably occur, and how startup failures are diagnosed. It protects against the game creating its renderer before ECM-R is ready to observe it.

## ADDED Requirements

### Requirement: Renderer capture armed before settings I/O
ECM-R SHALL arm the live D3D9 renderer capture during bootstrap before it performs settings, playlist, or translation loading, so that settings disk I/O does not delay observation of the game's renderer creation.

#### Scenario: Slow settings load does not delay capture
- **WHEN** ECM-R starts with a large playlist or a slow disk and the game creates its D3D9 renderer while settings are still loading
- **THEN** the renderer creation is observed and the live callbacks (factory, device, frame) are received

#### Scenario: Capture armed stage precedes settings stage in the log
- **WHEN** a session starts with `log_level = debug`
- **THEN** the log shows the renderer-armed stage before the settings-loaded stage

#### Scenario: Normal startup still reaches audio before the game's system init
- **WHEN** the game starts normally
- **THEN** the call-site, factory, device, and frame callbacks are logged before `NFSU2 system-init hook reached` and `Audio initialization started` follows the first frame

### Requirement: First-frame runtime initialization waits for loaded settings
ECM-R SHALL NOT initialize audio, input overlay, menus, or the ImGui backends until settings and localization have finished loading. A frame callback received earlier SHALL NOT permanently skip initialization and SHALL NOT fail the renderer; initialization SHALL be attempted again on a later frame.

#### Scenario: Frame callback arrives before settings finish
- **WHEN** a live frame callback arrives while settings are still loading
- **THEN** audio, overlay, and hotkeys are not initialized on that frame, no error is logged, and the renderer is not disabled

#### Scenario: Initialization completes after settings finish
- **WHEN** settings loading completes after an earlier frame callback was deferred
- **THEN** the next frame callback initializes audio, overlay, and hotkeys exactly once with the loaded configuration

#### Scenario: Deferred frames do not trip the watchdog
- **WHEN** frame callbacks are observed but initialization is deferred waiting for settings
- **THEN** the renderer-callback watchdog treats the renderer as observed and does not disable audio

### Requirement: Existing runtime behavior is preserved after startup
The startup ordering change SHALL NOT alter playback, playlist, hotkey, overlay, persistence, or filename behavior once initialization completes.

#### Scenario: Playback and context behavior unchanged
- **WHEN** a session starts and transitions through frontend, loading, and racing states
- **THEN** playlist context selection, loading-screen music stop, manual/game pause handling, and chyron gating behave as before the change

#### Scenario: First-chyron hotkey lockout unchanged
- **WHEN** a session starts
- **THEN** hotkeys remain locked until the first startup chyron has appeared and disappeared once

#### Scenario: Configuration and filenames unchanged
- **WHEN** the plugin starts with an existing `ecm-r.x86.ini`
- **THEN** the INI, translation bundles, log file, and `bass.dll` are read from and written to the same paths with the same keys as before

### Requirement: Startup stages and watchdog failures are diagnosable
ECM-R SHALL log bootstrap stage timing relative to module attach, covering at least: attach, renderer armed, settings loaded, hooks enabled, first renderer callback, and game system init. When the renderer-callback watchdog disables audio, the failure message SHALL include elapsed time since attach and whether the game's system init had already been reached, in addition to which callbacks were observed.

#### Scenario: Stage timing logged in a good session
- **WHEN** a session starts normally with `log_level = debug`
- **THEN** each listed stage is logged with a millisecond offset from module attach

#### Scenario: Watchdog failure carries timing context
- **WHEN** no live renderer callback is observed within the watchdog window
- **THEN** the error message lists the observed callbacks, elapsed time since attach, and whether the game's system init was reached, audio is disabled for the session, and ECM-R stays loaded

#### Scenario: Diagnostics do not log per frame
- **WHEN** a session runs for an extended period
- **THEN** stage timing and watchdog messages are emitted once per startup, not per tick or per frame
