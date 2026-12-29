# Context Map: corner-practice

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice`. Only docs changed between `f91462b` and HEAD, so the spec's line numbers are right. This map comes from reading only: nothing was built or run, and the Sim PC was not contacted.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and its change, with signatures. Two corrections: `tests/check.sh` and `tests/sim-pc.ps1` have no list of cases (see Dependencies), and `README.md` describes the settings but isn't in the spec |
| Pattern familiarity | ready | Read: `cornerBorders()`/`binTimes()` (`OptimumLap.cpp:12-76`), `LapRecorder::add()` (`ReferenceLap.cpp:25-142`), `laps_*` (`:744-887`), the `opacity` setting from page to config, `LapPlan`/`FakeSim` (`tests/smoke.ps1:661-996`) |
| Dependency awareness | ready | Callers of `cornerBorders`, `binTimes`, `LapTrace::add`, `laps_*` and `Lap::at` found with `rg`, listed below |
| Edge case coverage | ready | The spec's experiments and failure modes, plus the ones under Risks. What Active Reset really does is open, but step 0.4 of the spec says what to build if no recording shows it |
| Test strategy | ready | `tests/sim-pc.sh unit` with a new line `suite corners: ok`, `tests/sim-pc.sh smoke corners reference drivers import settings`, `tests/check-test.sh`. All need the Sim PC, whose availability wasn't checked |

## Key Patterns

- `OptimumLap.cpp:35-76` `cornerBorders()` - marks bins with throttle >= 0.95 (`d.extra` needed; unknown bins count as not full), turns lifts under 0.3 s into full throttle, then takes stretches of at least 1 s. It works **linearly from bin 0 to LAP_BINS**: a stretch that ends at the line gives no border (`end == LAP_BINS`), and only the straight's length looks across the line (`beforeLine`). Bins from `std::lower_bound` on the times
- `OptimumLap.cpp:12-33` `binTimes()` - LAP_BINS + 1 doubles, the last is the lap time. Without `lap.at` estimated from the speed and scaled. Static today
- `LapTrace.h:22-51` `add()` - the rule for "drove on": `step >= 0 && dt > 0 && dt <= 0.25 && step / dt <= 0.15`, after `step += 1` if `step <= -0.5`. This is the rule to move into one shared function
- `ReferenceLap.cpp:41-58, 92-96` - a sample with the same time is ignored **before** the rule above; `passedAt()` interpolates the times of the bins passed, also over the line
- `ReferenceLap.cpp:102-141` - incidents after the line count for both laps for `INCIDENT_DELAY` (`ReferenceLap.h:56`)
- `ReferenceLap.cpp:765-810` `laps_tick()` - track/car change, then session change, then `DISCONNECTED`, then `localRowData()` and `team_myLapPos()` with `ir_SessionTime.getDouble()`. `corners_tick()` should use the same inputs and conditions
- `PanelMessages.cpp:39-46, 162-171` - `getIndex()` accepts only whole numbers from 0 to 100000; then a limit check and `return false`. State numbers are written as `picojson::value( (double)x )` (`:576`)
- `OverlaySlipAngleFrontRear.h:137-168` - reads a setting with `g_cfg.getValue()`, checks `is<double>()`, limits it, and writes with `setValue()`. Use this for `corners_readRules()`: `Config::getInt()` (`Config.cpp:76`) doesn't check the type and inserts the default
- `main.cpp:996-1048` - switch over setting commands, then `g_cfg.save()` and `handleConfigChange()`. `laps_handleConfigChange()` is called at `:421`
- `Garage61File.cpp:189-246` - the row loop. `rows / 60` is the clock, `crossed` says that the line was passed, `lap.time` is only known after the loop
- `ui/panel.html:328-355` (rows), `:1493-1496` (render), `:1533-1543` (typed number: empty restores the state's value, otherwise clamp and round), `:1561` (Enter leaves the field), `:1579` (`renderOnBlur`), `:1630-1658` (sample state). The loop at `:1544` needs a slider, so number-only fields need their own small loop
- `tests/smoke.ps1:661-713` `LapPlan`, `:917-921` `SetPlan()`/`Plan()`, `:962-970` where `Pass()` writes it
- `tests/telemetry_tests.cpp:2835-2880` `Piece`, `pieceLap()`, `withoutTimes()`; `:2899-2959` the corner tests that must stay unchanged; `:6761-6780` how a suite line is printed

## Dependencies

- `OptimumLap.cpp` `cornerBorders()` - consumed by `ReferenceLap.cpp:557, 588` and tests `:2902, 2964, 3022, 3062, 3090, 3145, 3178`. Results must not change
- `OptimumLap.cpp` `binTimes()` - consumed by `cornerBorders()` (`:37`) and `improveOptimum()` (`:135`)
- `LapTrace.h` `add()` - consumed by `LapRecorder::add()` (`ReferenceLap.cpp:49, 73`), `peerAccept()` in `TeamTelemetry.cpp`, `Garage61File.cpp:219` and tests. Extracting its rule touches a file that the spec's table doesn't list
- `ReferenceLap.h` `laps_*` - consumed by `main.cpp:421, 553-556, 756, 945-962` and `OverlaySlipAngleFrontRear.h:171, 348-365, 760-780`. Two new functions, no changed ones
- `Garage61File.cpp` `garage61ReadLap()` - consumed by `LapImport.cpp` and tests (`:2426`, `:2810`, `:4185`). `Lap::at` now also gets into the saved `SGL3` file (`ReferenceLap.cpp:196, 235`), which already supports it. `improveOptimum()` still refuses the lap, because its mark is Unknown
- `PanelMessages.h` `PanelCommand`, `PanelState` - consumed by `PanelMessages.cpp`, `main.cpp`, tests (state test near `:504-541`, limits like `test_opacity()` `:1067`)
- `main.cpp:756` - `corners_tick( status )` goes right after `laps_tick( status )`
- Case names: `tests/sim-pc.sh:11` (`smoke_cases`), `tests/smoke.ps1:5` (`ValidateSet`) and the switch at `:5066-5092`, and `CLAUDE.md`. `tests/check.sh` gets them from `tests/sim-pc.sh cases`, `tests/sim-pc.ps1:198` passes any name on, and `tests/check-test.sh` uses stand-ins, so these need no edit
- Projects: `iron.vcxproj:175, 207`, `iron.vcxproj.filters:24, 72`, `tests/telemetry-tests.vcxproj:91, 114` show where `OptimumLap` is listed. The test project already links `Config.cpp`, `iracing.cpp` and `TeamTelemetry.cpp`, so the runtime half of `Corners.cpp` links there too
- Later phases use `corners_board()`, `CornerBoard::pass()`/`delta()` (phase 2: the pass number is stored per sample and looked up when drawing) and the board plus the reference, session best and last lap times (phase 3, `cornerListRows()`)

## Conventions

- **Naming**: files `PascalCase.h/.cpp`; free functions and methods `camelCase`; runtime functions `module_verb()`; members `m_`, globals `g_`, constants `UPPER_CASE`; config keys `snake_case` under `General`
- **Imports**: C headers first, then STL, then own headers with quotes. `#pragma once`. Pure headers say in their top comment that they have no iRacing, config or overlay dependency
- **Error handling**: return `false`, empty or NULL and change nothing; `printf( "module: ..." )` for the log. No exceptions
- **Types**: plain structs with defaults, short comments behind members that give units and the meaning of special values. Spaces inside parentheses. Only `Garage61File.cpp` is built as C++17
- **Testing**: one file `tests/telemetry_tests.cpp`, `CHECK()`, `static void test_x()`, called from `wmain`. A suite: `const int beforeX = g_failures; ...; if( g_failures == beforeX ) printf( "suite x: ok\n" );`. Smoke: `Assert`, `Wait-Until`, `Wait-Text`, `Skip-Time`, `Wait-Skipping`, `Send-Ignored`, `Set-Control`, `Get-Setting`; a simulated session's config needs `$LapsSetting`

## Risks

- **Settings must fit the window.** `tests/smoke.ps1:2083` asserts that the Settings tab doesn't scroll at the default size of 960 x 1000 (`WindowSize.h`). It has 16 rows of at least 40 px with gaps of 8 px (about 790 px with padding) below the header. Four or five more rows most likely break the `settings` case, and phases 3 and 4 add more controls. Plan a compact group, for example the three numbers in one row, and don't weaken the assertion
- **Same time twice.** The main loop can run more often than iRacing's data. `LapTrace::add()` calls `dt == 0` not continuing, so `DriveHistory::add()` must first ignore a sample with the same time, like `ReferenceLap.cpp:41`, or every pass is broken
- **The shared search for stretches.** `cornerBorders()` is linear, `findCorners()` must go around the line. A lift across the line, or one exactly at it, is treated differently by the two. Keep the linear behavior for `cornerBorders()`, including its order (short lifts filled first, then straights), and do the wrap for `findCorners()` without changing it
- **Unknown bins.** Up to 5% of a lap can be unknown. They count as not full throttle, so a gap of at least `offMs` in a straight looks like a lift, and gaps have no speed or brake. Decide and test it for `findCorners()`
- **`laps_version()` isn't enough.** With no lap before and after, it doesn't change when the track or car does; the spec already asks to check those too. It also doesn't change when the shown optimum improves: compare `Lap::time`. The pointer from `laps_reference()` is only good until the next `laps_tick()` or `team_tick()`
- **Session change.** Offline sessions all have `SubSessionID` 0, so a new one can't be told by its number. `laps_tick()` handles that with `endSession()` on `DISCONNECTED` (`ReferenceLap.cpp:776-780`); the driven history needs the same, or old bests stay
- **`laps_last()` isn't per session.** It is the last lap since the app started: `LapRecorder::interrupt()` keeps `m_last`, and `Lap::session` is only set on copies in `LapStore::offer()`. The new "last lap in this session" time needs its own reset. It should also cover laps that aren't clean, which `offer()` refuses
- **Active Reset is unverified.** Nobody has checked a recording. Do step 0 first (read-only over SSH). If no file shows a reset, build for the variants in the spec, and say in the notes that a recording by John is open. The decision log's assumption "a jump while the time goes on" stays an assumption until then
- **Incidents and breaks.** A change of the count in the same sample as a jump belongs to neither pass before it. A wait for `INCIDENT_DELAY` ends at the break
- **Garage 61 times.** The file can start just before or just after the line, so the time zero is the crossing, not row 0. Bins at the wrap belong to the start or the end by position; keep the values rising and at most `lap.time`, as `ReferenceLap.cpp:132` does. Compute them after `lap.time` is known
- **`FakeSim` yaw rate and speed.** It always has `YawRate` 0.1 and `VelocityX` 40, and `Pass()` writes neither from a plan. `CornerPlan` must set the yaw rate, or all corners turn left. A plan can't drive over 0.15 laps/s, so a lap must take at least 6.7 s. At 40 m/s the default 30 m is 0.75 s before the lift
- **Skipping time and resets.** `Skip-Time` fails the case when the app logs "a lap doesn't count" (`Get-DroppedLaps`, `tests/smoke.ps1:1401`). A simulated reset in a lap that began at the line logs exactly that (`ReferenceLap.cpp:60-61`), so check how the count is compared and do the reset outside a skip, or allow for it
- **Smoke time.** A full run takes about 267 s of 300 s. The new case, extended in every phase, has about 30 s in all, so keep it short and use one app start if possible. One case alone may take at most 120 s (`tests/sim-pc.ps1:213`)
- **No reference or no corners.** The page needs "No reference lap" and "No corners found" apart: the state's `reference` is empty without a lap, `corners` alone is 0 in both cases
- **README.** `README.md:151` lists the settings in the window; the three rules are missing there unless the builder adds a sentence
- **Decision log.** Nothing in the code contradicts a logged decision. "The app doesn't know the track's length" holds for the code read here: laps have speed and times, but no length
