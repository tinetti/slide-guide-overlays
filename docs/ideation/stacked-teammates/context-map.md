# Context Map: stacked-teammates

**Phase**: 2 (menu and window controls; extends the phase 1 map)
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-stacked-teammates`. Line numbers are for HEAD a9db612 (2026-12-25), before any phase 2 change.

## Current state: read this first

- **Phase 1 is committed** (a9db612). Its implementation notes say the leftover iRacing mapping on the Sim PC was gone on the third build, and that `smoke stack` passed twice along with every other validation command. The older "blocked" text in the run records is history.
- **Phase 2 has not been started.** No code for the button, the menu or the `stack` command exists yet. `OverlaySlipAngleRemote` is still in 15 files (list under Dependencies).
- The only uncommitted files are four untracked run records, `docs/ideation/stacked-teammates/run-2026-12-25*.html` and `.json`. Decide on them deliberately when committing.
- The commit body must include `docs/ideation/stacked-teammates/spec-phase-2.md`.
- This scout only read files. It did not build, run tests or contact the Sim PC.

## Gates

| Gate | Phase 2 | Evidence | Phase 1 |
| --- | --- | --- | --- |
| Scope clarity | ready | The spec names 25 files to modify and 1 to delete, each with a concrete change. All were found, and the places to edit are listed below. A few small additions the spec doesn't list are under "Gaps in the spec". | ready |
| Pattern familiarity | ready | Read `parsePanelCommand`, `showTrayMenu`, the command queue, the main loop's command switch, `windowProc`, the row drawing, the page and the smoke helpers. | ready |
| Dependency awareness | ready | Every reference to the removed overlay, `viewedPeer` and `team_viewedDriver` was searched; consumers are listed below. | ready |
| Edge case coverage | ready | Concrete list below, including several the spec doesn't mention. | ready |
| Test strategy | ready | Commands are in the spec and the runner exists. The menu's mouse and `GetMenuItemRect` parts are new to this repo and unproven. | ready |

## Gaps in the spec (decide these while building)

1. **A `StackedTeammates` section of the wrong type crashes the app on the first choice.** `Config::setString` (`Config.cpp:217`) goes through `getOrInsertComponent` (229), whose `get<picojson::object>()` throws `std::runtime_error` on a type mismatch (`picojson.h:99-103`). Nothing in `main()` catches it. `getStringMap` and `remove` already tolerate it, and `Test-Stack` starts with `"StackedTeammates":[1]`, so this input is expected. `Config.cpp` is not in the spec's file list, but fixing it there (replace a non-object section) is the smallest root fix. Add a check to `test_config_lists` (`tests/telemetry_tests.cpp:502`).
2. **`giveFocusToIracing` is `static` in `main.cpp:156`**, but step 8 needs it on the window thread, also when nothing was chosen. It only uses `FindWindow` and `SetForegroundWindow`, so it is safe on that thread. Share it (for example through `ControlPanel.h` or `util.h`) instead of copying it. "This app still has the foreground" means the process id of `GetForegroundWindow()` is ours.
3. **`FakeRelay` builds JSON by joining strings** (`tests/smoke.ps1:281`). The spec wants a smoke teammate whose name has quotes or backslashes, which would produce invalid packets. Escape the name there first.
4. **Saved names can be longer than the command allows.** Names from the network are at most 32 characters, but config names have no limit, and `stack` rejects more than 128 bytes. Such an entry would be listed but could not be switched off. Same for an empty key. Leaving them out of `stackEntries` is one option; note the choice.
5. **Saved values other than `above` / `below`** (such as `"Bad":"left"` in `Test-Stack`) come back from `getStringMap`. The state's `pos` must be one of three values, so treat them as `off`.
6. **The new status text would be wrong if the overlay is switched off.** "Your overlay is showing so you can watch your teammates" should also require `overlays.OverlaySlipAngleFrontRear`. Today's `mineOff` (`ui/panel.html:168`) only covers "driving".
7. **"Team sharing isn't set up on this PC" could appear twice**: in the `#teammate` line and as the empty-list text. The smoke cases read `#teammate` (`tests/smoke.ps1:400, 444, 449, 451`), so keep that element and its texts.
8. **Code that only exists for the removed overlay** becomes unused: `Overlay::enabledByDefault` (`Overlay.h:48`, used at `main.cpp:146, 234, 436`), `drawHeader` (`OverlaySlipAngleFrontRear.h:85, 452`), the protected constructor (62-65), `virtual` on `stackedNames`. Removing it fits the project rules. `drawNetworkHeader` stays: teammate rows use it (453).

## Key Patterns

### Phase 2

- `PanelMessages.cpp:67-93` - command branches: `getStr` / `getBool`, return false on anything unexpected, `out` assigned only on success (tests check it is untouched). `toggle`'s name check is at 72.
- `PanelMessages.cpp:103-119` - state JSON through picojson. `test_panel_state` checks for exactly 8 top-level keys (`tests/telemetry_tests.cpp:391`), so it becomes 9 with `stack`.
- `PanelMessages.h:15-34` - `PanelCommand` and `PanelState`; the comment at 36-42 lists every command and names the old overlay.
- `ControlPanel.cpp:349` `showTrayMenu` - `SetForegroundWindow` first, `TPM_RETURNCMD`, `DestroyMenu`, then act. It uses ANSI calls; the stack menu needs `AppendMenuW` with `utf8ToWide` (59).
- `ControlPanel.cpp:22-26` - private messages are `WM_APP + 2` to `+ 6`; `PANEL_WM_SHOW` is `+ 1`. Use `+ 7` for the menu.
- `ControlPanel.cpp:36-55` `Panel` - `mutex` guards `state` and `commands`; put the copied items under it too. The rest is window thread only; a "menu open" flag belongs there.
- `ControlPanel.cpp:73` `queueCommand` - what the menu uses to send its choice. `panel_setState` (517) shows lock, copy, unlock, then `PostMessageA` if `hwnd` is set.
- `ControlPanel.cpp:537` `panel_stop` - post `WM_CANCELMODE` before `WM_PANEL_QUIT` here. `g_panel` is deleted only after the thread ends, so code after `TrackPopupMenu` may still use it.
- `main.cpp:409-460` - command loop. Setting commands go through the inner `switch`, then share `save()` and `handleConfigChange()`. `Stack` is one more case: `setString` or `remove`.
- `main.cpp:227` `buildPanelState` - runs at most 4 times a second; add the entries here.
- `Overlay.cpp:38-97` `windowProc` - returns early outside Move & resize (42). `lparam` of `WM_NCHITTEST` is in screen coordinates, that of `WM_LBUTTONUP` in client coordinates.
- `OverlaySlipAngleFrontRear.h:208-233` `onUpdate` - draws all rows, then separators in window coordinates. Draw the button after them, before `EndDraw`. The main row's top is `above * rowH`.
- `StackLayout.h:23` `stackRow` - gives the user's row for the button's position.
- `ui/panel.html:112-125` - block to replace with the Teammates group. Script parts to change: 136 (`switches`), 151-155, 165-179, 207-211 (sample state). `render()` already writes text only when it changes.
- `tests/smoke.ps1` - `Win` 56 (`Place`, `Rect`, `Row`, `Capture`, `CountDifferent`, `Find`), `FakeSim` 160, `FakeRelay` 241 (`Received`, `Drive`, `Stop`), `Invoke-Page` 332, `Get-Setting` 380, `Wait-Rect` 659, `Get-MovingRows` 664 (assumes three rows), `Test-Stack` 672 as the model for `menu`.

### Phase 1 (still valid)

- `irsdk/irsdk_defines.h` - mapping layout; header 112 bytes, `irsdk_varHeader` 144 bytes with the name at 16.
- `irsdk/irsdk_utils.cpp:65-228` - client: opens the mapping, then the event; needs the connected bit; new data means a higher `tickCount`; 30 s timeout.
- `iracing.cpp` `ir_tick()` - DRIVING needs both `ir_IsOnTrack` and `ir_IsOnTrackCar`.
- `Overlay.cpp` - `configChanged` 257, `update` 315, `setWindowPosAndSize` 370, `saveWindowPosAndSize` 397, `nudgeVr` 408.
- `OverlaySlipAngleFrontRear.h` - `stackedNames` 88 is the single source for count, rows and height; `Trace` 176; `drawTeammateRow` 235; `drawRow` 245.
- `TeamTelemetry.cpp` - pure functions in the codec half, `team_*` functions using `nowSec()` in the runtime half.
- `xr_layer/layer.cpp:484-496` - panel orientation used by `stackVr`.

## Dependencies

### Phase 2

- **`OverlaySlipAngleRemote` is mentioned in**: `CLAUDE.md:44, 112`, `PanelMessages.cpp:72`, `PanelMessages.h:37`, `main.cpp:41, 291, 446`, `ui/panel.html:123, 209`, `iron.vcxproj:178`, `iron.vcxproj.filters:45`, `installer/setup.ps1:140`, `installer/users/austin.json:3`, `john.json:3`, `pauly.json:3`, `tests/sim-pc.ps1:80, 85, 92, 95`, `tests/smoke.ps1:19` (`$Mate`), `tests/telemetry_tests.cpp:317-318, 342-346, 378, 390`, and its own header. The contract's search must find none of these outside `docs/`.
- `$Mate` in `tests/smoke.ps1` is used at 399, 402, 412, 458, 553, 609, 630, 644. `Test-Window` expects 2 overlays at 476 and 480, `Test-Move` at 616 and 643. Element id `mate` is used at 640 and 642.
- `viewedPeer` (`TeamTelemetry.cpp:277`, `.h:69-70`) - consumed only by `team_viewedDriver` (651) and `test_echo_accept` (`tests/telemetry_tests.cpp:264-273`). `team_viewedDriver` - consumed only by the removed header. `isDriving`, `drivingPeer` and `g_self` stay in use.
- `team_teammateName` - keep; it feeds the "is driving now" line (`main.cpp:232`).
- `team_names` (675), `team_myName` (685), `Config::getStringMap` (187), `Config::remove` (222) - ready to use, no changes needed. `team_names` already includes the user's own name, and so may `g_peers` after a rename, so `stackEntries` must remove duplicates.
- `parsePanelCommand` / `panelStateJson` - consumed by `main.cpp:241, 414` and the tests.
- `tests/telemetry-tests.vcxproj` compiles `PanelMessages.cpp` but not `ControlPanel.cpp` or `Overlay.cpp`. Keep `stackEntries` in `PanelMessages` and free of window code. Testing the hand-written JSON escaping there needs it in a file that project compiles.
- `Overlay` virtuals - consumed by `OverlaySlipAngleFrontRear.h` and `OverlayDebug`; the defaults for `isButton` / `onButton` must do nothing.
- `Merge-Overrides` (`installer/setup.ps1:133`) - loaded by name in `Test-Overrides` (`tests/sim-pc.ps1:74`). The last check there (95, "lost a setting they do not contain") relies on the removed section and needs another one.
- Case names are listed in `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and the switch at 761.

### Phase 1 (still valid)

- `stackWindow` / `stackRow` / `stackVr` - consumed by `Overlay.cpp:275, 362, 363, 399, 433`, `OverlaySlipAngleFrontRear.h:214` and the unit tests.
- `setWindowPosAndSize` / `saveWindowPosAndSize` - called by `windowProc` and `configChanged`.
- `canEnableWhileNotDriving` - consumed by `main.cpp:149`, before `configChanged`.
- `handleConfigChange` - called at `main.cpp:321, 340, 365, 404, 458, 516`; calls `team_init()` each time.
- `Config::getStringVec` - consumed by `TeamTelemetry.cpp` (`team_vars`) and `iracing.cpp` (`buddies`, `flagged`).

## Docs to change

- `README.md:46` ("a switch for each overlay"), 54, 56 ("for both overlays; the scroll hotkeys only change your own" is no longer true), and the Overlays section around 36-38. Say what happens near the top of the screen, and that a user of the old Teammate view must pick once.
- `installer/README.txt:11-12, 17` (ASCII file).
- `CLAUDE.md:44, 80, 82, 111-112, 136-140`, plus the smoke case list. Add the `StackedTeammates` section, the row rule and the menu thread.
- Comments: `installer/setup.ps1:130-131`, `installer/build-installer.ps1:14`.
- Leave `docs/ideation/management-window/` alone.

## Conventions

- **Naming**: PascalCase classes, `m_` members, `g_` globals, camelCase functions, `team_*` and `panel_*` module APIs, `Test-Xxx` smoke cases.
- **Imports**: relative quoted includes, `#pragma once`; `NOMINMAX` with `std::min/max`.
- **Style**: `Overlay.*`, `Config.*`, `TeamTelemetry.*`, `PanelMessages.*`, `ControlPanel.cpp` and `main.cpp` use `f( x )`; `OverlaySlipAngleFrontRear.h` mostly uses `f(x)`. Match the file. Short comments that say why.
- **Encoding**: `OverlaySlipAngleFrontRear.h` and `ui/panel.html` are UTF-8 without BOM and contain non-ASCII characters. `iron.vcxproj.filters` has a BOM; keep it. PowerShell scripts must stay ASCII (use `[char]0x..`).
- **Error handling**: `HRCHECK` for DirectX; bad external data is ignored with at most one log line. Never print the team key.
- **Threads**: only the main thread touches `g_cfg`, team state, overlays and picojson. Post between threads, never send.
- **Character set**: the project is MultiByte, so plain `AppendMenu` means the ANSI version. Call the `W` functions explicitly.
- **Testing**: static `test_*` functions with `CHECK`, called from `main()` in `tests/telemetry_tests.cpp`. Write tests first. Unit tests run in the user's home folder: never call `Config::save()` or `load()` there.

## Edge cases

Phase 2:

- Names with quotes, backslashes, control characters, `&`, `<` and non-ASCII: JSON escaping by hand, `&&` in menu labels, `textContent` on the page.
- 128-byte name accepted, 129 rejected; missing, empty and non-string names; `"pos":"left"`.
- Switching a saved but never-heard name to Off removes it from the list, so its row disappears from the page.
- No entries: team not set up, or set up but nobody heard from and the user's own name still unknown (no `team_name` and not in a car).
- Row height is at least 30 px, but the button needs 33 px (28 + 5), so it can stick out of a minimal row.
- Windows can be as narrow as 30 px. Below about 58 px the button overlaps the 25 px resize corner; test the corner first.
- Hover: call `GetCursorPos` and `ScreenToClient` on the main thread, so both use the overlay's own (not DPI aware) coordinates.
- Second request while the menu is open, including while the tray menu is open. A click on the button that dismisses the menu may immediately ask for it again; not checked how Windows orders this.
- WebView2 failure box still open (`showFailure`, a modal message box on the same thread) when the menu is requested.
- Exit while the menu is open; Esc; click in another program (focus must not jump back to iRacing).

Phase 1 cases, all handled: section missing or not an object, invalid entries, row heights that don't divide evenly, VR height automatic or fixed with tilt and turn, idle or stale teammates, sample/live switching per row.

## Risks

- **The leftover iRacing mapping can come back** and blocks `smoke stack` and `smoke menu`, which share `FakeSim`. If it does, stop and report: John has to close his iRacing tools. Don't reuse the mapping, remove the check or close his programs.
- **Smoke needs John's desktop session** (active, no iRacing, app not running). `smoke menu` also uses the real mouse, so someone using that PC at the time will disturb it.
- **120 s limit per smoke case** (`Invoke-Smoke`, `tests/sim-pc.ps1:131`). `menu` covers a 3 s count, a restart, Off, Exit with the menu open and a run without WebView2. Plan waits carefully or split the case.
- **Restart inside `menu`**: `Wait-Page` waits for "iRacing isn't running", so it fails while `FakeSim` is active. Keep the session alive, restart the app and wait for "On track". Creating a second `FakeSim` fails while the app still has the first mapping open.
- **Clicking menu items from another process** (`MN_GETHMENU`, then `GetMenuItemRect` on a DPI-aware thread) is new here. Prove it early, before building on it. A submenu is a second `#32768` window.
- **`Get-MovingRows` needs exact pixel equality.** Hovering changes the button's opacity, so move the mouse away before comparing captures.
- **The menu's modal loop dispatches `wndProc` messages.** State, tray and quit messages arrive while `TrackPopupMenu` is running, so `DestroyWindow` can happen inside it.
- **Clicking the button activates the overlay window**, because it has no `WS_EX_NOACTIVATE`. iRacing loses the foreground until step 8 gives it back.
- **Page height**: `Test-Move` asserts the page fits the window (`tests/smoke.ps1:617`). Removing the second plot frees about 118 px; with several teammates the page must scroll.
- **Not covered by automated checks**: VR on a headset, the "(relay)" label, the 40% dimming.

Keep from phase 1:

- `canEnableWhileNotDriving()` reads `g_cfg`, not cached names, because `configChanged` returns early while disabled.
- `m_stackAbove` / `m_stackBelow` are set before `setWindowPosAndSize`, which triggers a synchronous save and draw in Move & resize.
- `drawRow` must restore the clip and transform before returning.

**Decision log**: no contradictions with the code. The tray menu already runs on the window thread, the main loop does drive overlays and telemetry, and nothing shows the overlay before the user is on track unless someone is stacked.

## Validation commands

`tests/sim-pc.sh build`, `unit`, `smoke stack|menu|choices|toggles|status|window|settings|move`, `installer`. For the page alone, open `ui/panel.html` in a browser. The contract's search for the old overlay name can run on the Mac.

## Not checked

Nothing was built or run, and the Sim PC was not contacted; phase 1 results are quoted from its notes. Whether `team_init()` keeps the list of heard names across config reloads was not read; check it, because every menu choice triggers a reload.
