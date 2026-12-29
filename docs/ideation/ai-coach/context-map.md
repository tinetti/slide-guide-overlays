# Context Map: ai-coach

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Scouted read-only in `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-ai-coach` (HEAD `152c6e4`). Paths below are relative to it. Nothing was built or run. Items marked "unverified" are inferences.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 2 new and 13 modified files with a concrete change for each; every insertion point was found (see Integration Points). Small open choices are listed under Gap Decisions. |
| Pattern familiarity | ready | Read `parseLap()`, `lapFileStem()`, `lapsFolder()`, `laps_tick()` in `ReferenceLap.cpp`, all of `LapImport.cpp`, the file dialogs in `ControlPanel.cpp`, and command and state code in `PanelMessages.cpp`. |
| Dependency awareness | ready | The new module has no consumers yet. Consumers of `PickFor`, `chooseFile()`, `PanelCommand`, `PanelState`, `$LapsSetting` and `smoke_cases` are mapped below, and so is what phases 2 and 3 need. |
| Edge case coverage | ready | Concrete list below, from the spec plus what the code adds (invalid position, name lengths, restarting SessionTime, similar extensions, thread left at exit). |
| Test strategy | ready | Unit suite `sessions` in `tests/telemetry_tests.cpp`, smoke case `coach`, and exact commands through `tests/sim-pc.sh`. |

## Key Patterns

- `ReferenceLap.cpp:174-360` - binary format: 3-byte magic plus version digit, `put()` / `putText()` (1 length byte, at most `MAX_TEXT` = 128), and `parseLap()` with a bounds-checked `get` lambda, `isfinite` checks and `validGear()`. It fills a local object and moves it to `out` only on success. These helpers are `static`; SessionLog needs its own.
- `ReferenceLap.cpp:362-393` - `fileName()` logs only the name, never the folder. `lapFileStem(track, car)` is public: reuse it for the file name.
- `ReferenceLap.cpp:740-755` - `lapsFolder()`: config string UTF-8 to wide, else `SHGetKnownFolderPath(FOLDERID_LocalAppData)` + `\SlideGuideOverlays\laps`. Copy for `sessions`. It uses `getString`, which inserts the default into the config.
- `ReferenceLap.cpp:757-802` - `laps_tick()`, the model for inputs: ignore a carPath over `MAX_TEXT`; require DRIVING and `localRowData(d)`; `team_myLapPos()`; `readSlipGeom("OverlaySlipAngleFrontRear")`; `ir_SessionTime.getDouble()`. A static `last` status detects connecting and disconnecting. `ir_session` keeps the last session after iRacing closes.
- `ReferenceLap.cpp:814-822` - `laps_handleConfigChange()`: type-checked reading with `g_cfg.getValue()` + `is<T>()`, which adds nothing to the config. The spec points here for reading the settings.
- `LapImport.cpp:8-46, 71-78` - a job in a `shared_ptr` captured by a detached thread, with atomics for `stop` / `done`. The thread can outlive its owner safely. SessionLog differs only by waiting up to 2 s at exit.
- `util.h` - `saveFile()` (temporary file, then rename) and `replaceFile()` are for whole files, not for an append log. `loadFile()` doesn't check `ftell`.
- `ControlPanel.cpp:546-618` - `chooseFile()` and `showPicker()`; `:78-90` has `utf8ToWide` / `wideToUtf8` (static there).
- `PanelMessages.cpp:12-46` - `getStr`, `getBool`, `getFloat`, `getIndex` (whole numbers 0 to 100000, which covers 0 to 10000 GB with one more limit check).
- `tests/telemetry_tests.cpp:1855-1900` - `writeBytes()`, `exists()`, `testFolder()` (non-ASCII folder name that doesn't exist yet; the test deletes its files). `inScratchFolder()` (~5187) is for config tests and requires that no other files are left.

### Data types (`Rows.h:12-60`)

`SlipGeom`, `RowData` (slip.vx/vy/yawRate/steer, gear with `GEAR_UNKNOWN` = -128, extra, throttle, brake, lat, lon, delta = NAN) and `LapPos` (valid, pct, track, lastLap, onPit, incidents, car). `makeLapPos()` gives an invalid position for pct outside 0..1 or a track name over 64 characters. `LapPos::car` is empty if carPath isn't a `validCar()` (1 to 64 printable ASCII).

The record adds up: 4 + 4 + 2 + 16 + 1 + 1 = 28 bytes; at 60 Hz that is 6.05 MB per hour. After pit road and `extra`, 6 bits remain for the session number (0 to 63), so clamp it.

## Integration Points

| File | Where | What |
| --- | --- | --- |
| `main.cpp` | after `laps_tick( status )`, line 749 | `sessions_tick( status )` |
| `main.cpp` | `handleConfigChange()`, line 419, beside `laps_handleConfigChange()` | the natural hook for "reads the config only when it changed". It also runs on the first status change, on every setting and on `loadSettings` |
| `main.cpp` | lines 818-835 | branch for the new `PickFor` before `picked.what != PickFor::Layout`, which otherwise starts a lap import |
| `main.cpp` | command chain 854-1033 | `recordSessions`, `sessionsMaxGb`, `sessionsFolderDefault` fit the final `switch`, which saves and calls `handleConfigChange()`. `pickSessionsFolder` belongs beside ImportLap (933) and changes no setting. The picked folder needs its own save, `keysUnsaved = false` and `handleConfigChange()`, as `chooseSavedLap` does |
| `main.cpp` | `buildPanelState()`, 514-566 | fill the sessions state from published values |
| `main.cpp` | after the loop, 1125-1133 | `sessions_shutdown()` near `team_shutdown()` |
| `ControlPanel.h` | line 34 | `enum class PickFor { Ibt, Garage61, Layout }` + the new one |
| `ControlPanel.cpp` | `showPicker()`, 601-618 | the last `else` means Layout, so a new value needs its own branch |
| `PanelMessages.h` | enum line 17, `PanelState` 83-117, command list 119-167 | new types, fields and documentation |
| `PanelMessages.cpp` | `parsePanelCommand()` 83-359, `panelStateJson()` 458-601 | parsing and `o["sessions"]` |
| `ui/panel.html` | `<main id="settings">` 310-401, `render()` 1461, `sendOnChange` 1508, handlers from ~1525, sample state ~1630 | the group, rendering, commands, and sample data (or the page breaks in a normal browser) |
| `iron.vcxproj` 175/206, `iron.vcxproj.filters` 24/71, `tests/telemetry-tests.vcxproj` | beside `ReferenceLap` | the new .cpp and .h. The test project already links Config, iracing and TeamTelemetry |
| `tests/telemetry_tests.cpp` | `wmain()` suites from ~6850 | `const int before = g_failures; ... printf( "suite sessions: ok\n" )` only if nothing failed |
| `tests/smoke.ps1` | `ValidateSet` line 5, `$LapsSetting` line 19, `switch` near the end | the new case and the sessions folder |
| `tests/sim-pc.sh` | `smoke_cases`, line 12 | add `coach`; `tests/check.sh` reads the list through `cases` |

## Dependencies

- `ControlPanel.h` `PickFor` / `PickedFile` - consumed by `main.cpp:818-835, 885, 935` and `ControlPanel.cpp:601-618, 685, 864`
- `ControlPanel.cpp` `chooseFile()` - consumed by `showPicker()` (3 calls) and `showSaveDialog()`; their behavior must not change
- `PanelMessages.h` `PanelCommand` / `PanelState` - consumed by `main.cpp`, `LapImport.h`, `tests/telemetry_tests.cpp`. `test_panel_state()` asserts exactly 39 top-level keys (`tests/telemetry_tests.cpp`, end of the test): adding `sessions` makes it 40
- `tests/smoke.ps1` `$LapsSetting` - used in the configs of `toggles`, `status`, `stacks`, `graphs`, `gear`, `metrics`, `lineup`, `menu`, `reference`, `drivers`, `vrstacks`, `zoom`, `layouts`, `share`, `import`, `updateinstall`. It is a fragment inside `"General":{...}`, so appending `,"sessions_folder":...` reaches them all
- `SessionLog.*` - no consumers yet. Phase 2 takes `const std::vector<SessionSample>&` (`spec-phase-2.md:87`) and replays it through `DriveHistory`; phase 3 flushes the queue before reading the latest session (`spec-phase-3.md:64`)

## Conventions

- **Naming**: files PascalCase; types PascalCase; free functions camelCase; runtime functions `module_verb()` (`laps_tick`, `team_init`); members `m_`, globals `g_`, constants UPPER_CASE; config keys snake_case; commands camelCase
- **Imports**: `#pragma once`; system headers, then standard, then own; no precompiled header; each header's top comment says what it is for and which thread uses it
- **Error handling**: return false or an error string for the user, log with `printf( "module: ..." )`; no exceptions of our own. The log holds file names, not folders
- **Types**: plain structs with defaults; UTF-8 `std::string` for names, `std::wstring` for paths
- **Format**: 4 spaces, braces on their own line, spaces inside parentheses, short comments that give the reason. C++14 except `Garage61File.cpp`, so no `std::filesystem`: use Win32 (`FindFirstFileW` and so on)
- **Threading**: only the main thread touches `g_cfg`, `ir_session`, overlays and picojson. The writer thread gets copies and publishes values under a mutex or as atomics
- **Testing**: `CHECK()` in `tests/telemetry_tests.cpp`; smoke cases use `Assert`, `Wait-Until` (real time) and `Skip-Time` / `Wait-Skipping` (driving time). Don't name a helper `near`: it is a macro in the Windows headers

## Edge Cases

- 0, 1 and 10,000 samples; a file cut at every byte of the header and the last two records; a partial record cut off before continuing
- Values beyond the 16-bit range (clamp), NAN or infinity from telemetry, gear unknown (-128), incidents unknown (-1) or above 32767 (`MAX_INCIDENTS` is 100000, so clamp or treat as unknown)
- Position invalid while on track: nothing in the record says so. `FakeSim` starts with `LapDistPct` = -1
- Same SessionTime twice; SessionTime going back; another `SessionNum`; pct jumping back while time goes on (Active Reset)
- Session number 0: a new file per app start and per connection; never continued
- Track, car or number changing while connected; session text not there yet (empty track or car)
- Different track and car names giving the same file stem: compare the header
- Limit 0; exactly at the limit; only the current file and over it; config of the wrong type, negative, fractional or above 10000 counts as 2
- Folder missing, a file in its place, not writable, gone while writing; non-ASCII names
- Files that end like ours but aren't: `FindFirstFileW( L"*.sgsession" )` can match longer extensions through short names, so check the exact suffix and the header
- Switch off or folder changed with samples still queued: write them to the old file first
- Exit while a write hangs

## Test Strategy

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite sessions'
tests/sim-pc.sh smoke coach settings reference import layoutfile
bun test tests/panel-rules.test.js
```

- `sessions_*` needs live irsdk variables, so keep the choice of file, trimming, queue limits and writing in functions that take folder, info and samples as parameters. The contract also wants "nothing is recorded while the switch is off" and "a folder that can't be written gives a reason" in the unit suite, so the writer must be usable without iRacing.
- Extend `test_panel_command` / `test_panel_state` for the commands and state.
- Smoke models: `Test-Settings` (2064) for settings and restart, `Test-Import` (3855) for `FakeSim` after a dialog, `Test-LayoutFile` (4519) for dialogs. `Open-Picker`, `Select-File`, `Push-Button`, `Get-Pickers` are at 3837-3853.
- `FakeSim` has session number 1 by default, `new FakeSim(int)` sets another, and it keeps running while the app restarts. Use `SetLapping` or `SetPlan` for a valid position. It publishes no `SessionNum`.

## Gap Decisions for the Builder

- **Used space while recording is off**: `sessions_tick()` returns at once then, but the page shows "153 MB used". Decide whether the thread measures once at start and after a folder change, or the page shows it only when recording is on.
- **Trimming after the limit is lowered**: the spec trims when a file is opened and every 50 MB. A lower limit otherwise takes effect late.
- **Invalid position**: skip such samples (simplest, matches "a gap in time shows everything else") or mark them.
- **Time in the file name**: the header is UTC; the spec doesn't say whether the name is local or UTC.
- **Geometry**: the header holds it once per file, so a changed axle setting during a session isn't recorded.
- **Car name**: laps accept carPath up to 128 characters, `LapPos::car` only 64. Take info.car from `ir_session.carPath` as `laps_tick()` does.

## Risks

- **Folder picker**: `chooseFile()` always calls `SetFileTypes` and sets `FOS_FILEMUSTEXIST`. A folder dialog needs `FOS_PICKFOLDERS`, without file types. Keep `FOS_NOCHANGEDIR` and `FOS_FORCEFILESYSTEM`: `config.json` is read from the working directory.
- **Smoke helper can't type into a folder dialog as it is**: `[Win]::FileBox` (`tests/smoke.ps1`, ~350) finds only edit boxes with id 1148 or 1001. The folder dialog's box likely has id 1152 (unverified), so extend `FileBox`.
- **The settings page must fit the window**: `Test-Settings` line 2084 asserts no scrolling at the default 960 x 1000. Corner practice had to cut the row height from 40 to 36 px to fit its own group, and it isn't merged here yet. Both groups together may not fit. Keep the Sessions group compact and run `smoke settings`.
- **Real sessions must not be deleted**: the limit deletes files. Put `sessions_folder` into `$LapsSetting` before the first smoke run of the new code, and compare the real folder before and after. Cases without `$LapsSetting` never use `FakeSim`, and recording is off by default.
- **Thread left at exit**: after the 2 s, `main()` returns and static objects are destroyed. The queue, mutex and state must live in a `shared_ptr` held by the thread, as in `LapImport`, not in globals.
- **Locking**: never hold the queue's mutex during file work, or the main loop stalls, which is the failure this design avoids.
- **Skipped time in smoke tests**: `Skip-Time` pushes many samples within a fraction of a second while the thread wakes once a real second. The limit of 5 minutes should drop samples only while the folder can't be written. Wait in real time (`Wait-Until`) for the file.
- **Reader's time offset**: `DriveHistory::add()` (branch `ideation/corner-practice`) sees a break when `droveOn()` fails. After an app restart SessionTime usually goes on, so add an offset only if the time goes back or `sessionNum` changes.
- **Merge conflicts**: `ideation/corner-practice` isn't in `origin/main` and changes `main.cpp`, `PanelMessages.*`, `ReferenceLap.*`, `ui/panel.html`, `tests/smoke.ps1`, `tests/sim-pc.sh`, both project files and `tests/telemetry_tests.cpp`. Keep additions together and small. `origin/main` is one commit ahead (`298e6d9`, slip formula tests), without overlap with SessionLog.
- **Smoke time**: a full run has a limit of 300 s; the contract estimates 8 to 22 s left after corner practice. Keep `coach` short and print its time.
- **Shared Sim PC**: runs wait for each other, so a check with a short timeout can fail while only waiting (`docs/ideation/learnings.md` on the corner practice branch).
- **Documentation**: `CLAUDE.md` lists the smoke cases, settings and unit test subjects; update them, and the top comment of `tests/telemetry_tests.cpp`.

### Decision log against reality

- "Corners, passes, clean marks and reference times come from Corners.h": `Corners.h` / `Corners.cpp` exist only on `ideation/corner-practice` and `feat/marker-bell`, not here or on `origin/main`. This doesn't block phase 1, which uses none of it, but phase 2 must stop until it is merged, as its spec says.
- "about 7 MB per hour" (contract) against 6 MB (spec): the 28-byte record gives 6.05 MB. Use 6 in the page text, as the spec does.
- No other logged decision was contradicted by the code that was read.
