# Context Map: telemetry-rows

**Phase**: 3
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-telemetry-rows` (branch `feat/telemetry-rows`). Phase 1 is committed as `d6423a7`, phase 2 as `068d1c5`. Phase 3 comes first; the phase 2 and phase 1 maps follow, with line numbers from before their own commits. Nothing was built or run: scouting was read-only, and the Sim PC's reachability and login state were not checked.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | `spec-phase-3.md` names 2 new and 22 modified files with a concrete change each; all modified files exist. One file is missing from its list: `ControlPanel.cpp:417-421` must draw a disabled line as checked (see Risks). `ControlPanel.cpp:33` (`HEIGHT`) only if the page no longer fits. |
| Pattern familiarity | ready | Read `LapTrace.h`, `Rows.h`, `TeamTelemetry.*`, `PanelMessages.*`, `main.cpp`, the overlay's row and menu code, `ControlPanel.cpp` (menu, `dataFolder()`), `ui/panel.html`, `installer/uninstall.ps1`, `Test-LineUp`/`Test-Menu`/`Test-Choices` and both fakes. |
| Dependency awareness | ready | Consumers of `Peer`, `peerAccept()`, `placeFromConfig()`, `driverEntries()`, `panelStateJson()`, `MenuEntry` and `Session` found with `rg` (see Dependencies), including the existing assertions that the new driver entry breaks. |
| Edge case coverage | ready | The spec lists them; more were found in the code: repeated irsdk data (dt = 0), time published at the crossing itself, the clock going back, reference identity, tests writing to the real laps folder. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` (grep `suite laps: ok`), `smoke reference`, then all earlier cases and `installer`. Smoke needs John logged in on the Sim PC. |

Phase 2 statuses: all five ready (5/5, GO). Phase 1 statuses: all five ready (5/5, GO).

# Phase 3 (Reference lap)

## Key Patterns

- `LapTrace.h:13-99` - `add()` returns whether the step continues: needs a previous sample, `0 < dt <= 0.25` and at most 0.15 laps/s. It fills the bins in between, also across the line. `clear()` forgets the previous sample, so the next `add()` returns false. Private `m_data` and `m_known` (`vector<bool>`) are empty until the first sample; file access must handle that.
- `TeamTelemetry.cpp:272-288` - `peerAccept()`: replay check, store, then the trace by the sender's clock (`p.ts / 1e6`). Feed the recorder in the same `if`; packets that aren't driving should call `interrupt()`.
- `TeamTelemetry.cpp:608-631` - `localRowData()` (false unless on track) and `team_myLapPos()`. Neither needs team sharing. `readSlipGeom()` is at 450.
- `TeamTelemetry.cpp:725-792` - `team_tick()` returns early without a socket, so `laps_tick()` must be a separate call from the main loop. `team_names()` (768) shows that `g_peers` can hold the user's own name after a rename: `team_lastLaps()` must skip `g_myName`.
- `Rows.h:156-170` - `placeFromConfig()`: add `reference` beside `me`, dropping the name. `parsePanelCommand()` (`PanelMessages.cpp:102-116`) and `placeCommandJson()` then accept it without further change. `canLineUp()` is already false for it.
- `PanelMessages.cpp:117-122, 145-152` - `lineUp` and its builder: model for `useLap`. `validDriverName()` is the 1 to 128 byte rule.
- `PanelMessages.cpp:154-171` - `driverEntries()`: append `{ "reference", "", "Reference lap" }` last, also while the user's name is unknown. The menu and the page both use this list.
- `OverlaySlipAngleFrontRear.h:72-119` - menu building; `:349-394` `drawPlace()` (anything but `mate` is labelled "Me" today, so it needs its own branch); `:397-411` `restartHistory()` and `separateSamples()`; `:56-62` `canEnableWhileNotDriving()` counts only `mate` and stays as is.
- `main.cpp:389-390` - `ir_tick()`, `team_tick()`, then `laps_tick()`. `:466-515` - commands: everything in the last `else` ends with `save()` and `handleConfigChange()`, so `useLap` needs its own branch before it, like `MoveResize`. `:256-274` `buildPanelState()`.
- `ControlPanel.cpp:110-120` - `dataFolder()`: `SHGetKnownFolderPath` + `SHCreateDirectoryExW`. It is static and the test project doesn't compile that file, so repeat the few lines. `utf8ToWide()` (65) is static too.
- `iracing.cpp:396-404, 420-423` - clear, parse, replace non-printable characters: model for `carPath`. Path: `DriverInfo:Drivers:CarIdx:{%d}CarPath:` with `ir_session.driverCarIdx`, parsed after line 421.
- `installer/uninstall.ps1:21-22, 77-85` - the settings question and the `else` that deletes `$BrowserDir` silently. The header comment (6-7) also needs correcting.
- `tests/smoke.ps1:287-294` `Lap`, `298-429` `FakeSim`, `433-504` `FakeRelay`, `854` `Set-Places`, `1077-1141` `Test-LineUp`, `1147-1168` `Open-Menu`/`Select-Path`, `1383` the case switch.
- `tests/telemetry_tests.cpp:1111-1117` - how `suite lineup: ok` is printed; copy for `suite laps: ok`. `lapSample()` and `lapPacket()` (846, 954) are useful helpers.

## Dependencies

- `TeamTelemetry.h:34` `Peer` - consumed by `TeamTelemetry.cpp` and `tests/telemetry_tests.cpp`. `ReferenceLap.h` must come before it (include `LapTrace.h`/`Rows.h`, forward-declare `ConnectionStatus`) and must not include `TeamTelemetry.h`; `ReferenceLap.cpp` includes both.
- `team_lastLaps()` - return names with `const Lap*`, not copies (about 320 KB each). Pointers are only good until the next `team_tick()`.
- `placeFromConfig()` - `main.cpp:135, 470`, `PanelMessages.cpp:112`, overlay 126, tests. `savePlace()` works unchanged for the reference (empty name).
- `driverEntries()` - `main.cpp:272`, overlay 83, `test_driver_entries()` (every expected string changes), and these smoke assertions: `Test-Menu` 1189 (`options.length` 5 -> 6) and 1221 (list), `Test-Choices` 1304, 1308, 1314, 1350, 1355, 1364.
- Top level of the menu - `Test-Menu` 1194 becomes `Top row|Above my graph|Below my graph|Bottom row|-|Reference lap`. `Win.MenuItems` shows a separator as `-`, and a checked disabled line as `text*-`.
- `panelStateJson()` - `test_panel_state()` requires exactly 10 top-level keys (`telemetry_tests.cpp:418`): now 11. Also `ui/panel.html` and its browser sample state (303-319).
- `MenuEntry` / `fillMenu()` - `ControlPanel.h:20-25`, `ControlPanel.cpp:394-428`, overlay.
- `Session` - filled only in `iracing.cpp`; a new member breaks nothing.
- Case lists: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and the switch at 1383.
- Project lists: `iron.vcxproj:165, 180`, `iron.vcxproj.filters` (both item groups), `tests/telemetry-tests.vcxproj:81, 91`.
- Installer file lists don't change: no new file is installed.

## Conventions

Those of phases 1 and 2 (below) still hold. In addition:

- `LapTrace.h` is header-only; `ReferenceLap` has a `.cpp` because of files and Windows calls.
- Log prefix for the new module, by analogy: `laps:`. One line per problem.
- The projects don't set `UNICODE` for these calls consistently in the code: use explicit `...W` functions, as `ControlPanel.cpp` does. C++14, so no `std::filesystem` or `std::optional`.
- `g_cfg.getString()` returns UTF-8: convert `laps_folder` before using it as a path.
- Docs to change: `README.md:42-61`, `installer/README.txt` (MORE GRAPHS, FILES, UNINSTALL), `CLAUDE.md` (smoke cases, management window, overlay, Team telemetry, a section for the module).

## Risks

- **The same irsdk data is seen twice**: `irsdk_waitForDataReady(16)` can time out between two 60 Hz samples, and `ir_tick()` then goes on with the old data. `SessionTime` hasn't moved, so `add()` gets dt = 0 and returns false, which by rule 1 would drop nearly every lap. `laps_tick()` must skip a sample whose `SessionTime` equals the previous one. Test this.
- **Time published 0 s after the line**: the sample that crosses already has the new `lastLap`. Compare with the value of the sample **before** the crossing, or the change is missed and the lap waits 1.5 s.
- **Time published 2 s late contradicts "never the previous lap's time" when the two are close**: rule 3 accepts a matching old value at 1.5 s. Measured delays are 0.20 to 0.33 s, so keep the rule, and give the 2 s test a previous time more than 0.5 s away.
- **`lastLap` -1 arrives as 0** (`makeLapPos()`). A change to 0, or to a value that doesn't match, isn't a time for this lap; keep waiting until 3 s, then discard.
- **The clock can go back** (new session, same track and car; a teammate's restart). Drop a lap that is waiting for its time if `t` is before its crossing, or it would wait for a long time.
- **The 95% rule can hardly be reached by driving**: a step over 0.25 s drops the lap, and continuing steps fill every bin, so at most about 4% is missing (at the start). The 90% and 97% tests need a trace filled directly, for example with the access added for reading files, against a small pure check.
- **Starting the next lap in the same call**: a new or cleared trace forgets the previous sample. Add the crossing sample to the finished trace first (fills it to the end), move it out, then seed the new trace with the same sample. That seed returning false must not count as a break.
- **`onPit` at the line**: pit lanes can cross it. No lap may start or finish on such a step.
- **Existing smoke cases could write to John's real laps folder**: once `FakeSim` has a car, a track, `SessionTime` and a lap time, `Test-LineUp` completes laps too. Set `General.laps_folder` there as well. Safest is every config used with `FakeSim`, because the app also reads the folder.
- **Disabled and checked menu line**: `fillMenu()` ignores `checked` when there is no command (`ControlPanel.cpp:417-421`). Add the check there and update the comment in `ControlPanel.h:22`.
- **"My best lap" without a best lap isn't specified**: possible after saving a teammate's lap before finishing one. Keep the entry (it removes the saved lap) but without a time, for example "My best lap (none yet)".
- **Noticing that the reference changed**: the pointer can stay the same when a lap is replaced in place, and two laps can have the same time. Use a counter that goes up on every change of the reference, and restart the row's history when it differs, also for none -> lap.
- **Notes in labels**: for a reference row skip "(needs the new version)" and "(no best lap yet)" when the data is the neutral sample; `RowData()` has `extra` false and `delta` NAN, the same trap as NotHereYet in phase 2.
- **Rounding in the time format**: round to whole tenths first, then split into minutes, so 119.96 is 2:00.0 and 59.96 is 1:00.0. 107.25 is an exact tie: `lround` gives 1:47.3, while `printf` may give 1:47.2 depending on the runtime. The spec gives no expected value; choose one and test it.
- **Strings in files**: at most 128 bytes each. `trackName` is limited to 64 by `makeLapPos()`, `CarPath` isn't limited: record nothing if it is longer. After reading, `track` and `car` must match exactly.
- **Load when track or car changes, not only while DRIVING**, or the window and the menu show no reference until the user is on track. `ir_session` keeps its values after a disconnect.
- **`FakeRelay.DriveLap()` always marks the same stretch of track** (0.40 to 0.50 of the driver's own position; the offset only shifts time). "A marked stretch at another position" needs a new parameter. It also always sends `last` 8, which must become 0 before the first lap and change 0.25 s after the wrap.
- **`FakeSim` layout**: 15 variables exist and 21 fit. `SessionTime` is a double (type 5, offset 48): the row grows to 56 bytes (header entry `48` at line 350) and `Set()` writes only bools and floats. Take one clock reading per tick for `SessionTime`, `LapDistPct` and the lap time: 8 s laps run at 0.125 laps/s, close to the 0.15 limit. The YAML may use 768 bytes; entries look like ` Drivers:\n - CarIdx: 0\n   UserName: ...\n   CarPath: ...\n`.
- **Equal laps in the fakes**: every lap is 8 s, so after the first one the time never changes and each lap is accepted only 1.5 s after the line. Allow for that when waiting for "Use my last lap". Equal laps don't replace the best one, which keeps step 4 predictable.
- **Window width in `Test-Reference`**: reuse 400 px at scroll speed 1 (under one lap wide), and `TopCenter` for blue slip and red brake. After a restart the history is empty: wait for the stretch.
- **Page height**: `Test-Move` asserts that the page fits 560 x 800, and one more line is added. Raise `HEIGHT` only if that fails. `Get-Choices` relies on `.place:not(.mine)` having two selects each, so put the line outside the places.
- **Uninstaller**: no test runs it. Four outcomes to get right: settings and/or laps exist with Yes, the same with No (delete only `$BrowserDir\WebView2`), and neither (delete `$BrowserDir`). Keep it ASCII. A custom `laps_folder` isn't removed.
- **Smoke time**: the runner allows 120 s from the start of the scheduled task (`sim-pc.ps1:130`); sync and build come before that, but count for the acceptance check's own limit.
- **Decision log**: no contradictions found. The rejected alternatives aren't implemented. That iRacing's lap files lack a steering angle couldn't be checked here.
- **Environment**: smoke cases need John logged in on the Sim PC with iRacing and the app closed. If they refuse to start, report it; never stop a process the tests didn't start.

# Phase 2 (Lined up) - done, kept for reference

**Gates**: 5/5 ready. **Verdict**: GO. Written before implementation, so line numbers and "today" refer to the code before `068d1c5`.

## Phase 2 gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | `spec-phase-2.md` names 1 new and 18 modified files, each with a concrete change; all modified files exist. Likely extra: `ControlPanel.cpp:33` (`HEIGHT`), if the page no longer fits. One placement to decide: where the testable `lined_up` keep/remove rule lives (see Risks). |
| Pattern familiarity | ready | Read `StackLayout.h`'s successor pattern `Rows.h`, `TeamTelemetry.h/.cpp`, `PanelMessages.h/.cpp`, the overlay, `main.cpp`, `ui/panel.html`, `Test-Places`/`Test-Graphs`/`Test-Menu`/`Test-Choices`, and both fakes. |
| Dependency awareness | ready | All uses of `Peer`, `team_row()`, `Place`, `savePlace()`, `peerAccept()` found with `rg` (see Dependencies). |
| Edge case coverage | ready | The spec lists them; more were found in the code: keepalives erase the last position, `RowData()` triggers the wrong label, `operator==` and the menu's check mark, labels clipped in the 200 px test window. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` (grep `suite lineup: ok`), `smoke lineup`, then the phase 1 cases. Smoke needs John logged in on the Sim PC. |

## Phase 2 key patterns

- `Rows.h:1-12, 26-47` - header-only, pure, `inline` functions, comment naming the tests. Model for `LapTrace.h`, which includes `Rows.h` for `RowData`. `makeLapPos()` guarantees `0 <= pct < 1` as a float and a track that isn't empty when valid.
- `Rows.h:128-155` - `Place` is an aggregate, initialized everywhere as `{ graph, who, name }`. Adding `bool linedUp = true;` as the **last** member keeps those working in C++14. `placeFromConfig()` returns `{ p.graph, p.who, "" }` for "me" and `p` for a mate: set `linedUp = get( "lined_up" ) != "off"` there.
- `TeamTelemetry.cpp:272-281` - `peerAccept()`: replay check, then `peer.last = p`. The trace goes after the replay check.
- `TeamTelemetry.cpp:332-343, 736-744` - `peerByName()` returns a pointer into the table (null unless driving within 1 s); `team_row()` copies only `data` and `geom`. Keep looking up by pointer, so the trace is never copied.
- `TeamTelemetry.cpp:599-604` - `team_myLapPos()` works off track too. Pass it on only when `localRowData()` returned true, otherwise pass `LapPos()`.
- `OverlaySlipAngleFrontRear.h:276-311` - `onUpdate()` gets the user's data once and passes it to `drawPlace()`; get the user's `LapPos` there too.
- `OverlaySlipAngleFrontRear.h:328-355` - `drawPlace()`: source, label, "needs the new version", "no best lap yet", then `drawRow()` or `drawGraphRow()`.
- `OverlaySlipAngleFrontRear.h:358-366` - `separateSamples()`: starts a new history while keeping its length. Extend this rule for lined-up/live. It does `t = Trace()`, so set the new flag after that.
- `OverlaySlipAngleFrontRear.h:87-108, 133-141` - menu building. `MenuEntry` already has `checked`, `radio` and `separatorBefore`, and `ControlPanel.cpp:394-428` handles them; no change is needed there for the menu.
- `PanelMessages.cpp:43-134` - `parsePanelCommand()` (place id check at 101, `getBool()` at 17) and `placeCommandJson()`: model for the `lineUp` command and its builder.
- `main.cpp:132-143` `savePlace()`, `461-506` commands. The switch at 481 is always followed by `save()` and `handleConfigChange()`: an ignored `lineUp` must not reach that.
- `ui/panel.html:184-222, 256-261, 285-301` - `addPlace()`, `renderPlaces()`, `sendOnChange()`, browser sample state.
- `tests/smoke.ps1:274-395` `FakeSim` (`Set`, `Swing`, `OnTick`; `OnPitRoad`, `LapDistPct` and `Brake` already exist; the track is `smoke track`), `399-463` `FakeRelay` (`Driver` class, `OnTick`, `"ts":1`), `813` `Set-Places`, `832` `Wait-Rect`, `837` `Get-MovingRows`, `845-965` `Test-Places`, `1037-1058` `Open-Menu`/`Select-Path`, `1253` the case switch.
- `tests/telemetry_tests.cpp:850-866` - `suite places: ok` is printed only if `g_failures` didn't change; copy that for `suite lineup: ok`.

## Phase 2 dependencies

- `TeamTelemetry.h:33` `Peer` - consumed by `TeamTelemetry.cpp` (`peerAccept`, `drivingPeer`, `echoAccept`, `peerByName`, `g_peers`, `g_self`) and `tests/telemetry_tests.cpp:201-265, 781-811`. All loops use `const auto&`; the only whole-object assignment is `g_self = Peer()` (516). Nothing copies a `Peer` per frame today.
- `TeamTelemetry.h:86` `team_row()` - consumed only by `OverlaySlipAngleFrontRear.h:332`; the tests don't call it.
- `peerAccept()` - `TeamTelemetry.cpp:577` and tests; its signature can stay.
- `Rows.h:128` `Place` - consumed by `PanelMessages.*`, `main.cpp`, the overlay and tests. `operator==` is used for the trace reset (overlay 221), the menu's check mark (overlay 138), `carryOverStack()` (`main.cpp:151`) and many tests.
- `savePlace()` - `main.cpp:159` (carry-over), `409` (own-name change), `499` (command).
- `panelStateJson()` - `main.cpp:270`, `test_panel_state` (which requires exactly 10 top-level keys at line 412: put `linedUp` inside each place), `ui/panel.html`.
- Case lists: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and its switch at 1253.
- Project lists: next to `Rows.h` at `iron.vcxproj:180`, `iron.vcxproj.filters:48`, `tests/telemetry-tests.vcxproj:91`.
- Phase 3 builds on `LapTrace` (`add()`'s return value starts and drops laps), `FakeSim.SetLapping()`, `FakeRelay.DriveLap()` and the lined-up drawing. Keep those general, but add nothing for phase 3 now.

## Phase 2 conventions

Those of phase 1 (below) still hold. In addition:

- The enumerator for the place command is `PanelCommand::SetPlace`, because `Place` would hide the struct; `LineUp` has no such clash.
- `decodePacket()` catches picojson's overflow and rejects the packet (`TeamTelemetry.cpp:187-194`).
- `HEIGHT` is 800 (`ControlPanel.cpp:33`) after phase 1.
- Docs to change: `README.md:40-59`, `installer/README.txt` (MORE GRAPHS), `CLAUDE.md:23, 32, 35, 80, 112` and the Team telemetry section.

## Phase 2 risks

- **`smoke graphs` will probably break**: `FakeSim` has `LapDistPct` -1, so with Lined up on by default Bert's row gets " (live)". `smoke.ps1:1015-1027` compares label pixels of `Bert - Brake` with `Bert - Brake (needs the new version)` and wants 50 more. In a 200 px window only about 18 characters are visible (estimate: 16 px Consolas from x = 40), so it would compare `Bert - Brake (live` with `Bert - Brake (need`. Save `lined_up` = `off` for that place in the test, for example as an optional fourth value in `Set-Places`.
- **Labels in `Test-LineUp` are clipped the same way**: at 200 px, `Bert - Slip angle` already fills the row, so a changed suffix can't be seen. Use a wider window (400 px is still under one 480-column lap at scroll speed 1) and a one-letter teammate name. `B - Slip angle (live)` and `B - Slip angle (live, needs the new version)` then differ visibly.
- **`smoke menu` line 1111 must change**: `Below my graph` holds a teammate there, so its item list gains a separator (an empty string in `MenuItems`) and `Lined up*`. (After implementation: `MenuItems` shows a separator as `-`.)
- **A keepalive erases the last position**: non-driving packets carry no `lap`, and `peer.last` is overwritten. "Differs from the previous valid one" can't be read from `last.lap`; `Peer` needs to remember the trace's track itself.
- **`RowData()` as neutral data gets the wrong label**: its `extra` is false and `delta` is NAN, so for NotHereYet `drawPlace()` would add "(needs the new version)" or "(no best lap yet)". Handle NotHereYet before those checks. Also pass it as live data, or Move & resize would draw made-up driving there.
- **Precedence isn't specified** when several reasons apply, for example the user on pit road and an old teammate. Smoke step 3 ends off track and step 4 needs a different label: either go back on track first, or let LiveOldVersion win. Write the chosen order in a comment and test it.
- **A new-version teammate can lack a position** (iRacing gives none, or the track name is empty or over 64 bytes). "needs the new version" would then be false. `data.extra` tells the two apart: with `extra` set and no `lap`, use the plain " (live)".
- **`operator==` must ignore `linedUp`**: menu choices are built with the default (on), so comparing it would unmark the current graph of a live row. The history reset on a toggle comes from the lined-up/live flag instead.
- **`lined_up` kept/removed must be unit tested, but `savePlace()` is static in `main.cpp`**, which the test project doesn't compile. Put a small pure rule (same `who` and `name`) in `Rows.h` and have `savePlace()` use it. Off counts as a driver change. `savePlace()` must read the old place before writing.
- **`lined_up` as a JSON bool**: `getStringMap()` returns only strings, so a hand-written `false` means on. That matches "anything else means on".
- **When to offer the toggle**: the menu and page need to know the user's own name. `PanelState` doesn't have it, and the page only sees the label "My relayed data". Simplest is for the main loop to send `linedUp` only for places where it applies.
- **The page may no longer fit**: `Test-Move` asserts that it fits the window, with one teammate place on. In a place row about 132 px are left for the label beside two 180 px lists, so a "Lined up" checkbox needs narrower lists or a second line, plus the help line. Raise `HEIGHT` only if needed. The checkbox must not match `input[role=switch]` or become the row's first child, and `Get-Choices` relies on `.place:not(.mine)` having exactly two selects in order.
- **"The row keeps moving" in smoke steps 3 and 4**: with flat data outside the marked stretch, nothing changes for much of the lap, and the history has just been cleared. Wait until it moves, instead of one `Get-MovingRows`. `Drive( name, 2 )` moves only slip and speed, so judge step 4 by the slip row; the brake row is flat then.
- **Reading the marked stretch**: rear (blue) is drawn over front (orange), and in the teammate rows the header darkens y 5 to 33. Clamped values (full brake, slip over 15 degrees) sit at y 0 to 2, above the header. Use the blue line for slip. Brake red passes `CountTrace`'s front test (r > 150, b < 80).
- **Clock in the fakes**: 0.125 laps per second is close to the 0.15 limit. Take one clock reading per packet for both `pct` and `ts`, and set `LapDistPct`, `VelocityY` and `Brake` in one timer tick, or jitter could break continuity. `DriveLap` must send `"track":"smoke track"`.
- **`pct * LAP_BINS` can round up to `LAP_BINS`** for the largest float below 1; the `min` in the spec covers it. Fill bins modulo `LAP_BINS` at the wrap.
- **A rejected or non-continuing sample**: a valid one still becomes the previous sample; an invalid `pct` must not. A missing `ts` decodes as 0 and simply never continues.
- **Smoke time**: the harness allows 120 s; `Test-LineUp` needs at least 12 s of driving before its first check.
- **Decision log**: no contradictions found. The menu and choices cases get one step each as the spec says, although the contract prefers new cases.
- **Environment**: smoke cases need John logged in on the Sim PC with iRacing and the app closed. If they refuse to start, report it; never stop a process the tests didn't start.

# Phase 1 (Places and graphs) - done, kept for reference

**Gates**: 5/5 ready. **Verdict**: GO. Written before implementation, so line numbers and "today" refer to the code before `d6423a7`.

## Phase 1 gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 1 new and 21 modified files with a concrete change for each; all modified files exist. `Overlay.cpp/.h`, `StackLayout.h`, `VrPublisher`, `xr_layer/` and `relay/` need no change. One possible extra: `HEIGHT` in `ControlPanel.cpp:34` (see Risks). |
| Pattern familiarity | ready | Read `StackLayout.h`, `encodeBody()`/`decodePacket()`, `drawRow()`/`drawTeammateRow()`/`drawNetworkHeader()`, `showStackMenu()`, `Test-Stack`/`Test-Menu`/`Test-Choices`, and the panel page. |
| Dependency awareness | ready | Every use of the replaced symbols was found with `rg` (see Dependencies). |
| Edge case coverage | ready | The spec lists them; more were found in the code (float overflow, `1e999`, invalid cvars, focus, cross-channel movement in tests). |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `smoke <case>`, `installer`. Unit tests are plain `CHECK()` functions called from `main()`. Needs John logged in on the Sim PC for smoke. |

## Phase 1 key patterns

- `StackLayout.h` - header-only, `#pragma once`, comment saying what it is and that tests exercise it, `inline` functions, `static const` constants. `stackWindow()`, `stackRow()` and `stackVr()` take only (above, below) counts. Model for `Rows.h`.
- `TeamTelemetry.cpp:37-74` - `num()` turns non-finite into 0 (**so delta must be omitted explicitly, `num(NAN)` would send 0**). `encodeBody()` builds `picojson::object`s, returns early for echo packets, and switches `fractional_format()` to `%.9g` only around serializing.
- `TeamTelemetry.cpp:76-104` - `encodePacket()` drops trailing `vars` by binary search; the fixed body must always fit.
- `TeamTelemetry.cpp:106-206` - `getNum()` (double and float overloads), `getObj()`; required fields return false, `vars` is optional and skips bad entries. Decode `inputs` and `lap` like `vars`, inside the `!p.echo` block.
- `TeamTelemetry.cpp:290-298` - `sampleSlipInputs( t )`, base for `sampleRowData( t )`; its bounds are asserted in `test_sample_slip`.
- `TeamTelemetry.cpp:513-563` - `sendPacket()`; reads slip vars only `if( driving )`, then pushes the packet to `g_unechoed`, which is what `echoAccept()` hands back.
- `OverlaySlipAngleFrontRear.h:98-111` - `readInputs()`; requires both `ir_IsOnTrack` and `ir_IsOnTrackCar`, like `ir_tick()`. Keep that condition for the user's rows.
- `OverlaySlipAngleFrontRear.h:182-244` - `onConfigChanged()` rebuilds the trace map and drops unused ones; `resizeHistory()` keeps the newest samples and pads with neutral.
- `OverlaySlipAngleFrontRear.h:246-273` - `onUpdate()` draws from names cached in `onConfigChanged()`, then separators, then the button.
- `OverlaySlipAngleFrontRear.h:299-570` - `drawRow()`: sample substitution, history reset when `showingSample` changes, shift left, `vtx2coord` (newest at the right edge), paths built before `SetTransform` + `PushAxisAlignedClip`, header last. In vertex space y = 0 is the **top** and 1 the bottom; `graphValues()` is specified as 0 = bottom, 1 = top, so invert once. One `CreateTextFormat` per row per frame today (line 499).
- `OverlaySlipAngleFrontRear.h:131-157` - `drawNetworkHeader()`; no-wrap `IDWriteTextLayout`, background at least 255 px wide, text at x = 40 after the icon, 256-wchar buffer.
- `ControlPanel.cpp:357-370, 395-452` - `trackMenu()` returns the chosen id and destroys the menu with its submenus. `showStackMenu()` copies items under the mutex, doubles `&`, checks with `CheckMenuRadioItem(..., MF_BYPOSITION)`, uses the hidden `menuOwner`, queues the command, then gives focus back to iRacing. Panel field `stackItems` at line 45, publisher `panel_showStackMenu()` at 623.
- `PanelMessages.cpp:43-151` - `parsePanelCommand()` fills a local `PanelCommand` and assigns `out` only on success (tests check that). `stackCommandJson()` escapes by hand. `stackEntries()` filters empty and over-128-byte saved names, sorts, puts the user last.
- `main.cpp:362-376` (own-name change), `419-467` (commands: set, `save()`, `handleConfigChange()`), `219-235` (`buildPanelState`), `244-247` (load, watch, team_init: carry-over goes right after `load()`, before `watchForChanges()`).
- `Config.cpp:187-227` - `getStringMap()` tolerates wrong types and adds nothing; `setString()` replaces a wrong-typed section; `remove()` is a no-op when missing. `setBool/setInt/setFloat` need an existing section, `setString` doesn't. `remove()` leaves an empty section object behind.
- `iracing.cpp:349-370, 396-416` - `parseYamlStr()` strips quotes and leaves `dest` untouched on failure; `localUserName.clear()` before parsing is the model for `trackName`. The `WeekendInfo:` block is where it goes.
- `ui/panel.html:163-202, 225-230, 244-257` - `mateRow()`, `renderStack()` (rebuild only when names change), `setValue()` (skips a control in use), `sendOnChange()`, browser sample state.
- `tests/smoke.ps1:273-350` `FakeSim`, `354-413` `FakeRelay`, `763-870` `Set-Stack`/`Wait-Rect`/`Get-MovingRows`/`Test-Stack`, `873-990` menu helpers and `Test-Menu`, `993-1049` `Test-Choices`, `1060-1069` the case switch.

## Phase 1 dependencies

- `TeamTelemetry.h:19-20` `SlipInputs`, `SlipGeom` (moving to `Rows.h`) - consumed by `TeamTelemetry.cpp`, `OverlaySlipAngleFrontRear.h`, `tests/telemetry_tests.cpp`. Safe if `TeamTelemetry.h` includes `Rows.h`.
- `TeamTelemetry.h:22` `Packet` (`slip`, `geom`) - consumed by codec, `peerAccept`, `echoAccept`, `peerByName`, and many tests through `p.slip.*`. The spec's `Packet::data` holds a `RowData` that contains `slip`, so `p.slip` becomes `p.data.slip` in all of them (hence "updated calls").
- `TeamTelemetry.h:83` `team_driver()` - consumed only by `OverlaySlipAngleFrontRear.h:293`.
- `sampleSlipInputs()` - consumed by `OverlaySlipAngleFrontRear.h:315`, `test_sample_slip`.
- `PanelMessages.h` `StackEntry`, `stackEntries()`, `PanelState::stack`, `PanelCommand::Stack/pos` - consumed by `main.cpp:233, 456-461`, `OverlaySlipAngleFrontRear.h:79`, `tests/telemetry_tests.cpp` (`test_panel_command`, `test_panel_state`, `test_stack_command`, `test_stack_entries`), `ui/panel.html`.
- `stackCommandJson()` - consumed by `ControlPanel.cpp:445` and tests. After the change the main thread builds commands and the window thread only queues strings.
- `ControlPanel.h:21-22` `StackMenuItem`, `panel_showStackMenu()` - consumed by `ControlPanel.cpp:45, 399, 623`, `OverlaySlipAngleFrontRear.h:78-83`.
- Config section `StackedTeammates` - `main.cpp:233, 366-371, 458-460`, `OverlaySlipAngleFrontRear.h:79, 117`, `tests/smoke.ps1` (`Test-Move:723`, `Set-Stack`, `Test-Stack`, `Test-Menu`, `Test-Choices`). The installer scripts don't mention it.
- `Overlay::getStack()` (`Overlay.h:80`) - called by `Overlay::configChanged()` (`Overlay.cpp:283`) **before** `onConfigChanged()`, and the overlay must answer from the config there. The base then uses `m_stackAbove/m_stackBelow` for position, VR and saving (`Overlay.cpp:284, 371, 408, 442`).
- `canEnableWhileNotDriving()` - called by `handleConfigChange()` (`main.cpp:148`) before `configChanged()` and while disabled, so it must read the config, not cached members.
- `ui/panel.html:159` - `statusDetail()` uses `s.stack.some(...)`; it must become "some place shows a mate", matching the new enable rule.
- Case lists: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and its switch at 1060.
- Project lists: `iron.vcxproj:180`, `iron.vcxproj.filters:48`, `tests/telemetry-tests.vcxproj:91` (next to `StackLayout.h`).
- Phases 2 and 3 build on `Place`, `Peer`, `team_row()`, `MenuEntry`, `LapPos` and the `FakeSim` layout.

## Phase 1 conventions

- **Naming**: camelCase functions, PascalCase types, `UPPER_CASE` constants, `g_` file globals, `m_` members; runtime team functions are `team_*`, window functions `panel_*`, irsdk vars `ir_*`. New config keys are snake_case.
- **Formatting**: 4 spaces. Most files use `if( x )` spacing; `OverlaySlipAngleFrontRear.h`'s drawing half uses `if (x)`. Match the surrounding half. LF line endings.
- **Imports**: quoted relative includes; tests use `"../X.h"`. No globbing in the project files.
- **Language level**: no `LanguageStandard` is set in either project, so MSVC's default (C++14) applies: no `inline` variables, `std::optional`, `string_view` or structured bindings.
- **Error handling**: bool returns for parsing; `HRCHECK` for DirectX creation; `printf` to the log with a prefix (`team:`, `window:`), reported once where it could repeat. Never print `team_key`.
- **Types**: small structs with default member initializers, `std::vector`/`std::map`/`std::string`; negligible use of templates.
- **Threading**: only the main thread touches `g_cfg`, picojson, team state and overlays; the window thread handles opaque strings.
- **Testing**: `static void test_*()` with `CHECK()`, called in `main()`; `g_failures` counts. Config tests are in memory only and never save. Smoke cases use `Assert`, `Wait-Until`, `Log`, `$script:flip = [bool]$ForceFail`, and dispose fakes in `finally`. PowerShell 5.1: keep scripts ASCII, build other characters with `[char]0xEB`.
- **Page**: names through `textContent` only; CSP allows inline script and style only.
- **Docs**: `README.md:40-48, 56, 66`, `installer/README.txt` (STACKING TEAMMATES, THE WINDOW) and `CLAUDE.md` describe stacking and need rewriting.

## Phase 1 risks

- **Page no longer fits the window**: `Test-Move` asserts `scrollHeight <= innerHeight` (`smoke.ps1:731`), now with a row in place. The client size is fixed at 560 x 720 (`ControlPanel.cpp:33-34`). Four place rows plus the marker are taller than today's empty Teammates list. Use a compact layout, or raise `HEIGHT`.
- **"Stays still when another channel swings" isn't true for every pair**: speed is the length of (vx, vy), so swinging `VelocityY` (what `FakeRelay.Drive` does) moves the speed line by a fraction of a pixel, enough for `CountDifferent > 0` through antialiasing. Slip depends on vx, vy, yaw rate and steering, and the `inputs` graph on three channels. Pick an independent channel for each graph's still check, for example brake for slip, speed, G, delta and yaw, and G for throttle, brake, steering and inputs.
- **A huge number in a packet can end the app**: picojson's constructor throws `std::overflow_error` for `1e999` (`picojson.h:249-263`). `parsePanelCommand()` catches it, `decodePacket()` (`TeamTelemetry.cpp:156`) doesn't, and nothing above it does. It needs a valid HMAC and already exists for `vars`, but "whatever these objects look like, the packet stays valid" can't hold for that literal. At least catch it and reject the packet.
- **Finite as double, infinite as float**: `getNum()` casts to float, so `1e300` becomes infinity. Check `isfinite` after the cast for throttle, brake, lat, lon, delta and last. Check `pct` as a double and again as a float: 0.99999999 rounds to 1.0f, which breaks `pct < 1`.
- **Missing irsdk variables read as 0**: `getFloat()` returns 0 for an unknown variable, which would be a valid `LapDistPct`. `team_myLapPos()` must call `isValid()` first.
- **Name clash**: if the enumerator is `PanelCommand::Place`, it hides `struct Place` inside `PanelCommand`. Use plain string fields there, or write `::Place`.
- **Two row counts in one frame**: `getStack()` and `canEnableWhileNotDriving()` read the config, `onUpdate()` and `buttonRect()` the cached list. Use one shared helper for both, so an invalid place counts the same everywhere.
- **Trace identity**: today traces are keyed by teammate name; the same driver can now fill several places, so key them by place and compare graph, who and name to decide on a reset. Moving a carried-over name on a rename changes `name` and will reset that history, which is acceptable.
- **Row height rule**: `resizeHistory()` returns early when the size is unchanged, based on `frontSlipVtx`. The three new value lines must be resized together with it, and padded with NAN rather than 1.0 to avoid a false curve.
- **NAN and paths**: `drawGraphRow()` must handle all-NAN histories (no `BeginFigure` at all) and an open figure at the end. The brake fill needs its own closed figures.
- **Menu smoke helper**: `Select-Position` identifies the submenu as "the one that isn't the menu" and waits for exactly 2 windows. The new menu is three levels deep: track each newly opened window. `Open-Menu` assumes 120 px rows and `Win.MenuItems` marks checked with `*`, disabled with `-`.
- **Menu labels and ids**: ids must be counted over leaves in the same order when building and when looking up; id 0 means no choice. Disabled lines and submenus get no id.
- **Carry-over and old tests**: `Test-Menu`, `Test-Choices` and `Test-Move` start from or edit `StackedTeammates`. Carry-over only runs at startup, so writing that section while the app runs does nothing. `Set-Stack` must become a places helper.
- **Wrong-typed sections**: the tests use `"StackedTeammates":[1]`. Carry-over must leave that alone without crashing or saving; `getStringMap()` and `remove()` already allow it. Test the same for a `Place_*` section.
- **Failed config load**: `load()` returns false on missing or broken JSON and leaves an empty config. Carry-over then finds nothing and must not save.
- **FakeSim layout**: variables at 1024 with 144 bytes each up to 4096 leaves room for 21; six exist and nine more are planned (15), plus `DisplayUnits` only if tested (absent reads as 0, mph). YAML at 256 may use 768 bytes. Bools are 1 byte: keep floats 4-aligned and raise the row length (the `20` in the header array at line 306).
- **Smoke time**: the harness stops after 120 s including sync and build. Nine graphs for two sources is the tightest case; use two places at once as the spec says.
- **Packet size**: an estimate of the largest fixed body with the worst float formatting, a 128-byte name and a 64-byte track came to about 730 bytes of the 1168 available, so it fits comfortably. A name of 32 control characters escapes to 192 bytes and still fits.
- **Text in `Print suite places: ok`**: the acceptance command greps the unit output, so print it only when that suite added no failures (compare `g_failures` before and after).
- **Decision log**: no contradictions with the code found. The rejected alternatives are not implemented, a side can indeed hold any number of rows today (`stackedNames()`), and `relay/` limits only the packet size (1200, `relay/src/lib.rs:8`).
- **Environment**: smoke cases need John logged in on the Sim PC with iRacing and the app closed. If they refuse to start, report it; never stop a process the tests didn't start.
