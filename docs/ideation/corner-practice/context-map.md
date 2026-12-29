# Context Map: corner-practice

**Phase**: 2
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice`. Phase 1 is committed as `661cee2`. This map comes from reading, plus one local run of `bun test tests/panel-rules.test.js` (73 pass, before any change). Nothing was built, and the Sim PC was not contacted. The phase 1 sections are kept at the end; their line numbers are from before `661cee2`.

## Gates

| Gate | Status (phase 2) | Evidence | Phase 1 |
| --- | --- | --- | --- |
| Scope clarity | ready | The spec names files and changes. Three additions: `Corners.h/.cpp` (corner number of a pass, see Risks 1), `README.md` (table of metrics, `:72-73`), and one more test loop (`tests/telemetry_tests.cpp:5181`) | ready |
| Pattern familiarity | ready | Read: the gear and driver strips, histories and `drawPanel()` in `OverlaySlipAngleFrontRear.h`, `Gear.h`, `DriverStrip.h`, `Rows.h`, `LayoutShare.cpp`, the page's metric rules, palette and `drawPlot()`, `CornerPlan` and `Test-Corners` | ready |
| Dependency awareness | ready | All uses of `GRAPHS`, `validMetric()`, `graphValues()`, `graphNeedsExtra()`, `isGear()` and `metricCode()` found with `rg`, listed below | ready |
| Edge case coverage | ready | The spec's experiments and failure modes, plus the ones under Risks | ready |
| Test strategy | ready | `bun test tests/panel-rules.test.js` (runs on the Mac), `tests/sim-pc.sh unit` with a new line `suite corner-display: ok`, `tests/sim-pc.sh smoke corners palette choices graphs gear metrics menu drivers layoutfile share`. The last two need the Sim PC, whose availability wasn't checked | ready |

## Key Patterns

- `OverlaySlipAngleFrontRear.h:908-940` `drawGearStrip()` - sections from `gearX( from )` to `gearX( to + 1 )` in whole pixels, text with `drawStripText()`, dark line `0x14171c` with `drawStripEdge()`
- `OverlaySlipAngleFrontRear.h:943-956` `drawStripText()` - draws nothing if the strip is lower than 9 px or the text doesn't fit. It returns void, so "number and difference, else only the number" needs a return value or a check of its own
- `OverlaySlipAngleFrontRear.h:1000-1014` `drawDriverStrip()` and `DriverStrip.h:103` `driverSections()` - joins equal ids and drops ids < 0. That is exactly the rule for pass numbers. Don't use `gearSections()`: it drops everything that isn't -1 to 15 and joins short neutrals
- `Gear.h:20` `addGears()` - adds whole numbers without values between. `Gear.h:100` `gearStripHeight( h, false )` - 4 to 20 px
- `OverlaySlipAngleFrontRear.h:508-526` `Trace`, `:549-580` `resizeHistory()`, `:832` `restartHistory()`, `:840` `separateSamples()` - `drivers` shows every place a new history needs. `restartHistory()` builds a new `Trace` and calls `resizeHistory()`, so it needs no edit of its own
- `OverlaySlipAngleFrontRear.h:645-707` `drawPanel()` - strips are at the bottom, `graphH = max( h - stripsHeight( p, h ), lineThickness() + 1 )`. Transform is a translation to the area inside the border, with a clip layer pushed under it
- `OverlaySlipAngleFrontRear.h:726-826` `sampleMetric()` - notes with `addNote()`, sample data only if `!live && m_uiEditEnabled`; the branch per graph is at `:808-818`
- `Rows.h:67` `GRAPHS`, `:91` `graphNeedsExtra()`, `:112` comment at `graphValues()`, `:284` `validMetric()`
- `LayoutShare.cpp:9-24` `CODES` - used: `A-Z`, `0-9`, `a-d`. Free: `e` onward. `/` and `,` are separators
- `ui/panel.html:433-521` - the block between the two `Metric rules` comments is all that `tests/panel-rules.test.js` runs, so the "me only" rule must be inside it. The refusal is at `:473`
- `ui/panel.html:556` (`gear` in `LINES`, only for its chip), `:580-660` `drawPlot()` with `HEIGHT`, `:775` `createChip()`, `:923-941` `renderPalette()`, `:950` creates the palette's chips once
- `Corners.h:80-111` `CornerBoard` - `pass()`, `delta( pass )`, `corners()`, `hasTimes()`, `current()`. `corners_board()` is the runtime one
- `tests/smoke.ps1:717-783` `CornerPlan`, `:991-995` `SetCornerPlan()`, `Corners()`, `Reset()`, `:3923-3972` `Test-Corners`
- `tests/telemetry_tests.cpp:7558-7566` - how a suite is counted and printed

## Dependencies

- `Rows.h` `validMetric()` - consumed by `Layout.cpp:66` (reading layouts, files and shared ones), `:345`, `:378`, `:491` (`dropMetric()`), `PanelMessages.cpp:246`. The rule there covers all of them, so `Layout.cpp` needs no change. The exception is `Layout.cpp:184` in `convertOldLayout()`, which checks only `graphLabel()`; old settings can't have the new id, and `readLayout()` drops an invalid one afterwards
- `Rows.h` `GRAPHS` - consumed by `graphLabel()`, `addMenu()` (`OverlaySlipAngleFrontRear.h:278`), tests `:686`, `:4416`, `:5181`, `:5716`. Append at the end: `oneStack()` (`:4416`) uses the first five for `mate1`
- Tests that must change because of the new graph: `:686-698` (skip it like slip and gear), `:5181-5183` (parses a command for every driver: expect `validMetric()`), `:5706-5722` (table of codes and "one for each driver": ask `validMetric()`, add the new code). The spec names only the first and the last
- `metricCode()` - consumed by `codesOf()`, which silently leaves out a metric without a code
- `testdata/metric_drops.json` - consumed by `tests/panel-rules.test.js` and `test_metric_drops()` (`tests/telemetry_tests.cpp:4942`). A case with `who` = `mate1` must have the result `Invalid`; the unit test accepts a refused command only with that. The contract's check needs at least one `cornerDelta` case that isn't `Invalid`
- `stripsHeight()` - consumed by `buttonRect()` (`:210`), `gearStrips()` (`:871`) and `drawPanel()` (`:671`), always for the bottom. Don't add the top strip to it, or the menu button and gear strips move up
- `OverlaySlipAngleFrontRear.h` - included only by `main.cpp:41`. It doesn't include `Corners.h` yet
- `main.cpp:756-759` - `laps_tick()`, then `corners_tick()`, before the overlays update, so `onSample()` sees this frame's pass
- Smoke lists: `tests/smoke.ps1:3237` (`$graphs`, used at `:3277-3286` for the menus of several drivers), `:3529-3530` (`$ids`, `$labels`) with the loop `foreach ($i in 9..0)` at `:3532`, which must become `10..0`. `$GraphHalves` (`:2580`) is a list of curves and can stay
- Projects: add `CornerDisplay.h` next to `DriverStrip.h` in `iron.vcxproj:212`, `iron.vcxproj.filters:77`, `tests/telemetry-tests.vcxproj:119`
- Phases 3 and 4 extend `CornerDisplay.h` and use `cornerColor()` for the list

## Conventions

- **Naming**: files `PascalCase.h/.cpp`; functions and methods `camelCase`; runtime functions `module_verb()`; members `m_`, globals `g_`, constants `UPPER_CASE`; config keys `snake_case` under `General`; graph ids are short, this one is `cornerDelta`
- **Imports**: C headers first, then STL, then own headers with quotes. `#pragma once`. Pure headers say in their top comment that they have no iRacing, config or overlay dependency, so `CornerDisplay.h` shouldn't need the runtime half of `Corners.h`
- **Error handling**: return `false`, empty or NULL and change nothing; `printf( "module: ..." )` for the log. No exceptions
- **Types**: plain structs with defaults, comments that give units and special values. Spaces inside parentheses in most files, but not in the drawing half of `OverlaySlipAngleFrontRear.h`: match what is around. Only `Garage61File.cpp` is C++17
- **Testing**: one file `tests/telemetry_tests.cpp`, `CHECK()`, `static void test_x()`, called from `wmain`, a suite line per group. Smoke: `Assert`, `Wait-Until`, `Skip-Time`, `Wait-Skipping`, `[Win]::Capture/Crop/Row`, `Set-Layout`, `Get-Overlay`

## Risks

1. **A section can't know its corner's number yet.** The history holds pass numbers, and the spec wants the corner's number in the section (`2 +0.09`). `CornerBoard` has `delta( pass )` but no corner for a pass, and `current()` is only for now. Smallest change: keep the corner beside `m_deltas` in `startPass()` (`Corners.cpp:328-336`) and add a getter. It should stay what it was when another reference is loaded. Corners are counted from 0 there and shown from 1. `Corners.h/.cpp` aren't in the spec's table
2. **Made-up sections in Move & resize.** `delta()` knows no made-up passes, and -1 means none. `Trace::showingSample` says which history it is, so drawing can look up a sample difference and number instead. Samples are added as time passes, like the sample gears, so the strip fills from the right
3. **Hiding the chip.** `.chip` has `display: inline-flex` (`ui/panel.html:88`), which beats the `hidden` attribute. It needs a rule like `.pick[hidden]` (`:80`). `state` can also be drawn with another driver while the chip exists, so set it in `renderPalette()`
4. **The panel menu.** `addMenu()` makes an entry for every graph and driver, disabled if impossible. The spec wants it offered only under "Me", so skip it by `validMetric()`. Then the lists in the `menu` smoke case differ between "Me" and the others
5. **Drawing order and coordinates.** Only guides, tint, curves, title and readout get the translation and the lower height. The gear strips, driver strip and fade lines take `h` of the whole inside. Set the transform back before `PopLayer()`. `drawTitle()` and `drawReadout()` use `h` for the text size (`fitTextPx()`), so give them the height below the top strip. Without the metric nothing may change
6. **Low rows.** In a row of 30 px, 26 are inside the border and a strip is 4 px, too low for text (9). The area for curves keeps its minimum of `lineThickness() + 1`, but with several strips it can overlap the bottom ones
7. **`graphValues()` and `lineColors()`** have fallbacks (NAN, yaw's color). Return early in `drawMetric()` and don't add samples of values, as for gears
8. **Title notes.** Order: no reference lap (`laps_reference()` is NULL), then no corners, then `!hasTimes()`. They belong only to live data. In the last case passes still count, so the strip shows sections in the darker gray
9. **Values at the limits.** `cornerColor()` is gray up to and including 0.05 s, and 0.051 must already differ clearly. A small negative number must not become "-0.00" if that isn't wanted; decide and test it
10. **A new reference while driving** starts a new pass (`Corners.cpp:264`), so one corner can have two sections. Old ones keep their color, as the spec says
11. **Smoke case.** With laps "12" lap 1 (11.0 s) stays the best lap, since lap 2 takes 11.1 s; its first corner is 0.5 s faster and its second 0.6 s slower. So full green and full red are expected, and gray in the third. `Test-Corners` now changes the rules and ends with a reset: put the check of the strip before that, or set the rules back. The strip is at the top of the panel, where helpers like `TopCenter()` and `CountText()` look for curves and text, so crop to the strip
12. **Smoke time.** A full run took about 267 s of 300 s before this feature, and phases 3 and 4 add to the same case. The seconds that phase 1 added weren't measured here
13. **Texts elsewhere.** `CLAUDE.md` (Layout, Metrics, Gear entries) says that metrics have any of four drivers; the page and the overlay comments too. `README.md` has a table of metrics that the spec doesn't list
14. **Decision log.** Nothing in the code contradicts a logged decision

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
- `binTimes()` - consumed by `cornerBorders()`, `improveOptimum()` and now `CornerBoard::setReference()`
- `LapTrace::add()` - consumed by `LapRecorder::add()`, `peerAccept()`, `Garage61File.cpp` and tests
- `laps_*` - consumed by `main.cpp` and `OverlaySlipAngleFrontRear.h`
- `garage61ReadLap()` - consumed by `LapImport.cpp` and tests. `improveOptimum()` still refuses such a lap, because its mark is Unknown
- `PanelCommand`, `PanelState` - consumed by `PanelMessages.cpp`, `main.cpp`, tests
- Case names: `tests/sim-pc.sh:11` (`smoke_cases`), `tests/smoke.ps1:5` (`ValidateSet`) and its switch, and `CLAUDE.md`. `tests/check.sh` gets them from `tests/sim-pc.sh cases`
- Projects: `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj`
- Later phases use `corners_board()`, `CornerBoard::pass()`/`delta()` (phase 2) and the board plus the reference, session best and last lap times (phase 3, `cornerListRows()`)

## Risks (phase 1, still useful)

- **Settings must fit the window.** The `settings` smoke case asserts that the Settings tab doesn't scroll at 960 x 1000. Don't weaken it
- **Same time twice.** The main loop can run more often than iRacing's data; `CornerBoard::add()` ignores a sample with the same time
- **`laps_version()` isn't enough.** It doesn't change when the shown optimum improves: compare `Lap::time`. The pointer from `laps_reference()` is only good until the next `laps_tick()` or `team_tick()`
- **Session change.** Offline sessions all have `SubSessionID` 0
- **`laps_last()` isn't per session.** It is the last lap since the app started
- **Incidents and breaks.** A wait for `INCIDENT_DELAY` ends at the break
- **`FakeSim`.** A plan can't drive over 0.15 laps/s. At 40 m/s the default 30 m is 0.75 s before the lift
- **Skipping time and resets.** `Skip-Time` fails the case when the app logs "a lap doesn't count". A simulated reset in a lap that began at the line logs that, so do the reset outside a skip
- **Smoke time.** The case `corners`, extended in every phase, has about 30 s in all. One case alone may take at most 120 s
- **No reference or no corners.** The state's `reference` is empty without a lap; `corners` alone is 0 in both cases
- **README.** `README.md:151` lists the settings in the window
- **Decision log.** Nothing in the code contradicted a logged decision
