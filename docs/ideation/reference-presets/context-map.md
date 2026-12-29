# Context Map: reference-presets

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Line numbers are from commit `40811ee` on `feat/reference-presets`; gear (#43) and text sizes (#46) are merged. The scout read code only: nothing was built or run, and the Sim PC was not contacted.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and change. Exploration found one gap: step 0 may need `IbtFile.h/.cpp` or a small reader in the tests (see Risks 1). |
| Pattern familiarity | ready | Read `ReferenceLap.h/.cpp`, `LapTrace.h`, `IbtFile.cpp`, `Rows.h:1-52`, the lap, gear and `.ibt` tests, and `FakeSim`. |
| Dependency awareness | ready | All users of `Lap`, `LapRecorder`, `LapStore`, `LapPos` and the file format were found with `rg` (see Dependencies). |
| Edge case coverage | ready | Listed below, including existing tests that a naive incident delay would break. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` with a grep for `suite optimum: ok` and `suite cleanlaps: ok`, then `smoke reference import`. |

## Key Patterns

- `ReferenceLap.cpp:22-80` `LapRecorder::add()`: invalid position interrupts; another track clears; the same `t` is ignored; `m_trace.add()` says whether the sample continues; `pos.pct < m_prevPct` is the line. A finished lap waits in `m_finished` / `m_waiting`, and is dropped when `waited < 0 || waited > 3`. An unchanged lap time counts only after 1.5 s; the time must be within 0.5 s of `m_measured`.
- `ReferenceLap.cpp:99-227` `lapWrite()` / `parseLap()`: order is magic, bins, 4 floats (time, geometry), driver/track/car (length byte + text, max 128), flags, nine floats per bin, gears. The reader finds gears from the end of the file (`file.size() - LAP_BINS + i`, line 211) and checks the exact size (line 203). Both must change for `SGL3`, whose header has a variable length and ten floats per bin. A bad gear byte is damage, even in an empty bin.
- `ReferenceLap.cpp:325-335` `offerBest()`: checks track, car and faster time, sets `car`, bumps the version only without a saved lap, writes.
- `LapTrace.h:20-47`: a step continues if `0 < dt <= 0.25` and at most 0.15 laps/s, and steps back do not. `bin()` and `valid()` are private (76-77): bin = `min( LAP_BINS - 1, (int)( pct * LAP_BINS ) )`.
- `TeamTelemetry.cpp:812`: `ir_Gear.isValid() && ...` is the pattern for an optional variable. Without the check, a missing variable reads 0.
- `tests/telemetry_tests.cpp`: `TestDrive` (1606-1647) drives a car at a sample rate and publishes lap times late; `testLap()` (1782); `sameRow()` (1803); `testFolder()` (1827); `oldLapBytes()` (2568) writes `SGL1`. Suites are blocks in `wmain` with a `before...` failure count, e.g. 5231-5243.

## Dependencies

- `Rows.h:29` `LapPos` — `TeamTelemetry.cpp:314` (packets), `:816-821` (`team_myLapPos()`), `IbtFile.cpp:166`, `OverlaySlipAngleFrontRear.h:482,524`, tests. Keep the four arguments of `makeLapPos()` and set `incidents` on the result in `team_myLapPos()`, only if the position is valid; everything else then stays at -1.
- `ReferenceLap.h:17` `Lap` — `IbtFile`, `Garage61File.cpp:189`, `LapImport`, `main.cpp:932-939`, `OverlaySlipAngleFrontRear.h:303,660`, `TeamTelemetry.cpp:966-971`. New fields with defaults compile everywhere.
- `LapRecorder` — `ReferenceLap.cpp:379,415` (the user), `TeamTelemetry.cpp:388` (each peer, `p.ts / 1e6` as clock), `IbtFile.cpp:134,167`.
- `offerBest()` — only `laps_tick()` (`ReferenceLap.cpp:416`) and the tests.
- `team_myLapPos()` — `laps_tick()`, `TeamTelemetry.cpp:839` (the packet; `incidents` is not sent until phase 3), and the overlay.
- Lap format — also written by `tests/smoke.ps1:589-607` (`LapFile`, `SGL1` / `SGL2`). It can stay, because old formats are still read; `smoke gear` uses it.
- `OptimumLap.h/.cpp` — new, no consumer in the app until phase 2. Add the `.cpp` and `.h` beside `ReferenceLap` in `iron.vcxproj:174,204`, `iron.vcxproj.filters:23,69` and `tests/telemetry-tests.vcxproj:90,111`.

## Conventions

- **Naming**: files PascalCase, free functions camelCase (`lapRead`), runtime functions `laps_*` / `team_*`, members `m_x`, globals `g_x`, constants UPPER_CASE.
- **Imports**: system headers in `<>` first, then own headers in `""`; `#pragma once`.
- **Error handling**: return false and leave the output alone; `printf( "laps: ..." )` without paths. No exceptions.
- **Types**: plain structs with default members; spaces inside parentheses; short comments that say why. C++14 except `Garage61File.cpp`, so no `std::optional`, structured bindings or inline variables.
- **Testing**: one executable, `CHECK`, no framework. C++ builds only on Windows through `tests/sim-pc.sh`, which syncs the working tree, so new files needn't be committed first.

## Edge cases for the builder

- The incident count changes in the first sample after the line: it marks both laps.
- The count becomes -1 halfway, or is -1 from the start; `Incident` wins over `Unknown`. A count that goes down (new session) is also another count.
- `m_measured` and `m_startedAt` should use the interpolated crossing; `at[0]` is 0.
- After scaling and rounding to float, a time can end just above the lap time. Clamp it, or our own file is refused as damaged.
- In a finished lap the first bins hold samples from just after the finish line (`m_trace` is replaced at the line and filled across it at the next one). Times need their own handling there.
- Joining must copy unknown bins too, but `LapTrace` can't unset a bin. Build a new `LapTrace` from the known bins; then `LapTrace.h` needn't change.
- Rebuilding `at` in float can round a tiny gain away or upward. The total must never go up, so test that on the stored values.
- `lapWrite()` must refuse source drivers over 128 bytes too; the count of sources must fit in a byte. Without sources, every source byte should be 0.
- `throttle` counts only with `extra`; decide what unknown bins mean for a full-throttle stretch.

## Risks

1. **Step 0 can't be done in `listIbt()` alone.** `listIbt()` (`telemetry_tests.cpp:2774`) only gets finished `Lap`s. The row reader, `Var` and `readAt()` are private to `IbtFile.cpp:13-46`, which the spec doesn't list. Either add an optional row callback to `ibtReadLaps()` or read the header again in the test file. `PlayerTrackSurface` is an int: 0 = off track, -1 = not in the world (`irsdk_defines.h:188-192`).
2. **There may be no `.ibt` file on the Sim PC.** The gear run's notes say there was none (`docs/ideation/gear-metric/context-map.md`, phase 1 notes). Then use the spec's fallback: 1.5 s, noted as unmeasured for John's live check.
3. **The delay can lose laps that count today.** `TestIbt` ends 1 s after the last line and expects that lap (`telemetry_tests.cpp:2006,2069`); `test_lap_recorder()` has laps that end 2.0 s after the line and expect to be counted. With a wait of `INCIDENT_DELAY` for every lap, some of these fail, and so does the promise that imports work as before. Suggested: a lap that is already `Unknown` doesn't wait for incidents, since waiting can't make it clean. That covers imports, teammates and older tests, because their count is -1. It is a small departure from the spec's step 3; record it in the notes.
4. **The user leaves the car or resets within the delay.** Today the lap is delivered about 0.3 s after the line; with the delay it would be dropped, also for "Use my last lap". Suggested: once the time is known, deliver the lap anyway, as `Unknown` if the wait was cut short. Test it.
5. **Existing tests need changes**: `testLap()` must be `Clean`, or the `offerBest()` checks in `test_lap_store()` fail; offsets and sizes in `test_lap_files()` (1876-1895); `test_gear_files()` expects `SGL2` from `lapWrite()` (2609-2617), so it needs a helper that writes `SGL2` bytes, like `oldLapBytes()`.
6. **`FakeSim`** (`smoke.ps1:626-690`): the row is 64 bytes, and `Gear` is at 60. Add `PlayerCarMyIncidentCount` (type 2, int) at offset 64 and change the row length 64 in the header array to 68. There is room: 19 variables end at 3760, before the row at 4096. `Set()` writes floats; use an int write like `SetGear()` for anything but 0.
7. **`smoke reference`** waits 20 s for the first best lap (`smoke.ps1`, "my first complete lap is kept as the best"). A lap is 8 s, so with a delay up to 2.5 s it can take about 18.5 s. It should fit, but it is the first place to look if it fails.
8. **Log line "laps: no incident count"**: log once, only when connected and driving, from the runtime part and not from the recorder, which also handles teammates and files.
9. **Docs**: `README.md:104` says "Going off track doesn't rule a lap out", which becomes wrong. `README.md:109` and `CLAUDE.md:176-179` describe the recorder and `SGL2`. The gear phase 1 notes say `CLAUDE.md` needed the user's go-ahead; if editing it is refused, report the text instead.
10. **Sim PC**: runs from other worktrees wait for each other, and the grid lines session uses it too. `verify.mjs` stops a command after 120 s, so run smoke checks directly with a long timeout.

Decision log: no contradiction with the code found. `SGL2` is taken by gear, as the contract says.
