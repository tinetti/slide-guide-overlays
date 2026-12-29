# Context Map: faster-smoke-tests

**Phase**: 3
**Gates**: 5/5 ready
**Verdict**: GO

Phase 3 was scouted read-only on the Mac at 4ddbf1a (branch `ideation/faster-smoke-tests-phase-3`). Nothing was built or run on the Sim PC, so its reachability and all step times are unverified. Phase 3 line numbers are from before any phase 3 edit. All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/`.

**Phase 2 is not in this branch.** It is 54f5e7b on `ideation/faster-smoke-tests-phase-2` (PR #56, open), although the contract says that phase 3 is blocked by it. `git merge-tree` finds no conflict between it and the current HEAD. It also has its own, longer version of this file, so a new version here will conflict in `context-map.md`. Its phase 2 findings can be read with `git show 54f5e7b:docs/ideation/faster-smoke-tests/context-map.md`.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Two new files and nine modified ones, each with its exact places found (Places to change). Two small gaps in the spec have an obvious answer: closing the clock in tests, and two readers of `[Lap]::Clock` in `drivers`. |
| Pattern familiarity | ready | `vrLayerReader()` (`VrLayerSetup.cpp:27-32`), its call (`main.cpp:732-733`) and its tests (`tests/telemetry_tests.cpp:4253-4258`) were read, and so were both simulators and `Test-LineUp`. |
| Dependency awareness | ready | All callers of `nowSec()`, `nowUs()`, `SampleClock`, `FramePace`, `sampleRowData()` and `Lap.Clock` are listed below. |
| Edge case coverage | ready | Concrete list under Risks: order of step and row, stale event, callbacks already past the pause check, restart, dead app, forced failure. |
| Test strategy | ready | `tests/sim-pc.sh unit` with `suite test-clock: ok`; `smoke lineup` five times in a row and with `SMOKE_FORCE_FAIL=1`; then once the other cases with a simulator. |

Phase 1 was 5/5 ready, GO. Phase 2 was 5/5 ready, GO (in its own branch).

## Places to change (phase 3)

### The app

- `TeamTelemetry.cpp:606-614`: `nowSec()` and `nowUs()`. `g_seq` (`:667`) uses `system_clock` and stays real, so `<chrono>` is still needed here.
- `OverlaySlipAngleFrontRear.h:583`: `m_sampleClock.due(...)` takes milliseconds, so `clock_sec() * 1000`. This is the file's only use of `std::chrono`; `#include <chrono>` (`:42`) can go.
- `OverlaySlipAngleFrontRear.h:803`: `sampleRowData(GetTickCount64() / 1000.0)`.
- `Overlay.cpp:347-360`: `FramePace` with `QueryPerformanceCounter`, in milliseconds.
- `Overlay.cpp:362`: `onSample()`. Return right after it while skipping. That also leaves out `Present( 1, 0 )` (`:404`) and the `Flush` for a hidden window.
- Stay real: `Overlay.cpp:459` (`VrImageSettle`), `VrPublisher.cpp:179,186`, `main.cpp:1046-1048` (page state each 250 ms), `ControlPanel.cpp`, `xr_layer/`, `irsdk/`.
- `main.cpp:732-733`: open the clock beside `SLIDE_GUIDE_TEST_VR_LAYER`. `updates.version` can be changed by a test variable, so pass `appVersion()`.
- `main.cpp:748-749`: `clock_latch()` between `ir_tick()` and `team_tick()`.
- `main.cpp:1130`: `frameCnt++` is the last statement of the loop. The loop has no `continue` or `return` of its own (the `break`s are in inner loops and switches), so one `clock_done()` there covers every path.
- `iron.vcxproj`: `ClCompile` near `:165-184`, `ClInclude` near `:186-223`. `iron.vcxproj.filters`: near `:18` and `:81`. The file starts with a BOM; keep it.
- `tests/telemetry-tests.vcxproj:78-126`: needs `..\Clock.cpp` as soon as `TeamTelemetry.cpp` uses it, or the tests don't link. `Version.cpp` isn't in that project; `testClockName()` takes the version as a parameter, so it needn't be.

### `tests/telemetry_tests.cpp`

- Suite pattern: `const int beforeX = g_failures; test_x(); if( g_failures == beforeX ) printf( "suite x: ok\n" );` (`:6679-6685`, end of `main` near `:6857-6869`).
- The names `test_clock` and `test-clock` are free. Tests at `:1130-1152` have local variables called `clock`; that is no conflict.

### `tests/smoke.ps1`

- `:564-566` `Lap.Clock`: add `Lap.Now` beside it.
- C# readers of `Lap.Clock.Elapsed.TotalSeconds`: `:845`, `:848`, `:851`, `:877` (`FakeSim`), `:962`, `:964`, `:966`, `:1089` (`FakeRelay`).
- **PowerShell readers that a search for `Lap.Clock` misses**: `:3671` and `:3687` in `Test-Drivers`, as `[Lap]::Clock.Elapsed.TotalSeconds`. They are passed to `CheckDrivers()` as `when` and compared with the plan's start, so they must become `[Lap]::Now` too.
- `:791-798` `Publish()`; `:870-901` `FakeSim.OnTick`, timer of 16 ms at `:788`; `:1076-1110` `FakeRelay.OnTick`, timer of 50 ms at `:949`.
- `:1317-1328` `Start-App`: pass `SLIDE_GUIDE_TEST_CLOCK` next to the VR layer variable, before the loop over `$vars`.
- `:31-42` `Wait-Until`: the model for `Wait-Skipping`.
- `:2952-3026` `Test-LineUp`:

| Step | Now | Phase 3 |
| --- | --- | --- |
| `Reference lap: My best lap 8.0` | `Wait-Text`, 25 s | `Wait-Skipping`, by 1 s; it is the first Assert after `$script:flip` is set |
| three sleeps of 6, 4 and 4 s | `Start-Sleep` | `Skip-Time` |
| `Wait-Centers` | `Wait-Until`, 20 s | `Wait-Skipping` |
| `the stretch has just passed` | `Wait-Until`, 15 s | `Wait-Skipping` |
| `Wait-Moving`, the 300 ms sleep, the 3 s waits for labels and layouts | real | stay real |

## Key Patterns

- `VrLayerSetup.h:23-25`, `VrLayerSetup.cpp:27-32` — a test variable that counts only for `"dev"`: a pure function of version and value, and `getenv` only in `main.cpp`. The header's comment names the variable and says that only a dev build takes it.
- `tests/telemetry_tests.cpp:4253-4258` — loops over versions and values, with a comment that a release never takes it.
- `VrPublisher.cpp:17`, `:119`, `:147` — a named mapping, with a barrier between data and the number that announces it.
- `tests/smoke.ps1:791-798` (`Publish`) — the same in C#: write, `Thread.MemoryBarrier()`, then the tick.
- `irsdk/irsdk_utils.cpp:191-218` — `irsdk_waitForDataReady()` first checks for a new row, then waits for the event for at most 16 ms (`iracing.cpp:388`), then checks again. So the row must be there before the event, and a row that is already there is taken without waiting.

## Dependencies

Phase 3
- `nowSec()` — consumed by → `team_tick` (`:951`: receiving, sending, sharing, relay lookup, statistics), `team_row` (`:992`), `team_cantShare` (`:1039`), `team_share` (`:1053`), `team_shareLine` (`:1060`), `team_teammateName` (`:1079`)
- `nowUs()` — consumed by → round trips (`:810`) and `p.ts` (`:863`)
- `peerAccept()` uses the sender's clock (`p.ts`) for a teammate's laps and `now` only for `lastSeen`, so `FakeRelay` must take `ts` and position from the same `Lap.Now` reading, as it does today
- `SampleClock` (`Rows.h:169`) and `FramePace` (`StackLayout.h:28`) — pure, used by the overlay and unit tests; neither changes
- `Overlay::update()` — consumed by → `main.cpp:804,816`; overlays are `OverlaySlipAngleFrontRear` and, in Debug builds, `OverlayDebug`
- `laps_tick()` (`ReferenceLap.cpp:765-810`) — uses `SessionTime` from `FakeSim`, which becomes `Lap.Now`. No change there
- `FakeSim` — used by → status, toggles, stacks, graphs, gear, metrics, lineup, menu, reference (two in a row), drivers, import, layouts, share, updateinstall
- `FakeRelay` — used by → status, stacks, graphs, gear, metrics, lineup, menu, choices, reference, drivers, share
- `Start-App` — used by → all cases, so every case runs with the clock open and an offset of 0 unless it skips
- Phase 4 builds on `Skip-Time` and `Wait-Skipping`

Phase 1 (line numbers from b7af2a6, no longer exact)
- `tests/sim-pc.ps1` — consumed by → `tests/sim-pc.sh:54,59` (output goes through `tee`, with CRLF)
- `tests/sim-pc.sh` output and exit code — consumed by → `tests/check.sh:102-106`, the contract's checks, `installer/release.sh` (only `package`)
- `tests/smoke.ps1` — consumed by → `tests/sim-pc.ps1` only
- `Invoke-Page` — consumed by → nearly every helper and all cases
- `Start-App` — also starts second copies that exit at once (`Test-Window`)
- `[Win]::Mouse` — consumed by → `Move-To`, `DragIn`; `[Win]::DragIn` → `window`, `menu`, `zoom`; `Win.Click` → `ClickIn`, `ClickMenuItem`; `Win.Pixels` → every pixel check
- Reads of `config.json` go through `Read-Config` and `Get-ConfigJson`

## Conventions

- **C++**: `#pragma once`; a comment at the top of a header says what it is for; spaces inside parentheses in most files, but not in `OverlaySlipAngleFrontRear.h`; `static` for file-local functions. Default language level, so no inline variables. Logging with `printf`, one line, like `test clock: on`.
- **Includes**: `TeamTelemetry.cpp` includes `winsock2.h` before `windows.h`. Keep `windows.h` out of `Clock.h`.
- **Naming**: module functions as `clock_latch()`, like `team_tick()` and `laps_tick()`; pure helpers in camelCase. PowerShell `Verb-Noun`, cases `Test-<Case>`, helpers of one case nested in it, `$script:` for shared state.
- **C# in smoke.ps1**: compiled by Windows PowerShell 5.1's C# 5 compiler: no `out int x`, `$""`, `?.` or expression bodies. The source is in a single-quoted here-string and compiled once to `x64\smoke-<hash>.dll`; any edit gives a new hash.
- **Error handling**: `throw` with a plain sentence. Assertion texts are lower-case sentences that log as `ok: ...`.
- **Types**: page replies are JSON via `returnByValue`; comparisons use `-ceq`.
- **Testing**: failing unit tests first. `CHECK()` in `tests/telemetry_tests.cpp`. Cases run one after the other, each in its own process, in the real desktop session.
- **Repo rules**: work only in this worktree. `sim-pc.sh` syncs the working tree, not HEAD. Never stop another run or an app the run didn't start.

## Risks

Phase 3: gaps in the spec
- **No way to close the clock.** The tests must leave it closed, but the header has no function for that. Suggestion: `clock_open( "" )` closes it, goes back to real time and returns true; a name without memory does the same and returns false.
- `clock_done()` has no parameter, so "if the loop drew" can only mean "wasn't skipping". A loop whose panels are all hidden then counts too, which is fine.
- `skipping` must also be latched when `step` hasn't changed, or drawing never starts again at the end of a skip.
- `[Lap]::Clock` in `drivers`: see Places to change.

Phase 3: the handshake
- **Order**: offset, then `step`, then the row and its tick, then the event. In the app: `ir_tick()`, then `step`, then the offset. Use interlocked functions in C++, and `Thread.MemoryBarrier()` between the writes in C# (a view accessor's `Write` isn't ordered).
- **Event left over**: if the app takes the row before it waits, the auto-reset event stays set and the next loop runs at once without a new row. That is harmless: `LapRecorder::add()` ignores an unchanged `SessionTime` (`ReferenceLap.cpp:40`). It makes it likelier that a step is confirmed with the row before it, which the spec allows.
- **Callbacks past the pause check**: one that is already waiting for the lock when `Paused` is set still writes a row during the skip. It takes its time from `Lap.Now` inside the lock, so time still only goes forward. Keep reading the clock inside the lock.
- **Waiting for `seen`**: don't use `SpinWait.SpinOnce()`; on .NET Framework it soon sleeps for 1 ms. Use `Thread.Yield()` or `Thread.Sleep(0)`.
- **The first step** can take longer: the app may be in `Present`, once for each stack. The 2 s limit covers that. A drag blocks the main loop, so never skip during one.
- **Real time counts as well**: each step adds its own 1 to 3 ms. A single step over about 0.23 s breaks the 0.25 s rule and drops a lap, for example while a lap file is saved. Check the log for `laps: a lap doesn't count:`; the spec counts one as a failure of the clock.
- **Restart**: a new app reads the current `step` and sets `seen` at its first loop. Raise `step` for each step and never reset it, so an old `seen` can't confirm a new one.
- **The app has ended**: check for the 2 s in `Skip` itself and set `Paused` and `skipping` back in `finally`, or later steps and the cleanup find frozen simulators.
- **After the skip**: set `Paused` back before waiting for the two frames, as in the spec. That wait needs a time limit too.

Phase 3: the test script
- `Wait-Skipping` must end in exactly one `Assert`, and `Skip-Time` must have none, or `SMOKE_FORCE_FAIL=1` flips something else.
- `Log` is a PowerShell function: let `Skip` return its steps and real time, and log them in `Skip-Time`.
- `Skip-Time` finds the case's `$sim` and `$relay` through PowerShell's dynamic scope. A nested function that assigns its own `$sim` would hide them.
- Each case has a limit of 120 s (`tests/sim-pc.ps1`, `Invoke-Smoke`).
- `the stretch has just passed`: a panel shows 6.65 s in 400 pixels, about 60 pixels a second. With steps of 0.5 s the window of 200 to 400 pixels can't be missed.
- The page's text lags by up to 250 ms of real time, so `reference` may skip a few seconds more than needed. Laps go on, and the text stays.
- `updateinstall`: the updater starts the app again and hands on its environment. The memory is still there while the test runs; if not, the app logs one line and uses real time.

Phase 3: general
- If `lineup` can't be made reliable, stop and report it. The tolerances of 8 and 40 columns stay.
- `ShowWindow()` is called twice in some cases (#55). Leave that.
- Don't change `CLAUDE.md` yet: the clock is described there in phase 4.
- There are 24 cases now, while the contract's checks name 23.
- `drivers` and `reference` were the longest cases after the merge of main (49 and 96 s, from the notes of phase 1); this phase only runs them unchanged.
- No contradictions between the decision log and the code. Its reasons hold: `SampleClock` doesn't catch up after 1 s (`Rows.h:177`), a lap needs `dt <= 0.25` (`LapTrace.h`), and a teammate expires after 1 s (`TeamTelemetry.cpp:460`).

## Phase 1 findings (kept, line numbers from b7af2a6)

Phase 1 is merged as 53df05f (#54). Its results are in `docs/ideation/faster-smoke-tests/implementation-notes-phase-1.html`: `smoke all` passed 24 of 24 in 477 s, against roughly 534 s before.

### Gates of phase 1

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Only `tests/sim-pc.ps1` and `tests/smoke.ps1` change; every helper the spec names was found and read. |
| Pattern familiarity | ready | No "Pattern to follow" paths. The helpers to change and an in-file precedent for `Add-Type -OutputAssembly` were read. |
| Dependency awareness | ready | `sim-pc.sh` runs `sim-pc.ps1`, which runs `smoke.ps1` for each case; `check.sh` calls `sim-pc.sh`. |
| Edge case coverage | ready | Stale sockets, page exceptions, half-written config, resize drags, edge scrolling, note timing, DLL hash and loading. |
| Test strategy | ready | The smoke cases are the tests, then `smoke all`, the forced failure of `lineup`, and `bash tests/check-test.sh`. |

### Key patterns of phase 1

- `tests/sim-pc.ps1`, `Invoke-Smoke`: scheduled task, result poll, 120 s deadline for each case. The `'smoke'` branch prints `== PASS|FAIL <case> (N s)` and `== TOTAL N s`. Phase 4 appends `, limit 300 s` to TOTAL, so the number stays the third field.
- `Assert` consumes `$script:flip` on the first Assert after it is set. `Wait-Until` ends in one Assert.
- `Drag-Metric` is nested in `Test-Palette`. `Wait-Restarted` calls `Wait-Page` itself. The run block at the end does the cleanup.

### Risks of phase 1

Page connection
- A JavaScript exception in the page is a valid reply, not a connection failure. Never resend after it.
- Resend only if the target differs from the one the socket was for.
- `Test-Window` covers closed and reopened windows, a close during loading and a killed browser, and asserts that no `msedgewebview2` process remains within 5 s.
- DevTools can send messages without an `id`; skip them. A message can span several frames.
- The 5 s limit is for a whole call, longer than many `Wait-Text` limits.
- `Exit-App` drops the connection. In `updateinstall` the app also exits by itself; `Wait-Restarted` must drop the socket.

Config reads
- The app writes in place with `fopen("wb")` (`util.h:94-104`): a reader can see an empty or partial file, and one that denies writing would make the save fail. Open with `FileShare` ReadWrite and Delete.
- `Get-ConfigJson` throws after its 10 tries; `Get-Enabled`, `Get-Setting` and `Get-Layout` still give `$null` then.
- `toggles` writes `{ broken` on purpose.
- Raw comparisons with `$saved` need the unparsed text (`Read-Config`).

Shorter waits
- The page scrolls 6 px per animation frame while the mouse is near the edge.
- `DragIn` compares all four values of `Rect`. In `menu` nothing moves, so its full 100 ms is expected.
- If a read of the page right after a move in `palette` becomes unreliable, raise that wait only.
- `Wait-Text 'note' $hint 1` can pass on the text from before the drag; the checks after it catch a wrong result. Don't shorten the 400 ms sleep.
- Leave sleeps that prove that nothing happens (500 ms in `menu`, 400 ms in `palette`).

Compiled C#
- The DLL is in `x64\`, which `Sync-Tree` skips. `Add-Type -Path` locks it while the process lives.
- With `-OutputAssembly` the types aren't loaded, so `Add-Type -Path` follows also after a fresh compile.
- Hash the exact string that is compiled.
- A new unsigned DLL could draw Defender's attention. If it does, report it and don't add an exclusion.

Pixels
- `LockBits` rows are copied by `Stride`; `UnlockBits` belongs in `finally`.

General
- `sim-pc.sh` waits for other sessions' runs, so use the times it prints for cases and TOTAL, not the wall time.
- Run `smoke all` in the background: a foreground command is limited to 600 s.
