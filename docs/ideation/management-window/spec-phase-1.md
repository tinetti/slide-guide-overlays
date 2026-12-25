# Implementation Spec: Management Window - Phase 1

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

Add a WebView2 window ("Slide Guide") to the existing exe. It runs on its own STA thread with its own message loop, so dragging it, its menus and web view startup never stall the main loop that draws overlays and sends telemetry.

**Threading rule:** only the main thread touches `g_cfg`, `ir_session`, team state, overlays and picojson (its number format is a process-wide global that `encodeBody` swaps, `TeamTelemetry.cpp:68`). The window thread handles opaque UTF-8 strings: it queues JSON commands from the page, and forwards JSON state from the main loop to the page.

**Order matters.** Build and prove `tests/sim-pc.sh` first, against a minimal window. If a real click can't be driven in the logged-in desktop session, stop and report; every later check depends on it.

The console goes away (`SubSystem` Windows, `EntryPointSymbol` `mainCRTStartup`, so `int main()` stays). stdout goes to `%TEMP%\slide-guide-overlays.log`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **WebView2 page inside the existing exe** — rejected: hand-drawn Direct2D, WinUI 3, or plain Win32 controls. The approved picture-based design. The cost is a loader DLL, a missing-runtime message and a small message protocol.
- **Everyday controls only** — rejected: toggles only, or every setting. Covers what teammates need without exposing tuning values.
- **No console, and X hides to the tray** — rejected: X exits, or keep the console. Overlays must keep running while racing.
- **"See what you're switching" design** — rejected: Windows settings style, or compact button box. Clearest for someone who doesn't know what slip angle looks like.
- **Commit WebView2.h and the 195 KB WebView2Loader.dll (SDK 1.0.4443.33, with its license), load the DLL at run time, embed the page in the exe** — rejected: the static library. It is 11.5 MB in git.
- **Separate window thread** — rejected: run the main loop from a timer while the window is dragged. A timer covers dragging only.
- **Check the status text automatically, using test packets** — rejected: no check. A blank or stuck status would have passed every criterion.
- **John does the acceptance walkthrough** — rejected: unaided teammate trial. User's choice.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke toggles` (page-only work: open `ui/panel.html` in a browser on the Mac; without `window.chrome.webview` it shows sample state)

**Playground**: the Sim PC (`john@skytech.local`, Windows 11, PowerShell 5.1, WebView2 runtime present) through `tests/sim-pc.sh`.

**Why this approach**: the code only builds and runs on Windows, and the risk is in real window behavior.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `tests/sim-pc.sh` | Mac side: sync the working tree, run a subcommand on the Sim PC, return its exit code |
| `tests/sim-pc.ps1` | Windows side: build, unit, smoke, installer |
| `tests/smoke.ps1` | UI smoke cases, run in the logged-in desktop session |
| `ControlPanel.h` | Window thread interface |
| `ControlPanel.cpp` | Window, WebView2 hosting, tray icon |
| `PanelMessages.h` | Command and state types |
| `PanelMessages.cpp` | Parse and validate commands, build state JSON (no window or iRacing dependencies) |
| `ui/panel.html` | The page, one self-contained file |
| `webview2/WebView2.h` | Vendored SDK header |
| `webview2/WebView2Loader.dll` | Vendored x64 loader |
| `webview2/LICENSE.txt` | SDK license |

### Modified Files

| File Path | Changes |
| --- | --- |
| `main.cpp` | Single instance, log file, start/stop the window, drain commands, publish state |
| `util.h` | `HRCHECK` also shows a message box before exiting |
| `TeamTelemetry.h` | Declare `team_isSetUp()` and `team_teammateName()` |
| `TeamTelemetry.cpp` | Define `team_isSetUp()` (key not empty) and `team_teammateName()` (name of `drivingPeer( g_peers, nowSec() )`, or empty) |
| `app.rc` | Embed `ui/panel.html` as `RCDATA` |
| `iron.vcxproj` | New files, Windows subsystem, copy the loader DLL to the output folder |
| `iron.vcxproj.filters` | New files |
| `tests/telemetry-tests.vcxproj` | Add `PanelMessages.cpp` |
| `tests/telemetry_tests.cpp` | Panel message tests |
| `installer/build-installer.ps1` | Loader DLL in `$binFiles` |
| `installer/setup.ps1` | Loader DLL in `$Files`; "exit from the tray icon" prompt |
| `installer/uninstall.ps1` | Same prompt; remove the WebView2 data folder with the settings |
| `installer/README.txt` | Window and tray instead of a console |
| `README.md` | Same |
| `CLAUDE.md` | Window architecture, threading rule, log location, test commands |

## Implementation Details

### Sim PC test runner (do this first)

**Overview**: `tests/sim-pc.sh <build|unit|installer|smoke CASE>`, run from the repo root on the Mac.

1. `SIM_PC` defaults to `john@skytech.local`. Use `ssh -o BatchMode=yes -o ConnectTimeout=10`.
2. Sync the **working tree**, not HEAD, because checks run before the phase commit: `git ls-files -co --exclude-standard`, skipping deleted files, tarred with `COPYFILE_DISABLE=1`. Ignored files (keys, config) must never be sent. Extract to a dedicated folder, `C:\Users\john\slide-guide-ci`. Remove stale sources there but keep `x64\` for incremental builds. Never touch John's own checkout.
3. Every subcommand builds first, so a stale exe can't pass. MSBuild: `C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe`.
4. `smoke` runs `smoke.ps1` in John's desktop session: SSH processes run outside it. Register a temporary scheduled task with an `Interactive` logon principal, run it, wait with a timeout (120 s), read a result file, unregister it.
5. Exit non-zero on SSH failure, build failure, timeout, or a missing result file. Fail with a plain message if nobody is logged in, `iRacingSim*` is running, or `slide-guide-overlays` is already running. **Never stop a process the script did not start.**

   John may be logged in over Remote Desktop, where `Win32_ComputerSystem.UserName` is empty. Detect the login with `quser` (an `Active` session for john) instead, and run the task in that session. Report a `Disc` session as "Remote Desktop is disconnected", because window capture doesn't work there.

Remote quoting is fragile: copy `.ps1` files over and run `powershell -NoProfile -ExecutionPolicy Bypass -File ... < /dev/null`. No `&&` in PowerShell 5.1. Keep `.ps1` files ASCII-only.

`smoke.ps1` starts the exe with a new temp working directory holding a seeded `config.json` (a writable working directory keeps the app out of `%APPDATA%`, `main.cpp:156`). It sets `WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=--remote-debugging-port=9333 --remote-allow-origins=*`, then drives the page over the DevTools protocol (`ClientWebSocket`, `Runtime.evaluate`, `element.click()`).

**Feedback loop**:
- **Playground**: a minimal window with one switch.
- **Experiment**: run once with a correct assertion (exit 0) and once with `SMOKE_FORCE_FAIL=1`, which flips one assertion (exit non-zero). Unplugging the host (`SIM_PC=nobody@invalid`) must also fail.
- **Check command**: `tests/sim-pc.sh smoke toggles`

### Window thread (`ControlPanel`)

```cpp
void panel_start();                              // create the thread and show the window
void panel_setState( const std::string& json );  // main thread: latest state for the page
bool panel_poll( std::string& json );            // main thread: next command from the page or tray
void panel_stop();                               // close the window, remove the tray icon, join
extern const char* const PANEL_WINDOW_CLASS;     // "SlideGuidePanel"
```

1. On the thread: `CoInitializeEx` (STA), then `SetThreadDpiAwarenessContext(PER_MONITOR_AWARE_V2)`. Set it for this thread only; making the process DPI aware would move and resize everyone's overlays.
2. Title "Slide Guide", app icon, fixed width, client size 560 x 720 scaled by DPI and clamped to the work area. The page scrolls if it doesn't fit. Handle `WM_DPICHANGED`.
3. Load `WebView2Loader.dll` by full path from the exe's folder (not the search path, the working directory is user-writable). Get `CreateCoreWebView2EnvironmentWithOptions`.
4. Data folder: `%LOCALAPPDATA%\SlideGuideOverlays\WebView2`. Not beside the exe (Program Files is read-only) and not in the settings folder (`Config.cpp:45` watches it recursively, so browser writes would cause constant reloads).
5. Load the page with `NavigateToString` from the resource. Turn off default context menus, the status bar and zoom. Block other navigations and new windows.
6. `WebMessageReceived` pushes the JSON onto a mutex-guarded queue. `panel_setState` stores the string and posts a message; the window thread calls `PostWebMessageAsJson`, and resends the latest state when the page finishes loading.
7. `WM_CLOSE` hides the window and calls `Close()` on the controller, releasing the environment so the browser processes exit. Showing it again recreates the web view.
8. Tray icon: left click opens, right click shows Open and Exit. Re-add it on the `TaskbarCreated` message. Exit queues the same `{"cmd":"exit"}` as the page.
9. If the loader or runtime is missing, show one message box from the window thread: what is missing, that overlays and hotkeys still work, and an offer to open `https://developer.microsoft.com/microsoft-edge/webview2/`. Keep the tray icon.
10. On `ProcessFailed`, recreate the web view once if the window is visible.

**Feedback loop**:
- **Playground**: `tests/smoke.ps1` case `window`.
- **Experiment**: hide and show 3 times; start a second copy while hidden and while visible; set `WEBVIEW2_BROWSER_EXECUTABLE_FOLDER` to a missing folder to simulate no runtime.
- **Check command**: `tests/sim-pc.sh smoke window`

### Messages (`PanelMessages`)

**Pattern to follow**: `decodePacket` in `TeamTelemetry.cpp` (strict type checks, return false on anything unexpected)

```cpp
struct PanelCommand { enum Type { Toggle, Exit } type; std::string overlay; bool on = false; };
struct PanelState {
    std::string iracing;    // "disconnected", "connected" or "driving"
    bool teamSetUp = false;
    std::string teammate;   // UTF-8, empty when nobody is driving
    std::vector<std::pair<std::string,bool>> overlays;
};
bool        parsePanelCommand( const std::string& json, PanelCommand& out );
std::string panelStateJson( const PanelState& s );
```

Commands: `{"cmd":"toggle","overlay":"OverlaySlipAngleRemote","on":true}` and `{"cmd":"exit"}`. Accept only the two known overlay names. The state must never contain the team key.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp`, tests written first.
- **Experiment**: valid toggle for each overlay; unknown command; unknown overlay; `"on":"yes"`; missing fields; non-object JSON; invalid JSON; a teammate name with quotes, `<` and non-ASCII characters.
- **Check command**: `tests/sim-pc.sh unit`

### Main loop

1. Before anything else, take the mutex `Local\SlideGuideOverlays`. If it exists, find `PANEL_WINDOW_CLASS` (retry for 2 s, the first copy may still be starting), call `AllowSetForegroundWindow`, post the show message, and exit 0.
2. Send stdout to `%TEMP%\slide-guide-overlays.log`, truncated at start and unbuffered. Replace the console text about closing "this console window".
3. Once per loop, drain `panel_poll`. A toggle does what the hotkey does today: set `enabled`, `g_cfg.save()`, `handleConfigChange()`. Read the value with `getBool` first, because `setBool` needs the section to exist. Use `enabledByDefault()` for the default. Exit follows the exit hotkey's path, including saving pending VR nudges.
4. Build the state at most 4 times a second and call `panel_setState` only when the string changes. Teammate name comes from `team_teammateName()`. Don't use `team_viewedDriver`: since PR #8 it falls back to this PC's own echoed telemetry, which would name the user as their own teammate.
5. Call `panel_stop()` before the overlays are deleted.

### Page (`ui/panel.html`)

Dark slate, taken from the app icon. Colors: ground `#2a303b`, recessed `#222731`, plot `#11141a`, text `#f4f6f8`, secondary text `#b9c2cf`, control border `#7b8697`, front `#ff8000`, rear `#3d8bff`. Font: `"Segoe UI Variable Text","Segoe UI",sans-serif`. Sentence case. Native inputs.

Layout, top to bottom:

1. Status: a 21 px line and a secondary line.
2. My slip angle: a 118 px high SVG picture (centerline, orange and blue curves) on the plot color, with name, "Orange is the front, blue is the rear" and a switch underneath.
3. Teammate's slip angle: the same, with a status line.
4. A recessed footer with "Exit Slide Guide". Phase 2 adds rows here.

Each picture, caption and switch is one `<label>` around an `<input type="checkbox" role="switch">`. When off, the picture is gray at 40% opacity. White switch track with a slate knob when on; outlined when off. 3 px `#3d8bff` focus outline. Respect `prefers-reduced-motion`.

| State | Main line | Secondary line |
| --- | --- | --- |
| disconnected | iRacing isn't running | Start iRacing and your overlay appears when you're on track |
| connected | iRacing connected | Your overlay appears when you're on track |
| driving | On track | Your overlay is showing (or "Your overlay is switched off") |

Teammate line: "{name} is driving now"; "No teammate is driving, so this shows your own data" while `iracing` is `driving`; "No teammate is driving" otherwise; or "Team sharing isn't set up on this PC" when `teamSetUp` is false.

Write names with `textContent` only: they arrive over the network. Add a CSP meta tag that allows only inline style and script. State from the app always wins; a click sends a command and the next state confirms it.

### Installer and docs

1. The DLL goes in `$binFiles` (`build-installer.ps1:28`) **and** `$Files` (`setup.ps1:45`). `iron.vcxproj` copies it to `$(OutDir)`, where `$binFiles` is read from.
2. The app-running prompt in both scripts says: right-click the Slide Guide icon near the clock and choose Exit, then click Retry. Closing the window no longer ends the process.
3. `sim-pc.sh installer` builds the package without a key or per-person config, checks the staged files include the DLL, and checks every packaged app file is in `$Files`.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `parsePanelCommand`, `panelStateJson`, existing codec tests |

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | Cases `toggles`, `status`, `window` |

- **toggles**: click each switch, wait for `enabled` to change in `config.json`; edit `config.json`, wait for the switch to follow.
- **status**: assert "iRacing isn't running". Seed a throwaway test `team_key` with `relay_host` 127.0.0.1 and a free port, act as the relay, and send signed packets (wire format v1, `docs/ideation/team-telemetry-relay/spec-phase-1.md`) with `driving` true. Assert the name appears, then clears within 3 s of the packets stopping. The fake relay's teammate must use a different name from the seeded `team_name`, because packets carrying the user's own name are treated as the user's own. Never use the real key.
- **window**: no `ConsoleWindowClass` window belongs to the process; the log exists in `%TEMP%`; an `msedgewebview2` child exists while open and none 5 s after closing; the process, its overlay window (Teammate overlay switched on, see note) and tray icon (`Shell_NotifyIconGetRect`) remain; a second start exits and shows the first; page `devicePixelRatio` equals `GetDpiForWindow`/96; no `*.WebView2` folder beside the exe; Exit ends the process; a simulated missing runtime shows the message and the process stays alive.

Note: with iRacing closed no overlay window exists until phase 2, because `canEnableWhileDisconnected()` is false. In phase 1 check only the process and tray icon; phase 2 adds the overlay check.

### Manual Testing

- [ ] Drag the window for 10 s while an overlay runs: the overlay keeps moving.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Loader DLL or runtime missing | One message box with a download link; overlays, hotkeys and tray keep working |
| Invalid command from the page | Ignore it and log one line |
| Fatal DirectX error | `HRCHECK` logs, shows a message box, exits |
| Log file can't be opened | Continue without a log |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Window thread | Shutdown deadlock | Joining while the thread sends a message to the main thread | App won't exit | Post, never send, between threads; process pending creation callbacks before joining |
| Window thread | Callback after close | Window hidden while the web view is still being created | Crash or stray processes | Check a generation counter in the callback; close a controller that arrives late |
| Single instance | Second copy during startup | Double-clicking the shortcut | Nothing seems to happen | Retry `FindWindow` for 2 s |
| State | Stale status | Page loads after the last change | Blank status | Resend the latest state when navigation completes |
| Config | Reload loop | Log or browser data written to the settings folder | Constant reloads | `%TEMP%` and `%LOCALAPPDATA%`; the smoke case checks for it |
| Smoke | False pass | Stale exe, or the result file missing | Broken build looks fine | Build first; missing result is a failure |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke toggles
tests/sim-pc.sh smoke window
tests/sim-pc.sh installer
```

There is no linter or CI in this repo. Phase commits must include `docs/ideation/management-window/spec-phase-1.md` in the body.

## Rollout Considerations

- **Rollback plan**: revert the branch. `config.json` keeps its format, so older builds still read it.
