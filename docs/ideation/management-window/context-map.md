# Context Map: management-window

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Static scout from the Mac. Nothing was built or run. Not verified: Sim PC reachability, a logged-in desktop session there, the WebView2 runtime, the MSBuild path, and that WebView2 SDK 1.0.4443.33 can be downloaded.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | `spec-phase-1.md` names 11 new and 15 modified files with a concrete change for each. All 15 modified files exist, and the edit points are listed below. |
| Pattern familiarity | ready | Read `decodePacket` (`TeamTelemetry.cpp:137-205`), the main loop and hotkey paths (`main.cpp:131-147`, `236-364`), the test harness, the `CopyFileToFolders` pattern in `xr_layer/xr_layer.vcxproj:87-98`, and the installer scripts. The repo has no WebView2, tray or STA thread precedent, so `ControlPanel` follows the spec's numbered steps. |
| Dependency awareness | ready | Consumers of `HRCHECK`, `TeamTelemetry.h`, `$binFiles`, `$Files`, `Wait-Closed` and the console text were found by grep (see Dependencies). |
| Edge case coverage | ready | The spec's Failure Modes and Error Handling tables, plus the code-derived cases under Risks. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `smoke status`, `smoke toggles`, `smoke window`, `installer`. The runner does not exist yet and is the first deliverable. If a real click can't be driven in the desktop session, stop and report. |

## Key Patterns

- `TeamTelemetry.cpp:105-205` - `decodePacket` with its `getNum`/`getObj` helpers. Parse with `picojson::parse( v, first, last, &err )`, reject on error or non-object, `find` each key and check `is<T>()` before `get<T>()`, fill a local struct, and assign `out` only on success. `get<T>()` on the wrong type throws (`picojson.h:381`). The helpers are file-static, so `PanelMessages.cpp` can't reuse them directly.
- `main.cpp:339-356` - the hotkey toggle: `setBool`, then `g_cfg.save()`, then `handleConfigChange( overlays, status )`. Panel toggles do the same.
- `main.cpp:300-306` - exit path: save if `vrNudged`, then `quit = true`. The panel and tray Exit must share this behavior.
- `main.cpp:366-372` - shutdown: delete overlays, then `team_shutdown()`. `panel_stop()` goes before the deletes.
- `TeamTelemetry.cpp:626-638` - `team_viewedDriver`, the shape to copy for `team_teammateName()`. Use `drivingPeer( g_peers, nowSec() )` instead of `viewedPeer`, which falls back to this PC's own echo (`:276-280`). `g_key`, `g_peers` and `nowSec` are private to this file.
- `tests/telemetry_tests.cpp` - `CHECK` macro (`:15`), one `static void test_*()` per topic, each called from `main()`. `test_reject` (`:151`) is the model for command rejection. Non-ASCII text is written as `\x` byte escapes.
- `xr_layer/xr_layer.vcxproj:87-98` - `CopyFileToFolders` with `DeploymentContent` true and `DestinationFolders` `$(OutDir)`. Use this for `webview2\WebView2Loader.dll` in `iron.vcxproj`.
- `installer/build-installer.ps1:28-40` and `installer/setup.ps1:45-46,134` - the two file lists that must agree.
- `app.rc` - one line, `1 ICON "icon\\app.ico"`. Add an `RCDATA` line with the same escaped-backslash paths. The tray and window icon is resource 1.

## Dependencies

- `main.cpp` - entry point, no consumers. Its overlay names are the config section names: `OverlaySlipAngleFrontRear` (default on) and `OverlaySlipAngleRemote` (`enabledByDefault()` false, `OverlaySlipAngleRemote.h:17`). Debug builds add a third overlay, `OverlayDebug`, so publish only the two known names.
- `util.h:38-43` (`HRCHECK`) - used by `Overlay.cpp` (20 uses) and `OverlayDebug.cpp` (1), all on the main thread. `util.h` is also included through `Config.h` and `iracing.h` into the test project, but the macro is not expanded there.
- `TeamTelemetry.h` - consumed by `main.cpp`, `OverlaySlipAngleRemote.h`, `TeamTelemetry.cpp`, `tests/telemetry_tests.cpp`. The new functions are additive.
- `iron.vcxproj` - in `slide-guide-overlays.sln` with `xr_layer` and `tests`. x64 link settings are at `:125-129` (Debug) and `:141-148` (Release). The solution builds x64 only; the Win32 configurations already lack `ws2_32`/`bcrypt`, and the vendored loader is x64.
- `tests/telemetry-tests.vcxproj:78-87` - explicit source list; add `..\PanelMessages.cpp`. It stays a console program.
- `installer/setup.ps1:114-118` and `installer/uninstall.ps1:31-35` (`Wait-Closed`) - each is called for both iRacing and the app. Only the app prompt should mention the tray icon.
- `config.json` - read and written through `g_cfg`; the format does not change.
- Console wording to update: `main.cpp:217`, `README.md:46` (also "just copy the executable" at `:44`, which now needs the DLL beside it, and "hotkeys displayed during startup" at `:56`), `CLAUDE.md:102,116,117,207`. `installer/README.txt` has no console text but needs the window and tray described.

## Conventions

- **Naming**: PascalCase files at the repo root; `module_verb` free functions (`ir_tick`, `team_init`, so `panel_start`); `g_` globals, `m_` members; file-local helpers are `static` or in an anonymous namespace.
- **Formatting**: 4 spaces, Allman braces, spaces inside parentheses `f( x )`, `#pragma once`, LF line endings, ASCII source.
- **Imports**: system headers first, then quoted local headers. In `TeamTelemetry.cpp`, `winsock2.h` comes before `windows.h`.
- **Error handling**: `bool` returns plus one `printf` line; `HRCHECK` only for fatal DirectX calls. WebView2 failures must not use `HRCHECK`, because overlays have to keep running.
- **Types**: plain structs with default member initializers; `Microsoft::WRL::ComPtr`; the projects use the MultiByte character set, so call `W` APIs explicitly.
- **Build**: toolset v145, static CRT, `PICOJSON_USE_RVALUE_REFERENCE=0`. New files are added by hand to `iron.vcxproj` and `.filters`.
- **Testing**: assert-style executable, exit code 0 or 1. No linter or CI.
- **PowerShell**: 5.1, ASCII only, `$ErrorActionPreference = 'Stop'`, no `&&`.
- **Commits**: the phase commit body must include `docs/ideation/management-window/spec-phase-1.md`.

## Risks

**Environment, check first**
- `tests/sim-pc.sh` depends on SSH to `john@skytech.local`. Project notes say that host name's key was not yet in `known_hosts`, so `BatchMode=yes` may fail on host verification. Report that rather than disabling the check.
- The WebView2 files are not in the repo and must be fetched from the NuGet package. Confirm the version, license and x64 loader. No ignore rule blocks committing them.

**Threads and shutdown**
- `HRCHECK` calls `exit(1)`, which runs static destructors. A static `std::thread` that is still joinable would then call `std::terminate`. Account for this in how `ControlPanel` stores its thread.
- Dragging an overlay in edit mode runs a modal loop on the main thread (`Overlay.cpp:72-93`), so panel commands wait until the drag ends. This is existing behavior; never have the window thread block on the main thread.
- The main loop is paced by `waitForData(16)` in `ir_tick()` (`iracing.cpp:379`), so throttle state publishing by time, not frame count.

**Text and JSON**
- `toWide` in `util.h:103` widens byte by byte and corrupts UTF-8. Use `MultiByteToWideChar( CP_UTF8, ... )` for `PostWebMessageAsJson` and the page, and `CP_UTF8` in the other direction for received messages.
- picojson passes UTF-8 bytes through and does not escape `<`. That is safe only because the page uses `textContent`.
- `NavigateToString` raises its own navigation event. The handler that blocks other navigations must let that one through.

**Config**
- `setBool` throws if the section is missing (`Config.cpp`, `m_pj[component].get<object>()`), so call `getBool` first, as the spec says.
- When `config.json` fails to parse, `load()` returns before clearing `m_hasChanged`, so the main loop retries and prints the error every pass. With a log file, a bad edit makes the log grow continuously. Smoke edits should write complete UTF-8 files without a BOM.
- `telemetry-latency.log` is still written to the working directory and does trigger a reload about every 30 s while driving. This already happens; don't add more writers there.

**Smoke tests**
- The team key is used as raw text bytes, not hex-decoded (`TeamTelemetry.cpp:374-378`, `18-34`). The fake relay must compute HMAC-SHA256 with the same ASCII bytes.
- The app sends its 1 Hz keepalive only when it has a name (`sendPacket`, `:496`), so seed `General.team_name`. The keepalive's source address is where the fake relay replies.
- Fake packets need `v`, `name`, a strictly increasing `seq`, and complete `slip` and `geom` objects, and must not be echoes. A teammate counts as driving for 1 s after the last packet (`isDriving`, `:250`), so send several per second.
- With iRacing closed no overlay window exists in Release: both slip overlays inherit `canEnableWhileDisconnected()` false. Phase 1 checks only the process and tray icon, as the spec notes.
- The log path in `%TEMP%` is shared by every copy. Take the mutex before opening the log, so a second start doesn't truncate the first copy's log.

**Runner and installer**
- Incremental builds compare timestamps. Make sure synced files, including `ui/panel.html` (which reaches the exe only through `app.rc`), actually trigger a rebuild, or a stale page could pass.
- `git ls-files -co --exclude-standard` includes any untracked file that isn't ignored. This worktree has no secrets today; keep it that way before syncing.
- `build-installer.ps1` tolerates a missing git repo (version shows `nogit`), but it rejects paths containing spaces. `C:\Users\john\slide-guide-ci` is fine.
- `uninstall.ps1:77-83` offers to delete settings only if the `%APPDATA%` folder exists. The WebView2 folder in `%LOCALAPPDATA%\SlideGuideOverlays` can exist without it, so handle that case.

**Decision log check**: no contradictions found. The code confirms the cited reasons at `Config.cpp:45` (recursive watch), `TeamTelemetry.cpp:68` (shared number format) and `main.cpp:156` (writable working directory). The WebView2 file sizes were not checked.
