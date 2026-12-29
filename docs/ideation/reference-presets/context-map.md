# Context Map: reference-presets

**Phase**: 2 (extends the map of phase 1, which is kept below)
**Gates**: 5/5 ready
**Verdict**: GO

Phase 2 line numbers are from `8b218ac` on `feat/reference-presets`, with phase 1 (`7490099`) and `origin/main` merged. The scout read code only: nothing was built or run, and the Sim PC was not contacted.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names files and changes. Two more are needed: `Test-Gear` in `tests/smoke.ps1:2396` sends the removed `useLap best`, and `tests/sim-pc.ps1:212,215` stops a smoke case after 120 s (Risks 1 and 2). |
| Pattern familiarity | ready | Read `ReferenceLap.*`, `OptimumLap.*`, `PanelMessages.*`, the command loop in `main.cpp`, `referenceMenu()`, `sampleMetric()`, the page's select and focus code, `FakeSim`, `Test-Reference`, `Test-Import`. |
| Dependency awareness | ready | All uses of `laps_*`, `LapStore`, `useLap`, `lapLabel`, `subsessionId` and `.lap` files were found with `rg` (see Dependencies). |
| Edge case coverage | ready | Listed below, beyond those in the spec. |
| Test strategy | ready | `tests/sim-pc.sh build`; `unit` with a grep for `suite presets: ok`; `smoke reference import menu gear lineup` with greps for `suite reference-presets: ok` and `suite import-presets: ok`; `bun test tests/panel-rules.test.js`. |

Phase 1 status, for reference: 5/5 ready, GO.

## Key Patterns

### Phase 2

- `ReferenceLap.cpp:442-452` `LapStore::offerBest()`: rejects laps that aren't clean, are from another track or come before the car is known; sets `lap.car`; bumps the version; writes. `write()` (405) logs a failure and keeps the lap in memory. The new `offer()` replaces it.
- `ReferenceLap.cpp:413-430` `load()`: resets, returns early without folder, track or car, and its `read` lambda checks the lap's track and car again. Add the session check for the two session files there.
- `ReferenceLap.cpp:517-541` `laps_tick()`: loads when track or car changes, then returns early unless DRIVING. Session handling must come before that return. There is no previous status yet; keep one in a static.
- `OptimumLap.cpp:109-161` `improveOptimum()`: an empty optimum becomes a copy of the lap, including `session`, `car` and `driver`. Set `lap.car` and `lap.session` before calling it: `LapRecorder` leaves `session` at 0. It never changes `optimum.session` later. Deltas become NAN (87).
- `OptimumLap.cpp:34-71` `cornerBorders()` returns bins; % of the lap = `100.0 * bin / LAP_BINS`. It works for best laps without times.
- `PanelMessages.cpp:281-293` (`useLap`) and `237-244` (a string from a fixed list) are the parse patterns; `useLapCommandJson()` (386-394) is the builder pattern. Arrays of objects in the state: `people` (460-467).
- `main.cpp:966-1006`: the setting commands. A `switch` sets the value, then `g_cfg.save()` and `handleConfigChange()`. `UseLap` (918) and `UseImported` (929) are separate branches that save nothing today.
- `OverlaySlipAngleFrontRear.h:303-332` `referenceMenu()`: `add()` writes "label (time)" or "(none yet)". An entry without a command is disabled, so give empty presets a command. `radio` and `checked` are in `MenuEntry` (`ControlPanel.h:22-27`), as is `separatorBefore`.
- `OverlaySlipAngleFrontRear.h:687-721`, in `sampleMetric()`: the reference lap's data, geometry (`geom = lap->geom`, 696), notes and the history restart on `laps_version()`. The spec says `drawPanel()`, but the geometry is taken here. Use `lapSourceAt( *lap, own.spot.pct ).geom`; an invalid position returns the lap's own geometry. An optimum is a lap with `!sources.empty()`.
- `ui/panel.html:844-851` for a select: options are compared through `dataset.options`, rebuilt with `setOptions()` only if not `inUse()`, then `setValue()`. Commands go through `sendOnChange()` and the id also into the `renderOnBlur` list (1484-1485). `.pick select` (81) has the style.

### Phase 1

- `LapRecorder::add()`: invalid position interrupts; another track clears; the same `t` is ignored; `m_trace.add()` says whether the sample continues; `pos.pct < m_prevPct` is the line. A lap that looks clean is delivered `INCIDENT_DELAY` (2.5 s) after the line; `Incident` and `Unknown` ones as soon as they have their time. Leaving the car while a timed lap waits delivers it as `Unknown` in `last()`; `laps_tick()` ignores that return value.
- `lapWrite()` / `parseLap()` (`ReferenceLap.cpp:170-344`): `SGL3` is written, `SGL1` to `SGL3` are read. A file is about 344 KB.
- `LapTrace.h`: a step continues if `0 < dt <= 0.25` and at most 0.15 laps/s; steps back do not. `bin()` is public since phase 1.
- `TeamTelemetry.cpp`: `x.isValid() && ...` is the pattern for an optional variable.
- `tests/telemetry_tests.cpp`: `TestDrive` drives a car; `testLap()` (1813-1834) is clean and has times; `testFolder()` (1860). Suites are blocks in `wmain` with a `before...` failure count (5872-5917).

## Dependencies

### Phase 2

- `LapStore::offerBest()` — `laps_tick()` (`ReferenceLap.cpp:540`) and tests: `test_lap_store()` (`telemetry_tests.cpp:1934-2005`), `test_clean_best()` (3233-3258).
- `LapStore::load()` — `ReferenceLap.cpp:524`; tests 1940-1999, 2234, 2528, 3236. A fourth parameter changes all of them.
- `dropSaved()` / `laps_useBest()` — `main.cpp:921` and tests 1959-2002 only. Nothing needs them any more; remove both.
- `laps_isSaved()` — `referenceMenu()` (317, 325) and `laps_referenceLabel()`. Replace with chosen and shown preset.
- `laps_reference()`, `laps_version()` — `OverlaySlipAngleFrontRear.h:691,700-703`.
- `laps_referenceLabel()` — `main.cpp:546` and the menu (320).
- `laps_best()`, `laps_last()` — `referenceMenu()` only.
- `lapLabel( lap, bool saved )` — `ReferenceLap.cpp:571`, tests 2017-2019. Its texts are checked exactly by smoke `reference`, `lineup` (2704) and `import` (3313, 3320): keep "My best lap 8.0", "My lap 8.0" and "B 8.0". For optimums and session best it needs the preset's name.
- `lapSaveTo()` / `laps_saveImported()` — `main.cpp:935,939` through `LapImport::use()`; tests 2232-2241, 2516-2526.
- `ir_session.subsessionId` — set in `iracing.cpp:407`; nothing uses it yet.
- `useLap` with `"best"` — `PanelMessages.cpp:291`, `PanelMessages.h:24,139`, `OverlaySlipAngleFrontRear.h:324`, tests 2025, **and `Test-Gear` in `smoke.ps1:2396`**.
- `PanelState::reference` — `PanelMessages.cpp:534`, tests 504 and 528, `ui/panel.html:1383` and the sample state (1538).
- No project files change: `OptimumLap` and `ReferenceLap` are in `iron.vcxproj`, its filters and `tests/telemetry-tests.vcxproj` already.
- Later phases build on this: phase 3 adds presets with a `name` to the same command, and phase 4 needs the shown preset, not only the chosen one.

### Phase 1

- `LapPos` — `TeamTelemetry.cpp` (packets, `team_myLapPos()`), `IbtFile.cpp`, the overlay, tests. `incidents` is set only in `team_myLapPos()`, else -1.
- `Lap` — `IbtFile`, `Garage61File.cpp`, `LapImport`, `main.cpp:929-945`, the overlay, `TeamTelemetry.cpp` (`team_lastLaps()`).
- `LapRecorder` — `laps_tick()` (the user), each peer in `TeamTelemetry.cpp`, `IbtFile.cpp`.
- Lap format — also written by `LapFile` in `tests/smoke.ps1:607-623` (`SGL1` / `SGL2`), used by `smoke gear`.

## Conventions

- **Naming**: files PascalCase, free functions camelCase, runtime functions `laps_*` / `team_*`, members `m_x`, globals `g_x`, constants UPPER_CASE.
- **Imports**: system headers in `<>` first, then own headers in `""`; `#pragma once`.
- **Error handling**: return false and leave the output alone; `printf( "laps: ..." )` without paths. No exceptions. Impossible window commands are ignored and logged with `loggedCommand()`.
- **Types**: plain structs with default members; spaces inside parentheses (the overlay header has none); short comments that say why. C++14 except `Garage61File.cpp`: no `std::optional`, structured bindings or inline variables.
- **Threads**: only the main thread touches `g_cfg`, laps and picojson. The page uses `textContent` only.
- **Settings**: read once at startup; code that changes one saves and applies it. After `g_cfg.save()` outside the setting branch, set `keysUnsaved = false`, as the other branches do.
- **Testing**: one executable, `CHECK`, no framework. C++ builds only on Windows through `tests/sim-pc.sh`, which syncs the working tree, so files needn't be committed. Smoke cases log `suite ...: ok` with `Log`.

## Edge cases for the builder

### Phase 2

- `General.reference` can be a number or an object in the file. `getString()` calls `get<std::string>()` on it (`Config.cpp:122-131`); use `getValue()` with `is<std::string>()`. `setValue()` is used without a getter first (`main.cpp:957`); `setString()` needs the section to exist.
- The choice must also be applied after `LoadSettings` (`main.cpp:905-913`), which the smoke tests use, not only at startup.
- `LapImport::use()` returns true even if the save failed (`LapImport.cpp`, last function). Look at `lapImport.state().saveFailed`, or note the result inside the `save` lambda, before choosing "saved".
- An import for another track or car, or without iRacing, also selects "saved". The current track may then have no saved lap and shows a substitute.
- `laps_useLast()` returns true when the file can't be written, because the lap is kept in memory. That counts as success.
- `version()`: compare which lap is shown before and after each operation. The same preset with a new lap (best, saved, session best) is another lap; a better optimum in the same preset is not. A substitute that becomes the chosen preset is.
- `shown()` for "no choice": "saved" or "best". The state's `preset` is the effective choice, so the dropdown is never empty.
- Session number: `endSession()` on DISCONNECTED does nothing with a number, so a reconnect to the same session keeps its laps. `ir_session` keeps its old number and track after a disconnect; call `setSession()` only while connected. Session strings are read again at each new connection.
- `load()` for another track must keep the choice and take the current session.
- A session file with number 0 must never be read, and none may be written without a number.
- An all-time optimum starts empty beside an older best lap, so it can be slower than that. Smoke's "lower than every lap's" holds only for laps driven in the test.
- Corner borders are logged when they change. After a restart with a best lap that isn't beaten they never change, so John would see no line. Start with "nothing logged" after `load()`, so the first clean lap logs them.
- Notes can combine: a substitute's name, "not for an optimum", "no gear in this lap". "Not for an optimum" depends on the lap that is shown, not on the chosen preset.

### Phase 1 (done)

- An incident in the first samples after the line marks both laps; `Incident` wins over `Unknown`; a count that goes down is also another count.
- Times are clamped to the lap time; unknown bins are copied when joining; the total never goes up.

## Risks

### Phase 2

1. **`tests/sim-pc.ps1` stops each smoke case after 120 s** (lines 212 and 215), and the spec doesn't list it. `Test-Reference` already has three app starts and laps of 8 s. New laps of about 10 s, four in turn, each preset picked twice and one more restart may not fit. Measure it with the time in the `== PASS reference (.. s)` line. If needed, raise the limit for this case and note it. The contract's checks through `verify.mjs` also stop a command after 120 s, build included, so run smoke directly with a long timeout.
2. **`smoke gear` breaks** if `useLap best` goes and line 2396 stays. Send `{ cmd: 'reference', preset: 'best' }` there. The spec's validation commands don't include `gear`; run it.
3. **Exact file lists in `Test-Reference`**: `(Get-Laps) -ceq $best` (3192) and `"$best $saved"` (3198) fail, because the first clean lap also writes `.optimum.lap`, `.session-best.lap` and `.session-optimum.lap` (`FakeSim` has `SubSessionID: 1`). The menu texts at 3197 and 3201 change too, and 3210 must become "the saved file stays".
4. **The substitute step needs a prepared state.** After one clean lap every own preset is filled except the saved one. To see "My best lap" instead of session optimum, a best lap must exist before the first lap of the session: write one with `LapFile`, or restart with another session number, for which `FakeSim`'s fixed YAML needs a parameter. That best lap must be slower or faster on purpose, because it also decides the borders: `LapFile` has throttle 0.5 everywhere, so it gives no corners.
5. **`FakeSim` for the lap plan**: `Throttle` is always 0.5, so there are no full-throttle stretches; the plan must drive it. `PlayerCarMyIncidentCount` is an int: `Set()` writes a float, so add an int write like `SetGear()`. Position comes from `Lap.Pct()` (8 s laps) and `Lap.Last()` returns 8; both need the plan. Keep the speed under 0.15 laps/s everywhere, not only on average. `VelocityX` doesn't matter for corner times: they come from the clock.
6. **A new lap counts about 2.5 s after the line**, not at it. The smoke check "after the line and not before" must allow for that, and a lap with an incident must have its count change before the line or well after the 2.5 s.
7. **The page's text**: `Wait-Text 'reference'` compares the whole text of `#reference`. Give the dropdown another id and keep it out of that element. With a substitute the text gets "(no Session optimum yet)".
8. **Times in the dropdown's options** change after nearly every lap, so the options are rebuilt often; `inUse()` protects an open list. `Set-Choice` in the smoke tests picks by the whole option text.
9. **A short loss of the connection in offline testing** calls `endSession()` and empties the session laps. That is the contract's rule; don't add a delay without asking, but say it in the notes if it shows up.
10. **Four writes of about 344 KB in one frame**: measure on the Sim PC as the spec says. Over 5 ms, write one file per frame; then the exit path and a change of track must write what is still waiting.
11. **Docs**: `README.md:104-111` says "My best lap" deletes the saved lap and "at most two files per track and car". `CLAUDE.md:99,151,174-180` says there is no setting for the reference and that `useLap` changes no setting. In phase 1 the builder left `CLAUDE.md` alone because no agent message can authorize changing it, and put the text in `implementation-notes-phase-1.html`. Do the same for this phase's text.
12. **Unit suites**: put the new cases in their own block with `suite presets: ok`. The changed store tests stay in `laps` and `cleanlaps`, whose lines are also acceptance checks.

Decision log: no contradiction with the code found. `Test-Reference` and `dropSaved()` still follow the old rule that "My best lap" deletes the saved lap, which this phase replaces on purpose.

### Phase 1 (what is still relevant)

- `INCIDENT_DELAY` is 2.5 s, measured in 226 `.ibt` files on the Sim PC; `telemetry-tests.exe --ibt` lists such files.
- `improveOptimum()` refuses a lap that is an optimum itself; copy one as a starting point instead.
- Unknown positions aren't full throttle, so a short gap counts like a short lift.
- The Sim PC is shared: runs from other worktrees wait for each other, so a long wait isn't a failure.
