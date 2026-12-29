# Context Map: reference-presets

**Phase**: 4 (extends the maps of phases 1 to 3, which are kept below)
**Gates**: 5/5 ready
**Verdict**: GO

Phase 4 line numbers are from `4a75d97` on `feat/reference-presets`, with phases 1 to 3 done. Phase 3 line numbers are from `42456cc` and phase 2 ones from `8b218ac`, so many have moved. The scout read code only: nothing was built or run, and the Sim PC was not contacted.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and its change. One consequence it doesn't name: `Test-Reference` (`tests/smoke.ps1:3364-3367`) breaks as soon as the strip exists, and must change too (Phase 4 risk 1). `Overlay.*`, `StackLayout.h`, `ReferenceLap.*` and `ui/panel.html` need no change. |
| Pattern familiarity | ready | Read `Gear.h`, the gear history, strips, box and samples in `OverlaySlipAngleFrontRear.h`, the box and drag code in `Overlay.cpp`, `StackLayout.h`, `LapStore`, `improveOptimum()`, `lapSourceAt()`, the main loop, `Test-Gear`, `Test-Reference`, `LapPlan`, `FakeRelay`. |
| Dependency awareness | ready | Uses of `gearStripHeight`, `gearSections`, `stripsHeight`, `getSideBox`, `laps_shown`, `lapSourceAt`, `team_myName` and `applySavedPos` were found with `rg` (see Dependencies). |
| Edge case coverage | ready | Listed below, beyond those in the spec. |
| Test strategy | ready | `tests/sim-pc.sh build`; `unit` with a grep for `suite drivers: ok`; `smoke drivers`; `smoke gear reference lineup vrstacks`. Run smoke directly with a long timeout. |

Earlier phases, for reference: phases 1, 2 and 3 were each 5/5 ready, GO.

## Key Patterns

### Phase 4

- `Gear.h:18-26` `addGears()`: works for any whole numbers, so also for driver ids.
- `Gear.h:29-50` `gearSections()`: **not usable for drivers.** It drops what isn't `validGear()` (-1 to 15) and joins a 0 shorter than half a second to the section before it, and the user's id is 0. -1 is reverse there, but "no data" for drivers. `gearText()` and `gearColor()` don't fit either. Write a small function for sections of equal ids >= 0; the unit tests need it as pure code.
- `Gear.h:100-104` `gearStripHeight( h, false )`: the driver strip's height, 16 pixels in a row of 120 (116 inside the border).
- `OverlaySlipAngleFrontRear.h:466-478` `Trace`, `499-524` `resizeHistory()`: `gears` is copied by hand there. A new vector needs the same, padded with -1. `restartHistory()` (754) goes through it.
- `OverlaySlipAngleFrontRear.h:685-708`, in `sampleMetric()`: the reference branch. `known`, `lap` and the restart on `laps_version()` are there, and `addGears()` at 736. The new id belongs beside it, for every graph.
- `OverlaySlipAngleFrontRear.h:347-371`: `hasGear()`, `stripsHeight()` (static), `getSideBox()`. `buttonRect()` (185-194) uses `stripsHeight()` for drawing and for clicks, so a strip counted there moves the menu button by itself.
- `OverlaySlipAngleFrontRear.h:590-637` `drawPanel()`: strips, `graphH`, the tint, and the box after `PopLayer()`. `790-807` `gearStrips()`, `833-875` `drawGearStrip()`, `891-922` `drawGearBox()`, `925-944` `gearLayout()`.
- `gearX()` (816) puts sections on whole pixels without a seam. Use it for the driver strip too.
- `Overlay.cpp:274-297` `configChanged()` reads `getSideBox()`, chooses the side and places the window without saving. `538-553` `placedByUser()` removes the box first. `381-388`: the box in VR, by share of the width. All of this follows from `getSideBox()`.
- `ReferenceLap.cpp:822-825` `laps_shown()` and `OptimumLap.cpp:169-174` `lapSourceAt()`: the two inputs from phase 3. An empty `driver` is the user.
- `main.cpp:748-768`: `laps_tick()`, then blocks that call `handleConfigChange()` once on a change (`hadVrLayer`, `prevStatus`). The pattern for the new check, which must come before the overlays' `update()` (792).
- `tests/telemetry_tests.cpp:3359-3420` `test_team_presets()`: `pieceLap( threeCorners( a, b, c ) )` with `drivenCar` gives an optimum with corners of several drivers, and `driverAt()` reads it. `6522-6530`: a suite block with its own `before...` count.
- `tests/smoke.ps1:2402-2563` `Test-Gear`: box and rect checks, `Get-VrPanel`, `[Win]::Crop`, the menu button above a strip (2485). `233-261` `GearsAt()` / `Gears()`: read a strip along one line, with the gears' colors fixed inside.
- `tests/smoke.ps1:571-623` `LapPlan`, `912` `DrivePlan()`: laps that differ per corner; b (9.9 s) is fastest in the second corner.
- `iron.vcxproj:207`, `iron.vcxproj.filters:72`, `tests/telemetry-tests.vcxproj:114`: the `Gear.h` lines to put `DriverStrip.h` beside.

### Phase 3

- `TeamTelemetry.cpp:89-97` (`encodeBody()`) and `307-315` (`readTelemetry()`): the `lap` object, with `car` and `incidents` only when known.
- `TeamTelemetry.cpp` `peerAccept()`: counts finished laps in `Peer`; `team_newLaps()` hands each one out once, to `laps_tick()`.
- `LapRecorder::add()`: sets `drivenCar`; a lap on which the car changed isn't complete.
- `LapStore`: `offer()`, `offerTeam()`, `restartTeam()`, `choose()`, `shownIndex()`, `updateVersion()`, `entries()`. Every change that makes a preset another lap has a number of its own.
- `improveOptimum()` refuses a lap that has `sources`, so the team optimum starts as a plain copy of the session optimum.
- `PanelMessages.cpp:281-289`: `reference` takes a `name` only for `mateOptimum`. `validDriverName()`: 1 to 128 bytes.
- `General.reference` and `General.reference_mate` are read in `laps_handleConfigChange()` with `getValue()` and `is<std::string>()`.

### Phase 2

- `LapStore::offer()` rejects laps that aren't clean, are from another track or come before the car is known; `write()` logs a failure and keeps the lap in memory.
- `load()`: resets, returns early without folder, track or car, and checks the lap's track, car and session again.
- `laps_tick()`: loads when track or car changes; session handling and teammates' laps come before the early return when not DRIVING.
- `cornerBorders()` returns bins; % of the lap = `100.0 * bin / LAP_BINS`. It works for best laps without times.
- `main.cpp:1009-1024`: the setting commands set the value, then `g_cfg.save()` and `handleConfigChange()`.
- `referenceMenu()`: "label (time)" or "(none yet)". An entry without a command is disabled.
- `ui/panel.html`: a select's options are rebuilt with `setOptions()` only if not `inUse()`.

### Phase 1

- `LapRecorder::add()`: invalid position interrupts; another track clears; the same `t` is ignored; `pos.pct < m_prevPct` is the line. A lap that looks clean is delivered `INCIDENT_DELAY` (2.5 s) after the line; `Incident` and `Unknown` ones as soon as they have their time.
- `lapWrite()` / `parseLap()`: `SGL3` is written, `SGL1` to `SGL3` are read. A file is about 344 KB.
- `LapTrace.h`: a step continues if `0 < dt <= 0.25` and at most 0.15 laps/s. `bin()` is public.
- `tests/telemetry_tests.cpp`: `TestDrive` drives a car; `testLap()` is clean and has times; `testFolder()`.

## Dependencies

### Phase 4

- `getSideBox()` — only `Overlay::configChanged()` (`Overlay.cpp:291`). It must depend on the layout and `laps_shown()`, and the main loop has to call `handleConfigChange()` when that changes.
- `stripsHeight()` — `buttonRect()` (191), `drawPanel()` (608), `gearStrips()` (794). All three must agree. `gearStrips()` starts at `h - stripsHeight()`, so with the driver strip below, the gear strips end above it.
- `drawPanel()` uses `strips[0]` and `strips[1]` for the tint and the compared number (607, 613, 812, 911). **Keep the driver strip out of the `strips` vector.**
- `drawGearBox()` is only drawn if `strips` isn't empty (634). It must also be drawn for the driver strip alone.
- `gearLayout( int )` — `drawGearStrip()`, `drawGearBox()`. It widens byte by byte, which is wrong for UTF-8.
- `Trace` — only `OverlaySlipAngleFrontRear.h`.
- `handleConfigChange()` (`main.cpp:412`) also registers hotkeys and calls `laps_handleConfigChange()` before it places the overlays, so choosing a preset places the box at once. The check in the main loop then sees the change and calls it once more, which is harmless; remember the new value there to avoid it.
- `lapSourceAt()` — `sampleMetric()` (695) for the geometry, and tests.
- `laps_shown()` — `main.cpp`? No: only `OverlaySlipAngleFrontRear.h:697-698`, and from this phase the main loop.
- `team_myName()` — the user's short name. It can be empty and can change while the app runs.
- Smoke: `$OtherRect` in `Test-Reference` and `Test-LineUp`; only `Test-Reference` ever shows the team optimum. `tests/check.sh` takes its list from `tests/sim-pc.sh cases`, so it needs no change. `tests/sim-pc.ps1` doesn't check names.

### Phase 3

- `LapPos` / `makeLapPos()` — `TeamTelemetry.cpp`, `IbtFile.cpp:166` (no car there), the overlay, tests.
- `LapRecorder` — `laps_tick()`, `Peer::recorder`, `IbtFile.cpp`.
- `Lap` — also `IbtFile`, `Garage61File.cpp`, `LapImport`, `main.cpp`. `drivenCar` isn't in the file format; `Lap::car` stays the user's own.
- `Peer` / `PeerTable` — `TeamTelemetry.cpp`, tests. `g_peers` is cleared by another team key and by `team_shutdown()`.
- `PRESETS`, `PRESET_COUNT`, `validPreset()`, `presetName()` — `PanelMessages.cpp`, `main.cpp`, the overlay, `lapLabel()`, tests.
- `PresetEntry` — `PanelMessages.cpp`, the overlay's menu, tests, `ui/panel.html`.
- `team_names()` — `main.cpp:544`, the overlay (249), `laps_presets()`: everyone in `g_peers` plus the user's own name.
- The relay (`relay/src/lib.rs`) reads only `v`, `name`, `seq` and `ts`.

### Phase 2

- `LapStore::offer()` / `load()` — `laps_tick()` and tests.
- `laps_reference()`, `laps_version()` — `OverlaySlipAngleFrontRear.h`. `laps_referenceLabel()` — `main.cpp`.
- `lapLabel()` — its texts are checked exactly by smoke `reference`, `lineup` and `import`.
- `lapSaveTo()` / `laps_saveImported()` — `main.cpp` through `LapImport::use()`; tests.
- `ir_session.subsessionId` — set in `iracing.cpp:407`, used by `laps_tick()`.

### Phase 1

- `LapPos::incidents` is set only in `team_myLapPos()`, else -1.
- Lap format — also written by `LapFile` in `tests/smoke.ps1` (`SGL1` / `SGL2`), used by `smoke gear`.

## Conventions

- **Naming**: files PascalCase, free functions camelCase, runtime functions `laps_*` / `team_*`, members `m_x`, globals `g_x`, constants UPPER_CASE.
- **Imports**: system headers in `<>` first, then own headers in `""`; `#pragma once`. Pure headers say in a comment that they have no iRacing, overlay or config dependency.
- **Error handling**: return false and leave the output alone; `printf( "laps: ..." )` without paths. No exceptions. Impossible window commands are ignored and logged with `loggedCommand()`.
- **Types**: plain structs with default members; spaces inside parentheses (parts of the overlay header have none); short comments that say why. Both project files set `stdcpp17` for one configuration entry each (`iron.vcxproj:170`, `tests/telemetry-tests.vcxproj:86`), for `Garage61File.cpp`; write everything else as C++14: no `std::optional`, structured bindings or inline variables.
- **Threads**: only the main thread touches `g_cfg`, laps and picojson.
- **Settings**: read once at startup; code that changes one saves and applies it. This phase adds none.
- **Testing**: one executable, `CHECK`, no framework. C++ builds only on Windows through `tests/sim-pc.sh`, which syncs the working tree, so files needn't be committed (new ones neither, as long as they aren't ignored). Smoke cases log with `Log` and `Assert`.

## Edge cases for the builder

### Phase 4

Names and colors:
- `DriverColors` as in the spec has no way to learn the user's name: `id( "" )` is the user and `shortName( 0 )` needs `team_myName()`. The pure class can't call that. Add a parameter or a setter, and note it.
- The user's name can be empty (unknown) or change while the app runs. Then a stored short name is out of date, and which others clash with it changes too. Working the short names out from the names each time avoids that.
- Two similar names of one word ("Paul", "Pauly") have no last name for the second rule. The spec doesn't say what then; keeping the same text for both is the simplest reading.
- Capitals for accented letters: "é" must stay one character. `toupper()` on bytes damages UTF-8. The unit tests check what the chosen function does with it.
- Spaces at the start or end, several spaces, names of one or two characters ("B" stays "B"), an emoji (two UTF-16 units), damaged UTF-8.
- From the seventh driver on the colors repeat without the user's: with ids from 0, `1 + ( id - 1 ) % 5`.
- `id()` gives a new number at the first call, so the order is that in which drivers are first shown. A teammate in another car never gets one, unless it is called for them.

History:
- Only store an id where `known` is true. `lapSourceAt()` with an invalid position returns the lap's own `driver`, which is a real name or the user.
- Without live data, or with sample data in Move & resize, the id is -1, so the box needs a text for "nobody", for example "-" as for an unknown gear.
- A substitute that gives way to the team optimum is another `laps_version()`, so the reference curves restart, by the existing rule. Curves of other metrics stay. "The curves don't move" can therefore be checked with a metric of the user, not with the reference's own.
- When the preset changes, the strip must go in the same frame: decide by `laps_shown()` when drawing, not by what is in the history.
- Several reference metrics in one panel have a history each. One that was just added has a short one. Taking the first metric's then loses the strip for a while; take the longest, or per sample the first known id.
- The team optimum with only the user's laps is blue all the way, with the user's name. That is no substitute: `restartTeam()` copies the session optimum. A substitute is shown only if neither the user nor a teammate has a clean lap in this session.

Drawing:
- `m_drawBox.width` scales with the zoom and in VR, so size the name by the box's width (about 22 pixels in 48) and also limit it by the height. In a low row with three gears there is little left: share the height as `drawGearBox()` does.
- White, yellow and pink sections need a dark text; the gear strip's digits are white. The spec gives no color for the text.
- Very low rows: `graphH` is already kept above zero, but a panel with three gears and the driver strip can use up the height.
- A panel without a reference metric in a stack that has one gets no strip and nothing beside it, as with gears.

When the box is there:
- The condition per stack is "has a reference metric, in front or back, and `laps_shown()` is `teamOptimum`". Changing the layout already goes through `handleConfigChange()`.
- Move & resize: a drag runs its own message loop inside `DefWindowProc`, so the main loop, `laps_tick()` and the new check wait until it has ended ("A drag keeps this loop waiting", `main.cpp:815`). No extra flag is needed. The check then runs before `applySavedPos()`; both read the saved row, so the order doesn't matter.
- Disconnecting in offline testing empties the team's laps (`endSession()`), and another session, track or car does too: the box goes away, and the check must also see those.

### Phase 3 (done)

- `car`: empty, over 64 characters, control characters, not ASCII or not a string; `inc`: -1, 1.5, 100001, a string, null. Each is left out alone; the packet stays valid.
- A lap without a car counts nowhere. A car that becomes known or unknown during a lap drops it. A lap that waits for incidents keeps the car it was driven with.
- Teammates' laps are taken also while the user isn't in the car, but dropped after iRacing closed.
- Team best and team optimum start again from the user's laps after `load()`, `setSession()` and `endSession()`.
- A team lap never becomes "my best lap" and never changes the borders. Without a best lap the borders are `{0}`, so laps are compared whole.
- A teammate who changes cars gets a new optimum, which is another lap for `version()`. A better one in the same car is not.
- The chosen teammate is in the list exactly once. `mateOptimum` without a valid name counts as no choice.

### Phase 2 (done)

- `General.reference` can be a number or an object in the file. The choice is also applied after `LoadSettings`.
- `version()`: the same preset with a new lap is another lap; a better optimum in the same preset is not. A substitute that becomes the chosen preset is.
- `endSession()` does nothing with a session number, so a reconnect to the same session keeps its laps.
- An all-time optimum starts empty beside an older best lap, so it can be slower than that.
- Notes in a title can combine: a substitute's name, "not for an optimum", "no gear in this lap".

### Phase 1 (done)

- An incident in the first samples after the line marks both laps; `Incident` wins over `Unknown`; a count that goes down is also another count.
- Times are clamped to the lap time; unknown bins are copied when joining; the total never goes up.

## Risks

### Phase 4

1. **`Test-Reference` will fail without changes** (`tests/smoke.ps1:3364-3367`, the only place that shows the team optimum):
   - The window is 48 pixels wider, so `Get-Overlay $p $OtherRect` throws in `Get-Rows` and `Open-Menu`. It needs `100 100 448 240`, cropped to 400 columns.
   - `BrakeLevel()` (180) takes the curve's height from the whole row. With the strip, level 1 reads as about 2, so `'153'` doesn't match.
   - B's orange `ffb02e` counts as brake red there (`r > 200 && b < 80`), as front slip in `CountTrace()`, and as brake in `TopCenter()`. Crop the strip off, and give the height that is left.
   - The menu button is 16 pixels higher, so `Open-Menu`'s click at `120 - 19` misses. `Test-Gear` clicks at `120 - 17 - 19`.
   - `Test-Reference` takes 97 s of the 120 s that `tests/sim-pc.ps1:212` allows. Don't add steps.
2. **Id 0 is the user and also neutral in `gearSections()`.** Reusing that function would quietly give short corners of the user to the driver before.
3. **The time of `Test-Drivers`** (120 s limit). A plan that fits: write a slow best lap with `LapFile` (for example 12 s) and choose `teamOptimum` in the config, so the app starts with a substitute. Its throttle is 0.5 all the way, so its borders are `{0}`; the user's first lap replaces it and brings the corners. B's plan `b` from the start gives the first team lap about 13 s after it begins (0.4 + 9.9 + 2.5 s). The user's laps of `LapPlan` then take over corners: with lap 1 the first corner, with lap 3 the third, B keeps the second. Check these times and corners against `LapPlan.Corners`.
4. **For the box to appear while the user has only the substitute, the user's own first clean lap must not come first**: it starts the team optimum too. Start the user's plan after B's lap, or accept incidents (`x`) in the user's first laps. Without a position the row is flat, so check the box and the window then, and the colors later.
5. **Colors in captures**: a section of a strip is exact, so compare within 3 as `Near()` does, along a line that misses the text (for one strip in a row of 120 about y 104 or 105, near its top). `GearsAt()` has the gear colors fixed inside; add a parameter or a sibling. Text in the box is blended at its edges: use `BrightestColor()`, which gives the full color for text on black.
6. **The background gear's pink is also `ff5fc4`**, the third driver's color, and white is the fourth's. In a panel with two gears and the strip, a pink number and a pink name can stand below each other. The spec chose both, so leave it, and note it.
7. **`gearLayout()` converts bytes to `wchar_t`.** A name with accents comes out wrong. Convert with `MultiByteToWideChar( CP_UTF8 )`, and use the length in UTF-16 for the text range.
8. **`handleConfigChange()` on every frame** if the remembered value isn't updated, or is compared with another condition than `getSideBox()` uses. It registers hotkeys each time. A counter in the log while testing shows it.
9. **"No general strip system"** (spec, The strip, 5): generalize only what both need, such as a filled section and a text in the box.
10. **`CLAUDE.md`** is in the spec's list, but in phases 1 to 3 the builder left it alone, because no agent message can authorize changing it, and put the proposed text in the implementation notes. Do the same. README: the strip belongs near lines 77-78 (the box) and 111 (Team session optimum), with the note that one color all the way is normal when one driver is quickest everywhere.
11. **The acceptance check** looks for `suite drivers: ok` in the unit output, and runs `smoke drivers` and `smoke gear vrstacks` by exit code. `verify.mjs` stops a command after 120 s, build included, so `smoke gear vrstacks` can time out there; run smoke directly as well.

Decision log: no contradiction with the code found. The strip and box of the gear metric exist as the plan assumes, `lapSourceAt()` gives the driver, and a team optimum only takes laps from the user's own car.

### Phase 3 (built; what the notes say)

1. The team presets have no files; `mateOptimum` is kept by name in `m_mates`.
2. "Heard in this session" is everyone since the app started or the team key changed.
3. B first drives with `DriveLap()`, which sends no car and incidents, like older versions, and later with `DrivePlan()`.
4. `BrakeLevel()` has six levels: 1 to 4 are the user's laps, 5 is B's and 0 is C's, which is also what a flat row gives.
5. Keep every simulated speed under 0.15 laps/s, and the lap time within 0.5 s of the measured one. `"last"` is sent with one decimal.
6. `FakeRelay` sends no echoes, so leaving out the user's own name is only tested in the unit tests.
7. Texts: "Team best lap: Pauly (1:46.8)" in the lists, "Team best lap (Pauly) 1:46.8" in the window's line.

### Phase 2 (built; what the notes say)

1. `smoke gear` sends `{ cmd: 'reference', preset: 'best' }`. Run it too when presets change.
2. The file list in `Test-Reference` is exact: `best optimum saved session-best session-optimum`.
3. The laps of `LapPlan` are 10.2, 10.1 and 10.0 s, the optimum is 8.5 s, and later laps take 8.2 s with an incident.
4. A new lap counts about 2.5 s after the line, not at it.
5. `Wait-Text 'reference'` compares the whole text of `#reference`; the dropdown is `#preset`.
6. A short loss of the connection in offline testing empties the session laps. That is the contract's rule.
7. Four files in one frame take 2.6 to 2.8 ms, at most 3.2 ms.
8. An ordinary lap in an optimum's file is ignored, because it could never be improved.

### Phase 1 (what is still relevant)

- `INCIDENT_DELAY` is 2.5 s, measured in 226 `.ibt` files on the Sim PC; `telemetry-tests.exe --ibt` lists such files.
- `improveOptimum()` refuses a lap that is an optimum itself; copy one as a starting point instead.
- Unknown positions aren't full throttle, so a short gap counts like a short lift.
- The Sim PC is shared: runs from other worktrees wait for each other, so a long wait isn't a failure.
