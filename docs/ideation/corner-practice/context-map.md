# Context Map: corner-practice

**Phase**: 3
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice`. Phases 1 and 2 are committed as `661cee2` and `dd0410e`. This map comes from reading only: nothing was built or run, and the Sim PC was not contacted. The sections of phases 1 and 2 are kept at the end; their line numbers are from before their own commits.

## Gates

| Gate | Status (phase 3) | Evidence | Phase 2 | Phase 1 |
| --- | --- | --- | --- | --- |
| Scope clarity | ready | The spec names files and changes. Additions: `Corners.h/.cpp` (live time of the pass, Risk 1), `README.md` (`:142`, `:152`), and the smoke helper `VrSlot` (`tests/smoke.ps1:508-540`) | ready | ready |
| Pattern familiarity | ready | Read: `Overlay.h/.cpp`, `VrShared.h`, `VrPublisher.h`, the mapping code in `VrPublisher.cpp` and `xr_layer/layer.cpp`, `main.cpp`, `CornerDisplay.h`, `Corners.h` and the board in `Corners.cpp`, the drawing and text helpers in `OverlaySlipAngleFrontRear.h`, the page's Settings, `Test-Corners`, `Test-VrStacks`, `Test-Toggles` | ready | ready |
| Dependency awareness | ready | All uses of `VR_SHARED_*`, `vrFreeSlot()`, `getVrSlot()`, `isVrOn()`, `monitor_enabled`, `vr_enabled`, `takePressedStack()` and `dynamic_cast` in `main.cpp` were found, listed below | ready | ready |
| Edge case coverage | ready | The spec's experiments and failure modes, plus the ones under Risks | ready | ready |
| Test strategy | ready | `tests/sim-pc.sh build`; `tests/sim-pc.sh unit` with a new line `suite vrslots-eight: ok`; `tests/sim-pc.sh smoke corners toggles window settings move stacks vrlayer vrstacks zoom layouts`. All need the Sim PC, whose availability wasn't checked | ready | ready |

## Key Patterns

**Overlay base class**
- `Overlay.cpp:124-251` `enable()` - makes or destroys window and device; disabling deletes `m_vr`, which hides the quad
- `Overlay.cpp:275-323` `configChanged()` - returns at once while disabled. Places the window, then makes or deletes the `VrPublisher` (`:301-320`). An invalid publisher is deleted and tried again at every call
- `Overlay.cpp:325-342` `isVrOn( m_name )` and `updateOnMonitors()` - read the overlay's own section. These two, `:305` and `main.cpp:424-434` are what must use the shared section
- `Overlay.cpp:349-404` `update()` - `onSample()` once, then `onUpdate()` for the window and for VR, with `m_drawWidth`, `m_drawHeight`, `m_textPx`, `m_drawVr`
- `Overlay.cpp:406-424` `draw()` - the default background uses `<m_name>.background_col` (alpha 0.7) and is drawn before `onUpdate()`, so a layer for the opacity in `onUpdate()` doesn't cover it
- `Overlay.cpp:560-603` `readPlacement()` / `writePlacement()` - section `m_name`; default position from a hash of the name. `readPlacement()` is virtual: override it for the list's default place
- `Overlay.cpp:605-644` `nudgeVr()` - logs "VR stack in slot"; no test looks for that text. Smoke tests do look for `VR slot 0: image ...` (`:491`), so keep that form
- `Overlay.cpp:662-672` defaults: no zoom, text at 100%, no side box. The list needs no change for "zoom and text size don't apply"

**Drawing**
- `OverlaySlipAngleFrontRear.h:619-639` - opacity as one layer around everything; `:668-736` background with round corners and border, `insidePanel()`
- `OverlaySlipAngleFrontRear.h:1141-1160` `stripLayout()` and `:1234-1247` `textStyle()` - Consolas bold, a format kept separately for window and VR because their sizes differ
- `CornerDisplay.h` - `cornerColor()`, `cornerTextColor()`, `cornerDeltaText()` (empty for NAN, where the list wants `-`), `SAMPLE_CORNER_DELTAS`
- `ReferenceLap.h:170` `lapTimeText( t, 2 )`; `:176-179` `laps_reference()`, `laps_sessionBest()` (may be NULL), `laps_lastTime()` (0 = none)
- `Corners.h:87-111` - `times( corner )`, `corners()`, `hasTimes()`, `current()`, `pass()`, `delta( pass )`. Corners are counted from 0 and shown from 1

**Shared memory**
- `VrShared.h:63-112` - sizes, `vrSlot()`, `vrFreeSlot()`, `vrSlotShowing()`, `vrQuadRoom()`
- `VrPublisher.cpp:7-36` - each publisher creates and maps on its own, and keeps counting `textureGen` in its slot
- `xr_layer/layer.cpp:257-279` `openMapping()`, `:236-251` `resetSessionState()` (resets everything through `SessionState()`), `:535-551` `prepareQuads()`

**main.cpp**
- `:349-384` `syncStacks()`, `:386-410` selection, `:413-442` `handleConfigChange()`, `:517-571` `buildPanelState()`, `:646-649` where overlays are created, `:719-733` `openPanels()` (already leaves other overlays alone), `:1004-1007` Toggle, `:1085-1101` select and nudge keys, `:1138` click selects

**Page and commands**
- `PanelMessages.cpp:110-117` toggle, `:471-473` and `:580` `overlays` (any names already work); comment list in `PanelMessages.h:124`
- `ui/panel.html:191-195` styles and `:397-405` the group "Corners"; `:1509-1517` render; `:1556-1565` `sendOnChange()`; `:705-709` `vrLayerLine()`; `:1677` sample state

**Tests**
- `tests/telemetry_tests.cpp:6071-6146` slot tests; `:7746-7752` how the suite `vrslots` is printed; `:7617-7623` `corner-display`; `:7137`, `:7223`, `:7310` tests that fill a `CornerBoard`; `:352-435` accepted and refused toggles
- `tests/smoke.ps1:725-790` `CornerPlan` (laps "12": lap 1 takes 11.0 s, lap 2 11.1 s, its first corner is 0.5 s faster and its second 0.6 s slower), `:3936-4012` `Test-Corners`, `:4197-4320` `Test-VrStacks`, `:1535` `Get-Enabled`, `:1690` `Load-Settings`

## Dependencies

- `VR_SHARED_SLOTS`, `VR_SHARED_MAPPING_SIZE` - consumed by `VrPublisher.cpp:10,17`, `xr_layer/layer.cpp:149,270,277,535-544,568`, `main.cpp:372`, `tests/telemetry_tests.cpp:6074-6096,6123`
- `vrFreeSlot()` - consumed by `main.cpp:378` and `test_vr_free_slot()` (`tests/telemetry_tests.cpp:6087`), which expects all slots to be handed out in order. With slots 0 to 3 for stacks both change. Its suite `vrslots` must still print ok
- `test_vr_slot_places()` - `:6083` is the check with the old numbers
- `VrSlot.Showing()` (`tests/smoke.ps1:522-524`) - maps 4096 bytes and looks at 4 slots: needs 8 slots, and the fallback for a smaller mapping. Used by `toggles`, `gear`, `vrlayer`, `vrstacks`, `zoom`, `layouts`
- `Overlay::isVrOn( name )` - consumed by `Overlay.cpp:305`, `main.cpp:424`
- `getVrSlot()` / `canShowInVr()` - consumed by `Overlay.cpp:301,308,335,484,491,574,593,607,640,642,672`, `main.cpp:366`. -1 means never in VR, and then also `monitor_enabled` is ignored (`:335`). `OverlayDebug` relies on that and on its own `enabled`, default true
- `onSelect()` / `takePressedStack()` (`OverlaySlipAngleFrontRear.h:66-74`) - consumed by `Overlay.cpp:99` and `main.cpp:1138`; knows only stacks
- `g_selectedStack` - set at `main.cpp:387-409,731,879`, read at `:416,1098`
- `CornerDisplay.h` - included by `OverlaySlipAngleFrontRear.h:31` and the tests. It would now need `Corners.h`; there is no cycle, and the test project already compiles `Corners.cpp` and `ReferenceLap.cpp`. Its top comment needs an update
- Projects: add `OverlayCornerList.h` next to `OverlaySlipAngleFrontRear.h` in `iron.vcxproj:197` and `iron.vcxproj.filters:59`. `VrPublisher.cpp` isn't in the test project
- `CLAUDE.md` places that name four slots or only stacks: VR section (`:177-182`), the hotkeys, "Corners of the reference" (`:201`), "Adding a New Overlay"
- Phase 4 adds two overlays the same way, with two of slots 4 to 7

## Conventions

- **Naming**: files `PascalCase.h/.cpp`; functions and methods `camelCase`; runtime functions `module_verb()`; members `m_`, globals `g_`, constants `UPPER_CASE`; config keys `snake_case`. The new section is `CornerList`, which is also the overlay's name
- **Imports**: C headers first, then STL, then own headers with quotes. `#pragma once`. `VrShared.h` has no project headers and no `windows.h`
- **Error handling**: return `false`, empty or NULL and change nothing; `printf( "module: ..." )` in the app, `logf()` in the layer. No exceptions
- **Types**: plain structs with defaults, comments that give units and special values. Spaces inside parentheses, except in the drawing half of `OverlaySlipAngleFrontRear.h`
- **Testing**: one file `tests/telemetry_tests.cpp`, `CHECK()`, `static void test_x()`, a suite line per group. Smoke: `Assert`, `Wait-Until`, `Skip-Time`, `Wait-Skipping`, `[Win]::Capture/Crop/Place`, `Get-Overlay`, `Wait-Rects`

## Risks

1. **The live LAST can't be read from the board.** `times().last` is the last finished pass, and `delta( pass )` is only the difference. "LAST runs live" needs the seconds since the corner's start, which `CornerBoard` keeps private (`m_history.since()`). Smallest change: a getter in `Corners.h`, NAN without a start. In a pass without a start, as after a reset into the middle of a corner, show the last finished pass. `Corners.h/.cpp` aren't in the spec's table
2. **`enabled` defaults to true today.** `main.cpp:428` reads it with `getBool( name, "enabled", true )`, which also adds the key to the settings. For the list use `getValue()` with `is<bool>()`, so that it is off and written only when switched. `buildPanelState()` must not add it either. `setBool()` throws without the section (`Config.cpp:187`); Toggle calls `getBool()` first, which makes it
3. **Whose switches.** The list shows if its own `enabled`, and `enabled` of `OverlaySlipAngleFrontRear`, and monitors or VR are on. Move & resize ignores the last two but not the first two. `OverlayDebug` must keep its own rules
4. **Fallback tests need code they can reach.** The spec wants unit tests with real mappings of 4096 and 8192 bytes, but `VrPublisher.cpp` isn't in the test project and `openMapping()` is static in the layer. Put the "try the full size, then the old one" step where exe, layer and tests can all include it, beside `vrMappedSlots()`, without a new dependency for the layer
5. **How long the old mapping lives.** It lives as long as anyone holds it, also the app's own publishers. When iRacing disconnects, stacks are disabled and their publishers deleted, so after a restart of iRacing a new mapping has the full size. In Move & resize overlays stay on and hold the small one. So never remember "not mapped" for the app's whole run: decide it for each new publisher
6. **Log once.** `configChanged()` tries an invalid publisher again at each settings change, so a message in the constructor would repeat
7. **The layer's log** says "up to %d stacks" (`layer.cpp:277`). `CLAUDE.md` names the text `multi-stack layer`: keep it, and log the number of mapped slots
8. **Never beyond the mapping.** `prepareQuads()` loops to `VR_SHARED_SLOTS`: limit it by the mapped slots. The array of quads and `SessionState::slots` grow with the constant by themselves
9. **Order of the selection.** The list is made before the stacks if it is created at startup, and `syncStacks()` appends stacks. "Stacks first, then the list" must not follow the order in `overlays`. Only overlays that are on count for "more than one", or a single stack would get a mark, which `vrstacks` refuses. Switching the list off while it is selected must select something else
10. **Opacity.** With the base class's background the opacity wouldn't apply to it. Use `hasCustomBackground()` and one layer around everything, as the stacks do
11. **Room in Settings.** The tab must not scroll at 960 x 1000 (`tests/smoke.ps1:2181`), with about 26 px left after phase 1. The line of the legend "Corners" and `cornerCount` has room for the switch, and phase 4 needs three more controls there
12. **The VR message.** `vrlayer` compares the exact texts of `vrLayerLine()` (`tests/smoke.ps1:4145-4158`), so show "Restart iRacing to see the corner list in VR" elsewhere, or only when the new state says so
13. **Sample state and first state.** `state.overlays.CornerList` must be in the page's sample state (`:1677`) too. `$("mine")` spreads `state.overlays`, so the new entry survives there
14. **LAP and corners have different memories.** The session's best lap is read from a file after a restart of the app in the same session; `DriveHistory` isn't. So LAP can have a best time while the corners have none. `laps_lastTime()` 0 and a missing `laps_sessionBest()` show `-`
15. **Pointers.** `laps_reference()` and `laps_sessionBest()` are good only until the next `laps_tick()` or `team_tick()`. Read them and the board once in `onSample()`
16. **Without times.** If `hasTimes()` is false, `times().ref` and all differences are NAN, but best and last exist. The reason `Import or save the reference again` has to show with them or instead of them; decide and test it
17. **Saved place.** Moving is saved in the section `CornerList` by the base class. The smallest window is 30 px each way, far lower than header and LAP at 12 px: rows, room and text size must stay valid there. In VR `vr_height` 0 follows the window's shape
18. **Smoke case.** `Test-Corners` changes the rules and ends with a reset, and `Get-Rects` lists every visible overlay, so the list appears in `Wait-Rects` once it is on. Check "a config without the settings shows no list" first. All cases run with `SLIDE_GUIDE_TEST_VR_LAYER` = 1, so the list also takes a VR slot there: expect index 4 or higher
19. **Smoke time.** `corners` may take 15 s in all after this phase, and a full run took about 267 s of 300 s before this feature. The present time of the case wasn't measured here
20. **Texts elsewhere.** `README.md:142` and `:152` describe Move & resize and the settings only for stacks; the spec doesn't list the file
21. **Not testable here.** Nothing tests the layer in a headset. Only the shared code, the build and the shared memory are covered; the two manual checks in the spec stay with John
22. **Decision log.** Nothing in the code contradicts a logged decision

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
- **Smoke time.** The case `corners`, extended in every phase, has about 30 s in all. One case alone may take at most 120 s
- **No reference or no corners.** The state's `reference` is empty without a lap; `corners` alone is 0 in both cases
- **README.** `README.md:151` lists the settings in the window
- **Decision log.** Nothing in the code contradicted a logged decision
