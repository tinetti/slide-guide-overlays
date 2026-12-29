# Context Map: corner-practice

**Phase**: 4
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice`. Phases 1 to 3 are committed as `661cee2`, `dd0410e` and `3e64917`. This map comes from reading only: nothing was built or run, and the Sim PC was not contacted. Line numbers of phase 4 are from `3e64917`. The sections of phases 1 to 3 are kept at the end; their line numbers are from before their own commits.

## Gates

| Gate | Status (phase 4) | Evidence | Phase 3 | Phase 2 | Phase 1 |
| --- | --- | --- | --- | --- | --- |
| Scope clarity | ready | The spec names files and changes. Additions: `VrShared.h` (two slot constants, `:74`), `README.md` (`:152-154`, `:173-177`), and the restart message in state and page (Risk 7) | ready | ready | ready |
| Pattern familiarity | ready | Read: `OverlayCornerList.h`, `CornerDisplay.h`, `Corners.h/.cpp`, `Overlay.h/.cpp`, `drawOutline()`, `main.cpp`, `PanelMessages.*`, the group "Corners" in the page, `Test-Corners`, `CornerPlan`, the unit test helpers | ready | ready | ready |
| Dependency awareness | ready | All uses of the window class, `CornerList`, `VR_SLOT_CORNER_LIST`, `listNeedsRestart`, `binTimes()` and `drawOutline()` were found, listed below | ready | ready | ready |
| Edge case coverage | ready | The spec's experiments and failure modes, plus those under Risks, among them clock jitter, `CS_OWNDC` and dropped flashes at 2000 ms | ready | ready | ready |
| Test strategy | ready | `tests/sim-pc.sh build`; `tests/sim-pc.sh unit` with `suite corner-display: ok`; `bun test tests/panel-rules.test.js`; `tests/sim-pc.sh smoke corners toggles settings move vrstacks`; last the full run of section 4. The Sim PC's availability wasn't checked | ready | ready | ready |

## Key Patterns

**The overlay to copy: `OverlayCornerList.h`**
- `:19-28` constructor with the section name, `isOn()` with `getValue()` and `is<bool>()` (off and not written until switched), `isSwitchedOn()` = own switch and `enabled` of `PANELS_SECTION`. The marker has two sections for the places, but one switch in the section `CornerMarker`
- `:32-44` `getVrSlot()`, `hasCustomBackground()`, `getDefaultPlacement()` with `GetSystemMetrics()`
- `:46-50` settings read in `onConfigChanged()`; `:52` state reset in `onDisable()`
- `:55-72` everything is read in `onSample()`; sample data if `m_uiEditEnabled && !localRowData( d )`
- `:74-93` one layer for the opacity around everything; `:153-164` a text format for the window and one for VR

**Text outline**
- `OverlaySlipAngleFrontRear.h:1240-1248` `drawOutline( layout, pos, px )` - eight offsets of `max( 1, px / 16 )`, color `COLOR_TEXT_OUTLINE` (`:448`, black at 0.6). It is a member of the stacks' class: move it to `Overlay` or a shared helper instead of copying. It needs an `IDWriteTextLayout`

**Pure code**
- `CornerDisplay.h` includes `Corners.h` and `ReferenceLap.h`, and has `sample...` data for Move & resize
- `Corners.h:29-35` `Corner { start, lift, brake, turn }`: `brake` -1 = none, `turn` 1 = left, -1 = right. Order: by lifts after the line. Shown number = index + 1
- `Corners.h:133` `m_refAt` is `binTimes()` of the reference, private: this is what the flashes need, so add a getter. `Corners.cpp:245` fills it also when the lap has no times (then estimated); it has LAP_BINS + 1 entries, the last is the lap time, and is empty without a reference
- `Corners.cpp:310-315` `refTime()` - time between bins, also over the line
- `LapTrace.h:16` `droveOn( from, to, dt )` - the rule for driving on; `LapTrace::bin()` gives the bin of a position, limited to LAP_BINS - 1
- `Corners.cpp:276-287` - the range driven since the sample before, across the line

**Base class**
- `Overlay.cpp:133-144` window class and `CreateWindowEx()`; `:348-359` `updateOnMonitors()`, called by `configChanged()` and `enableUiEdit()`: the one place that knows whether Move & resize is on, so the window style fits there
- `Overlay.cpp:366-421` `update()` - `onSample()` runs in every update, also while time is skipped; drawing doesn't. So timer and log belong in `onSample()`

**main.cpp**
- `:671-675` where the list is created; `:407-417` `selectable()` takes every other switched-on overlay with a slot, in the order of `overlays`: create the markers after the list
- `:548-549` `overlays` in the state, `:566-568` corner state, `:1031-1033` Toggle (`setValue()`, works for any section), `:1062-1064` `CornerRule`
- `OverlaySlipAngleFrontRear::openPanels()` in `:745-759` leaves overlays that aren't stacks alone

**Commands and page**
- `PanelMessages.cpp:110-117` toggle, `:178-188` `cornerRule` (`getIndex()` and limits), `:571-598` state; comments in `PanelMessages.h:18-45, 104-106, 126, 136`
- `ui/panel.html:191-197` styles, `:399-409` the group, `:1531-1534` render, `:1568` switch, `:1602-1613` number fields and Enter, `:1631` `renderOnBlur()`, `:1682-1685` sample state

**Tests**
- `tests/telemetry_tests.cpp:6800-6844` `sectionLap()` and `threeSections()` (16 s, 500 bins a second, lifts at 1, 6 and 11 s), `:6993-7025` `TestDriver` (`hz`, `driveTo()`, `reset()`), `:7797-7805` the suite `corner-display`, `:352-440` accepted and refused commands, `:6150-6169` slot tests (add the new constants), `:505-551` state test
- `tests/smoke.ps1:729-795` `CornerPlan`: corners turn left, right, left; the third doesn't brake; `Reset()`. `:3937-4099` `Test-Corners`, `:413-425` `ClickIn()`, `:542-573` `FakeWindow`, `:132-134` `Capture()` and `CaptureBoth()`

## Dependencies

- Window class `overlay` (`Overlay.cpp:132-142`) - consumed by every overlay, and by the smoke tests, which find windows by this name (`tests/smoke.ps1:1648`). Keep the name
- `CreateWindowEx()` styles - every overlay. The stacks must keep taking the mouse, because of their menu button (`menu`, `move`)
- `CornerDisplay.h` - consumed by `OverlaySlipAngleFrontRear.h:31`, `OverlayCornerList.h:8` and the tests
- `CornerBoard` - consumed by `corners_board()` users: `main.cpp:567`, both overlay headers, tests. A new getter breaks nothing
- `drawOutline()` - consumed by `OverlaySlipAngleFrontRear.h:1275` and `:1492`
- `listNeedsRestart` - consumed by `PanelMessages.h:106`, `PanelMessages.cpp:598`, `main.cpp:568`, `ui/panel.html:1534, 1685`, `tests/telemetry_tests.cpp:514, 551`. The page's text is compared exactly in `tests/smoke.ps1:4090-4094`
- `VR_SLOT_CORNER_LIST` (4) - consumed by `OverlayCornerList.h:32`, `main.cpp:568`, `tests/telemetry_tests.cpp:6165`. The markers take 5 and 6
- `Get-Slots` in the case `corners` expects `0 1 4` and `0 1 2 3 4` while the marker is off; with it on, 5 and 6 are added
- Projects: add `OverlayCornerMarker.h` beside `OverlayCornerList.h` in `iron.vcxproj:198` and `iron.vcxproj.filters:60`
- `CLAUDE.md`: `:137` (which overlays have slots), after `:171` (the overlay), the section "Corners of the reference" (`:210`), "Adding a New Overlay" (`:305`), and the window's description (`:106`)

## Conventions

- **Naming**: files `PascalCase.h/.cpp`; functions and methods `camelCase`; runtime functions `module_verb()`; members `m_`, globals `g_`, constants `UPPER_CASE`; config keys `snake_case`. Sections are the overlay's names
- **Imports**: C headers first, then STL, then own headers with quotes. `#pragma once`. Pure headers have no overlay, config or iRacing code
- **Error handling**: return `false`, empty or NULL and change nothing; `printf( "module: ..." )`. No exceptions. `HRCHECK()` for DirectX
- **Settings**: read with `g_cfg.getValue()` and a type check, then limit; write with `setValue()`. Callers save
- **Types**: plain structs with defaults, comments with units and special values. Spaces inside parentheses, except in the drawing half of `OverlaySlipAngleFrontRear.h`
- **Testing**: `CHECK()`, `static void test_x()`, one suite line per group. Smoke: `Assert`, `Wait-Until`, `Skip-Time`, `Wait-Skipping`. A test must fail before the code is written

## Risks

1. **`WS_EX_LAYERED` and `CS_OWNDC`.** The window class is registered with `CS_OWNDC` (`Overlay.cpp:137`), and Windows documents that a layered window can't have that class style. Nothing in the app's own code calls `GetDC` or `BeginPaint`, so removing the flag looks safe, but it changes the class of all overlays. A second class would need another name, which the smoke tests wouldn't find
2. **A layered window may not show.** Windows documents that one stays invisible until `SetLayeredWindowAttributes()` or `UpdateLayeredWindow()` is called. How that works out with `WS_EX_NOREDIRECTIONBITMAP` and DirectComposition wasn't checked. Test it early, on screen and with `PrintWindow`, on which all captures depend. Simplest to try: `WS_EX_LAYERED` from creation on, only for this overlay, and only `WS_EX_TRANSPARENT` switched with Move & resize
3. **The clock for driving on.** The spec gives `MarkerTimer::update()` `clock_sec()`. Everything else that calls `droveOn()` for the user's own car uses iRacing's `SessionTime` (`Corners.cpp:402`). The loop doesn't run in step with iRacing's 60 rows a second: two rows can arrive in one short frame. The simulated lap of 11 s is 0.09 laps/s and the limit is 0.15, so two rows in one frame of 16 ms look like a jump and lose flashes. Safest: judge the movement by `SessionTime` and the display time by `clock_sec()`, or pass `SessionTime` for both. A deviation from the comment in the spec, so note it. A sample with the same time isn't a break
4. **The spec contradicts itself on sizes in the smoke test.** It says to set the interval to 2000 ms and compare pixels in real time, but a flash lasts at most 0.12 s at any interval. `Wait-Until` sleeps 25 ms between tries and a capture takes time too. Skip to shortly before the flash, then capture both sides in a tight loop in C# (`CaptureBoth()`) until one isn't empty. Don't make the flash longer for the test
5. **Flashes that are left out at 2000 ms.** In `CornerPlan` the lifts are 3.5 to 4 s apart in lap 1, so the first flash, 4 s before the lift, comes at or before the third of the corner before and is dropped. Expect two flashes per corner there. With one corner the corner before is the same one, a lap earlier
6. **Two overlays, two timers.** Each side updates on its own; with `performance_mode_30hz` on different frames (`main.cpp:842-852`). A timer each is right, because "at least two updates" counts the overlay's own. But then log flashes from one side only, or the smoke test counts them twice
7. **The restart message.** By the decision log the window must say when something is left out in VR for lack of slots. `listNeedsRestart` is only about the list. With only the marker on there must be a message too, without changing the exact text that the smoke case expects for the list alone
8. **Room in Settings.** The tab must not scroll at 960 x 1000 (`tests/smoke.ps1:2182`), and about 26 px were left after phase 1. Phase 3 used only the free line of the legend. A new line with "Last flash at" and "Time between flashes, ms" may not fit without tighter spacing. The `settings` case checks it; don't weaken it
9. **`corner_flash_ms` and `corner_marker_at` aren't corner rules.** They don't belong in `CORNER_RULES`, because a change there finds the corners again and starts a new pass
10. **When to calculate the positions.** Again when the corners, the reference's times, the interval or the target change. An optimum that improves in place changes `m_refAt` without new corners and without another `laps_version()`. Calculating them in each update avoids the question, if it is cheap enough
11. **Target before the lift.** `brake` can be before `lift`. Without a brake point (the third corner of `CornerPlan`) the lift counts. The third flash is never left out, also right after another
12. **Positions.** Several flashes can be in one update: the last one counts. Across the line the range wraps. The first sample after a start, a jump, pit road or `onDisable()` starts nothing. A jump also ends the flash that shows. `team_myLapPos()` gives position and `onPit`
13. **Short flashes at 30 Hz.** At 100 ms a flash is 50 ms, about 1.5 updates at 30 Hz: the rule of two updates matters there. Count updates of the timer. While time is skipped they count too, though nothing is drawn
14. **Default place in VR.** `VrPlacement` defaults to 0.25 m down and tilted by 20 degrees (`VrPublisher.h:9-18`). "Straight ahead" needs `posY` 0 and `pitchDeg` 0 set explicitly, `posX` -0.45 and 0.45, `widthM` 0.15
15. **Move & resize while driving.** The frame of the base class shows, the window must take the mouse, and the numbers are the live ones. The made-up 1 is only for when the user isn't driving
16. **`toggle` for `CornerMarker`.** Add the name to `parsePanelCommand()`, and refuse the names of the two places. The state and the page's sample state need `overlays.CornerMarker`; neither may write the key
17. **Selection.** With the marker on there are up to seven to choose from. `Test-Corners` selects the list with four steps, which holds as long as the markers come after it
18. **Click-through test.** `FakeWindow` is topmost and answers with `DefWindowProc`, so it doesn't tell whether it was clicked. Something like `WindowFromPoint` or a counter of clicks is needed. It must lie under the marker, but a new topmost window goes on top
19. **Smoke time.** `corners` took 11 s after phase 3 and may take 25 s now. A full run took about 267 s of 300 s before this feature, so about 292 s in the worst case: keep it well below 25 s
20. **The saved full run.** Its file name is a hash of all files but `docs` and `*.md`, also untracked ones. So any later change to code or tests makes it invalid, and so does a stray new file. `x64/` doesn't exist in this worktree yet and is ignored by git. The contract's check wants one line `== TOTAL n s, limit 300 s`, one `PASS: smoke`, one `== PASS corners (` and no line that starts with `FAIL`. Do it after the review's fixes
21. **Not testable here.** That John notices the flashes, and that all seven show in the headset
22. **Decision log.** Nothing in the code contradicts a logged decision

---

# Phase 3 (done, commit `3e64917`)

**Gates**: 5/5 ready, **Verdict**: GO. Line numbers here are from before that commit.

## What phase 3 left behind (from its implementation notes)

- Slots 0 to 3 are for stacks (`vrFreeSlot()`), the other overlays have a constant each in `VrShared.h`; the list has 4. They are created at startup and never deleted
- `vrMap()` in `VrShared.h` tries the full size, then the old one; exe, layer and tests use it. `VrPublisher::hasSlot()` looks each time the state is built, and only while the list and VR are on
- The selection is a pointer to an overlay (`g_selected`), checked before use. `Overlay::onSelect()` and `takePressed()` are in the base class now
- `PANELS_SECTION`, `Overlay::isVrOn()`, `isMonitorOn()` and `isSwitchedOn()` are the switches for every overlay with a slot
- `CornerBoard::running()` is the live time. A reason takes the place of the corners in the list
- The list logs each row when it changes: `corner list: 2: 3.50 3.50 4.10 +0.60`
- Not handled: if Move & resize stays on from before iRacing closes until after it has started again, the old shared memory lives on, and iRacing has to be started once more
- The smoke case also holds shared memory of 4096 bytes and checks the fallback

## Key Patterns (phase 3)

- `Overlay.cpp` `enable()`, `configChanged()`, `update()`, `draw()` - with the default background the opacity wouldn't cover it, so use `hasCustomBackground()`
- `Overlay.cpp` `readPlacement()` / `writePlacement()` - section `m_name`; override `getDefaultPlacement()` for a default place
- `nudgeVr()` and the image log use the form `VR slot 0: ...`, which smoke tests read
- `xr_layer/layer.cpp` `openMapping()`, `resetSessionState()`, `prepareQuads()` - limited by the mapped slots
- `ReferenceLap.h` `lapTimeText( t, 2 )`, `laps_reference()`, `laps_sessionBest()`, `laps_lastTime()`

## Dependencies (phase 3)

- `VR_SHARED_SLOTS`, `VR_SHARED_MAPPING_SIZE` - consumed by `VrPublisher.cpp`, `xr_layer/layer.cpp`, `main.cpp`, the unit tests
- `vrFreeSlot()` - consumed by `syncStacks()` and tests; only for stacks
- `VrSlot.Showing()` in `tests/smoke.ps1` - used by `toggles`, `gear`, `corners`, `vrlayer`, `vrstacks`, `zoom`, `layouts`
- `getVrSlot()` / `canShowInVr()` - -1 means never in VR, and then the switches for monitors and VR don't apply (`OverlayDebug`)
- `VrPublisher.cpp` isn't in the test project

## Risks (phase 3, still useful)

- **`enabled` defaults to true** with `getBool()`, which also adds the key. For overlays that start switched off use `getValue()`
- **How long the old mapping lives.** As long as anyone holds it, also the app's own publishers: decide for each new publisher, never for the whole run
- **Log once.** `configChanged()` tries an invalid publisher again at each settings change
- **The VR message.** `vrlayer` compares the exact texts of `vrLayerLine()`
- **Pointers.** `laps_reference()` and `laps_sessionBest()` are good only until the next `laps_tick()` or `team_tick()`
- **Saved place.** The smallest window is 30 px each way: drawing and text size must stay valid there. In VR `vr_height` 0 follows the window's shape
- **Smoke case.** `Get-Rects` lists every visible overlay, so each one that is on appears in `Wait-Rects`. All cases run with `SLIDE_GUIDE_TEST_VR_LAYER` = 1
- **README.** It describes the settings, Move & resize and VR
- **Not testable here.** Nothing tests the layer in a headset

---

# Phase 2 (done, commit `dd0410e`)

**Gates**: 5/5 ready, **Verdict**: GO. Line numbers here are from before that commit.

## What phase 2 left behind (from its implementation notes)

- `CornerBoard::cornerOf( pass )` is kept beside the difference and stays as it was numbered then, also with another reference
- `driverSections()` is used for passes; there are no sections of its own
- A difference that rounds to zero is "0.00", without a sign
- Colors: full green 22e04a and red ff3030, weak 4c9a5a and b85c5c, equal 7d8591, no time 3c424b. Text is 14171c or white, by WCAG contrast
- Corner Delta isn't in the menus of other drivers at all, and its chip is hidden for them
- The page's preview has colors but no text in the strip
- A drivers' strip in the same panel, and Move & resize without driving, were looked at once but aren't in the smoke case

## Key Patterns (phase 2)

- `OverlaySlipAngleFrontRear.h:908-940` `drawGearStrip()` - sections in whole pixels, text with `drawStripText()`, dark line `0x14171c` with `drawStripEdge()`
- `OverlaySlipAngleFrontRear.h:943-956` `drawStripText()` - draws nothing if the strip is lower than 9 px or the text doesn't fit
- `DriverStrip.h:103` `driverSections()` - joins equal ids and drops ids < 0. `gearSections()` doesn't fit passes
- `Gear.h:20` `addGears()`, `Gear.h:100` `gearStripHeight( h, false )` - 4 to 20 px
- `OverlaySlipAngleFrontRear.h:508-526` `Trace`, `:549-580` `resizeHistory()`, `:832` `restartHistory()`, `:840` `separateSamples()`
- `OverlaySlipAngleFrontRear.h:645-707` `drawPanel()` - translation to the area inside the border, with a clip layer under it
- `Rows.h:67` `GRAPHS`, `:91` `graphNeedsExtra()`, `:112` `graphValues()`, `:284` `validMetric()`
- `LayoutShare.cpp:9-24` `CODES` - one character per graph and driver, never changed
- `ui/panel.html:433-521` - the block between the `Metric rules` comments is all that `tests/panel-rules.test.js` runs
- `tests/smoke.ps1:717-783` `CornerPlan`, `:991-995` `SetCornerPlan()`, `Corners()`, `Reset()`, `:3923-3972` `Test-Corners`

## Dependencies (phase 2)

- `validMetric()` - consumed by `Layout.cpp:66,345,378,491`, `PanelMessages.cpp:246`. `convertOldLayout()` (`Layout.cpp:184`) checks only `graphLabel()`
- `GRAPHS` - consumed by `graphLabel()`, `addMenu()` and tests. Append at the end only
- `metricCode()` - consumed by `codesOf()`, which silently leaves out a metric without a code
- `testdata/metric_drops.json` - consumed by `tests/panel-rules.test.js` and `test_metric_drops()`
- `stripsHeight()` - consumed by `buttonRect()`, `gearStrips()` and `drawPanel()`, always for the bottom
- `main.cpp:756-759` - `laps_tick()`, then `corners_tick()`, before the overlays update, so `onSample()` sees this frame's pass

## Risks (phase 2, still useful)

- **Made-up data.** Sample data only if there is no live data and Move & resize is on; samples are added as time passes
- **Hiding elements on the page.** `display` in a style beats the `hidden` attribute; it needs a rule like `.pick[hidden]`
- **Coordinates.** Set the transform back before `PopLayer()`
- **Low rows.** In a row of 30 px, 26 are inside the border
- **Notes.** Order: no reference lap, then no corners, then `!hasTimes()`
- **Values at the limits.** `cornerColor()` is gray up to and including 0.05 s
- **A new reference while driving** starts a new pass, so one corner can have two sections
- **Smoke case.** With laps "12" lap 1 stays the best lap. Check the drawing before the case changes the rules

---

# Phase 1 (done, commit `661cee2`)

**Gates**: 5/5 ready, **Verdict**: GO. Line numbers here are from before that commit.

## What phase 1 left behind (from its implementation notes)

- Active Reset was checked in 226 recorded `.ibt` files with 65 resets: the position jumps from one row to the next, while time, `IsOnTrack` and the incident count go on. `FakeSim.Reset()` does the same
- `fullThrottleStretches()` is shared; `cornerBorders()` keeps its results. Unknown positions count like the last known one in `findCorners()`
- `CornerBoard` also has `setSession()` and `clear()`. `LapStore::lastTime()` is the last lap in this session, also one that isn't clean
- The three rules are one compact group in Settings (`cornerFull`, `cornerOff`, `cornerBorder`, `cornerCount`). About 26 px are left before the tab scrolls, so phases 3 and 4 need another place or a more compact page

## Key Patterns (phase 1)

- `OptimumLap.cpp:35-76` `cornerBorders()` - marks bins with throttle >= 0.95, turns lifts under 0.3 s into full throttle, then takes stretches of at least 1 s. It works linearly from bin 0 to LAP_BINS
- `OptimumLap.cpp:12-33` `binTimes()` - LAP_BINS + 1 doubles, the last is the lap time. Without `lap.at` estimated from the speed and scaled
- `LapTrace.h:22-51` `add()` - the rule for "drove on", now `droveOn()`
- `ReferenceLap.cpp:41-58, 92-96` - a sample with the same time is ignored before the rule above; `passedAt()` interpolates the times of the bins passed
- `ReferenceLap.cpp:102-141` - incidents after the line count for both laps for `INCIDENT_DELAY`
- `ReferenceLap.cpp:765-810` `laps_tick()` - track/car change, session change, `DISCONNECTED`, then `localRowData()` and `team_myLapPos()`
- `PanelMessages.cpp:39-46, 162-171` - `getIndex()` accepts whole numbers from 0 to 100000, then a limit check
- `OverlaySlipAngleFrontRear.h:137-168` - reads a setting with `g_cfg.getValue()`, checks `is<double>()`, limits it, writes with `setValue()`
- `main.cpp:996-1048` - switch over setting commands, then `g_cfg.save()` and `handleConfigChange()`
- `Garage61File.cpp:189-246` - the row loop; `rows / 60` is the clock
- `ui/panel.html:328-355` (rows), `:1493-1496` (render), `:1533-1543` (typed number), `:1579` (`renderOnBlur`), `:1630-1658` (sample state)
- `tests/smoke.ps1:661-713` `LapPlan`, `:917-921` `SetPlan()`/`Plan()`, `:962-970` where `Pass()` writes it
- `tests/telemetry_tests.cpp:2835-2880` `Piece`, `pieceLap()`, `withoutTimes()`; `:2899-2959` the corner tests that must stay unchanged

## Dependencies (phase 1)

- `cornerBorders()` - consumed by `ReferenceLap.cpp:557, 588` and tests. Results must not change
- `binTimes()` - consumed by `cornerBorders()`, `improveOptimum()` and `CornerBoard::setReference()`
- `LapTrace::add()` - consumed by `LapRecorder::add()`, `peerAccept()`, `Garage61File.cpp` and tests
- `laps_*` - consumed by `main.cpp` and `OverlaySlipAngleFrontRear.h`
- `garage61ReadLap()` - consumed by `LapImport.cpp` and tests. `improveOptimum()` still refuses such a lap, because its mark is Unknown
- `PanelCommand`, `PanelState` - consumed by `PanelMessages.cpp`, `main.cpp`, tests
- Case names: `tests/sim-pc.sh:11` (`smoke_cases`), `tests/smoke.ps1:5` (`ValidateSet`) and its switch, and `CLAUDE.md`. `tests/check.sh` gets them from `tests/sim-pc.sh cases`
- Projects: `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj`

## Risks (phase 1, still useful)

- **Settings must fit the window.** The `settings` smoke case asserts that the Settings tab doesn't scroll at 960 x 1000. Don't weaken it
- **Same time twice.** The main loop can run more often than iRacing's data; `CornerBoard::add()` ignores a sample with the same time
- **`laps_version()` isn't enough.** It doesn't change when the shown optimum improves: compare `Lap::time`
- **Session change.** Offline sessions all have `SubSessionID` 0
- **`laps_last()` isn't per session.** It is the last lap since the app started
- **Incidents and breaks.** A wait for `INCIDENT_DELAY` ends at the break
- **`FakeSim`.** A plan can't drive over 0.15 laps/s. At 40 m/s the default 30 m is 0.75 s before the lift
- **Skipping time and resets.** `Skip-Time` fails the case when the app logs "a lap doesn't count". A simulated reset in a lap that began at the line logs that, so do the reset outside a skip
- **Smoke time.** One case alone may take at most 120 s
- **No reference or no corners.** The state's `reference` is empty without a lap; `corners` alone is 0 in both cases
- **Decision log.** Nothing in the code contradicted a logged decision
