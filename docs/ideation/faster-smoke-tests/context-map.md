# Context Map: faster-smoke-tests

**Phase**: 4
**Gates**: 5/5 ready
**Verdict**: GO

Phase 4 was scouted read-only on the Mac at 86d9d51 (branch `ideation/faster-smoke-tests-phase-4`). Only `tests/check-test.sh` was run (it passes). Nothing was built or run on the Sim PC, so its reachability is unverified and every expected saving below is an estimate. Phase 4 line numbers are from before any phase 4 edit. All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/`.

**State of the other phases**: 1 (#54) and 3 (#57) are in main and in this branch. Phase 2 is not: 54f5e7b, PR #56, on `ideation/faster-smoke-tests-phase-2`. `git merge-tree` with it conflicts only in `context-map.md`; `tests/smoke.ps1` still merges by itself, but phase 2 also edits `Test-Stacks` and `Test-Metrics`, so phase 4's edits there can add conflicts.

**The spec's section "Main changed after this plan was approved" wins** over the rest: all listed cases are converted, also `stacks`, `graphs` and `drivers`; no more cuts; one full run by the builder; missing 180 s is a result to report. "Only if the total isn't under 170 s" and "If they aren't under 180 s" don't apply.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Four files: `tests/smoke.ps1`, `tests/sim-pc.ps1`, `tests/sim-pc.sh`, `CLAUDE.md`. Every wait in the seven cases was read and is sorted below into skip or real. |
| Pattern familiarity | ready | `Test-LineUp` (`tests/smoke.ps1:3055-3129`) already uses `Skip-Time`, `Wait-Skipping` and `Wait-TextSkipping`; the helpers and both simulators were read. |
| Dependency awareness | ready | `smoke.ps1` is run only by `sim-pc.ps1`, that only by `sim-pc.sh`, that by `check.sh` and `installer/release.sh` (only `package`). Output is read by the contract's checks. |
| Edge case coverage | ready | Page lag near the line, variable names inside `Wait-Skipping`, histories, order of change, skip and check, forced failure, all names in another order, bad `SMOKE_LIMIT`. See Risks. |
| Test strategy | ready | Each case three times and once with `SMOKE_FORCE_FAIL=1`; the four tries of the limit; `tests/sim-pc.sh unit`; `bash tests/check-test.sh`; one `smoke all` in the background. |

Phases 1, 2 (in its own branch) and 3 were each 5/5 ready, GO.

## Places to change (phase 4)

### Helpers that exist (`tests/smoke.ps1`)

- `:1394` `Skip-Time $seconds`: uses the case's `$sim` and `$relay`, logs a line, throws if the app logged `laps: a lap doesn't count`. Contains no `Assert`.
- `:1404` `Wait-Skipping $test $seconds $what [$by = 0.5]`: tests first, then skips; ends in exactly one `Assert`. `$seconds` is skipped time.
- `:1512` `Wait-TextSkipping $id $text $seconds [$by]`.
- `:565-629` `TestClock.Skip`: steps of 1/60 s, then waits for two drawn frames and 50 ms more. So each call costs roughly 0.1 s of real time however little it skips: a few long skips are much cheaper than many short ones.

### `reference` (`:3536-3709`)

| Line | Wait | Do |
| --- | --- | --- |
| 3552 `Wait-Row` | until the car is in a corner, 9 s | `Wait-Skipping` |
| 3558 `Wait-Reference` | label, then `Wait-Row` | label stays real by default (the app's answer to a click). `:3687` passes 16 s for a driven lap: skip there |
| 3563 `Wait-NextLap` | next lap, 13 to 15 s; asserts 2.4 to 4.5 s after the line | skip, with short steps near the line (Risks) |
| 3595 | 1.5 s of sample data | `Skip-Time 1.5` |
| 3598 | 300 ms after Move & resize | real |
| 3606 | files, 2 s | real, passes at once |
| 3631 | `Finished -ge 4 -and SinceLine -gt 3`, 9 s | `Wait-Skipping` |
| 3666 `Wait-Presets ... 15` | the team's laps | skip; the other uses of `Wait-Presets` (3 s) stay real |
| 3571 `Wait-Title`, 3576, 3590, 3600, 3609, 3612, 3683, 3697 | app, page | real |

The spec's names (`my first complete lap is kept as the best`, `Wait-Stretch`) are from before the rewrite of this case and no longer exist.

### `drivers` (`:3712-3818`)

| Line | Wait | Do |
| --- | --- | --- |
| 3740 | 6.5 s until curves are flat | `Skip-Time 6.5` |
| 3748 | first team lap brings the box, 12 s | `Wait-Skipping` |
| 3757 | 2 s after `SetPlan` | `Skip-Time 2` |
| 3768 | label of the 8.3 optimum, 28 s | `Wait-TextSkipping` |
| 3769 | `1000 * $seconds + 500` ms | `Skip-Time ($seconds + 0.5)` |
| 3771-3784 | capture loop with a stopwatch, 3 to 12 s | count skipped time as in `gear`, same limits |
| 3738, 3749, 3802-3813, menu | app, page, window | real |

B's first lap counts 0.4 + 9.9 + 2.5 = 12.8 s after `DrivePlan` (`:3734`). The checks at `:3738-3744` must be done before that; a skip of 6.5 s leaves room, more does not. The spec says that `drivers` also has a check for 2.4 to 4.5 s after the line: it has none, only `Wait-NextLap` in `reference` does (`:3563-3566`).

### `gear` (`:2666-2839`)

- `:2699` 1.5 s, `:2710` 1.2 s, `:2758` 9 s: `Skip-Time`.
- `:2765-2796`: replace the stopwatch by a sum of `Skip-Time 0.3`; keep 16 s, 3 s, four gears and three colors.
- `:2821` `the marked stretch is in both panels`, 10 s: `Wait-Skipping`.
- Real: `Wait-Title`, the tint slider (`:2814-2818`), everything with the mouse, a window or VR.

### `share` (`:4617-4750`)

- After `:4659`: `Skip-Time 10`, then the `Not received` text (`:4660`), whose 10 s limit can be shorter.
- `:4677` 1.5 s: `Skip-Time`.
- Real: `:4673`, `:4698`, `:4710`, `:4725` (nothing is offered or changed).
- Arithmetic: `ShareSender::due()` (`LayoutShare.cpp:186`) sends at 0, about 1.02, ... 9.2 s, so 10 attempts, one lost, 9 arrive. Telemetry follows a schedule of 0.05 s (`TeamTelemetry.cpp:970-975`), so about 200 packets in 10 s.

### `metrics` (`:2842-3048`)

- `:2880` after each `Swing`: `Skip-Time 1.2`, before `Wait-Until` at `:2882`.
- `:2902` 1.5 s: `Skip-Time`.
- `:2974-2975` a teammate leaves: expiry (1 s) and scrolling out (1 s) are driving time. Skip about 2.2 s, then the check. The spec's list doesn't name it, its general rule covers it.
- `:2949-2956` `Wait-Color` among five metrics: real, or a short skip first.
- Real: `Get-MovingGraphs`, `Get-MovingRows`, the 200 ms at `:2910` and `:2920`. Don't skip in the part with `duration_s` 60 (`:2985-2997`): nothing may scroll out there.

### `stacks` (`:2340-2491`)

- `Skip-Time` for `:2393`, `:2402`, `:2406`, `:2428` (1.5 s each), `:2441` (1 s), `:2444` (2.2 s, expiry, off track), `:2465` (1 s).
- Real: `Get-Rate` (`:2344-2349`), the 500 ms at `:2375`, `:2419` (window) and `:2448` (moving samples), `Get-MovingRows`.

### `graphs` (`:2531-2663`)

- `Skip-Time` for `:2560`, `:2596`, `:2616`, `:2652` (1.5 s each), and 1.2 s after `:2581` before `Wait-Until` at `:2584`.
- Real: `:2515` (100 ms in `Get-MovingGraphs`), `:2600`, `:2638`, `:2647`.

### The limit

- `tests/sim-pc.sh:27-36` (`smoke` branch): `all` is already expanded to `cases` there. A run is full if every name of `smoke_cases` is in `cases`, in any order. Add `-LimitSeconds N` to `args` (they are joined with spaces at the `ssh` line). Check `SMOKE_LIMIT` here, before the lock, so that a wrong value ends with `usage` (exit 2) without waiting or connecting. Leading zeros and more digits than a PowerShell `[int]` holds count as wrong too. Mention the variable in the header comment. Written for bash 3.2 with `set -u`.
- `tests/sim-pc.ps1:3-8`: `[int]$LimitSeconds = 0`. `:245-256`: `== TOTAL N s, limit L s`, then `== OVER LIMIT` with both numbers. Compare the rounded-up number that is printed. The stopwatch starts after sync and build already. `throw` at `:255` must name the cases, the limit or both; `trap` at `:12` turns it into `FAIL: ...` and exit 1.
- `tests/check.sh:104` passes all ticked names together, so it needs no change.

### `CLAUDE.md`

- `:36-44` (commands): the limit of 300 s and `SMOKE_LIMIT`, `== TOTAL`.
- `:45` (one long paragraph on the cases): `Clock.h/.cpp`, `SLIDE_GUIDE_TEST_CLOCK` (dev builds only), what stays real, `Skip-Time`, `Wait-Skipping`, and that new cases skip time instead of sleeping. The file doesn't mention the clock yet.

## Key Patterns

Phase 4
- `tests/smoke.ps1:3055-3129` (`Test-LineUp`) — change something, `Skip-Time`, then check; `Wait-Skipping` for what a lap brings; `Wait-Until` and `Wait-Text` for the app's answer to a click.
- `tests/sim-pc.sh:16-37` — arguments are checked in the `case` before the lock; `usage` exits 2.
- `tests/sim-pc.ps1:245-256` — all cases run, failures are collected, one `throw` at the end.

Phase 3
- `VrLayerSetup.h:23-25`, `VrLayerSetup.cpp:27-32` — a test variable that counts only for `"dev"`: a pure function of version and value, and `getenv` only in `main.cpp`.
- `VrPublisher.cpp:17`, `:119`, `:147` — a named mapping, with a barrier between data and the number that announces it.
- `FakeSim.Publish` — the same in C#: write, `Thread.MemoryBarrier()`, then the tick.
- `irsdk/irsdk_utils.cpp:191-218` — `irsdk_waitForDataReady()` first checks for a new row, then waits for the event for at most 16 ms, then checks again.

Phase 1
- `tests/sim-pc.ps1`, `Invoke-Smoke`: scheduled task, result poll, 120 s deadline for each case. The `'smoke'` branch prints `== PASS|FAIL <case> (N s)` and `== TOTAL N s`; the number must stay the third field.
- `Assert` consumes `$script:flip` on the first Assert after it is set. `Wait-Until` ends in one Assert.
- `Wait-Restarted` calls `Wait-Page` itself. The run block at the end of `smoke.ps1` does the cleanup.

## Dependencies

Phase 4
- `tests/smoke.ps1` — consumed by → `tests/sim-pc.ps1` only
- `tests/sim-pc.ps1` — consumed by → `tests/sim-pc.sh` (copied and run over SSH; output through `tee`, with CRLF)
- `tests/sim-pc.sh` output and exit code — consumed by → `tests/check.sh`, `installer/release.sh` (only `package`), the contract's checks
- `== TOTAL` line — the contract's check wants exactly `== TOTAL N s, limit 300 s`, counts `PASS: smoke ` lines and fails on any line that starts with `FAIL` or `== FAIL`
- `Wait-NextLap`, `Wait-Row`, `Wait-Reference`, `Wait-Presets`, `Get-Laps` — nested in `Test-Reference`, used only there
- `Wait-Color` — nested in `Test-Metrics`. `Get-MovingGraphs` → `Test-Graphs`, `Test-Metrics`. `Get-MovingRows` → `stacks`, `graphs`, `metrics`, `lineup`
- No app code changes

Phase 3 (built as planned)
- `clock_sec()` — consumed by → `nowSec()` and `nowUs()` in `TeamTelemetry.cpp:607-614` (sending, receiving, expiry, sharing, statistics), `Overlay.cpp:354` (`FramePace`), `OverlaySlipAngleFrontRear.h:583` (`SampleClock`) and `:803` (sample data)
- `clock_latch()` `main.cpp:754`, `clock_done()` `main.cpp:1137`, `clock_skipping()` `Overlay.cpp:358` (samples, but no drawing)
- Stay real: the page state each 250 ms (`main.cpp:1052`), `Overlay.cpp:456` (VR image size), `VrPublisher.cpp:179,186`, `ControlPanel.cpp`, `xr_layer/`, `irsdk/`, `g_seq` (`TeamTelemetry.cpp:668`)
- `laps_tick()` (`ReferenceLap.cpp:765`) uses `SessionTime` from `FakeSim`, which is `Lap.Now`
- `FakeSim` — used by → status, toggles, stacks, graphs, gear, metrics, lineup, menu, reference (two in a row), drivers, import, layouts, share, updateinstall
- `FakeRelay` — used by → status, stacks, graphs, gear, metrics, lineup, menu, choices, reference, drivers, share
- `Start-App` — used by → all cases, so every case runs with the clock open and an offset of 0 unless it skips

Phase 1
- `Invoke-Page` — consumed by → nearly every helper and all cases
- `Start-App` — also starts second copies that exit at once (`Test-Window`)
- `[Win]::Mouse` → `Move-To`, `DragIn`; `[Win]::DragIn` → `window`, `menu`, `zoom`; `Win.Click` → `ClickIn`, `ClickMenuItem`; `Win.Pixels` → every pixel check
- Reads of `config.json` go through `Read-Config` and `Get-ConfigJson`

## Conventions

- **C++**: `#pragma once`; a comment at the top of a header says what it is for; spaces inside parentheses in most files, but not in `OverlaySlipAngleFrontRear.h`; `static` for file-local functions. Logging with `printf`, one line.
- **Includes**: `TeamTelemetry.cpp` includes `winsock2.h` before `windows.h`; `windows.h` stays out of `Clock.h`.
- **Naming**: PowerShell `Verb-Noun`, cases `Test-<Case>`, helpers of one case nested in it, `$script:` for shared state. C++ module functions like `clock_latch()`, pure helpers in camelCase.
- **C# in smoke.ps1**: compiled by Windows PowerShell 5.1's C# 5 compiler: no `out int x`, `$""`, `?.` or expression bodies. The source is in a single-quoted here-string and compiled once to `x64\smoke-<hash>.dll`; any edit gives a new hash.
- **Error handling**: `throw` with a plain sentence. Assertion texts are lower-case sentences that log as `ok: ...`.
- **Types**: page replies are JSON via `returnByValue`; comparisons use `-ceq`.
- **Comments and docs**: short, plain English, and they say why. `CLAUDE.md` has long bullet points without headings of their own.
- **Testing**: `CHECK()` in `tests/telemetry_tests.cpp`. Cases run one after the other, each in its own process, in the real desktop session.
- **Repo rules**: work only in this worktree. `sim-pc.sh` syncs the working tree, not HEAD. Never stop another run or an app the run didn't start.

## Risks

Phase 4: skipping
- **Page lag near the line** (`Wait-NextLap`): the page gets its state each 250 ms of real time, and one try of `Wait-Skipping` takes roughly 0.1 s. So about three tries can pass after the lap counted. With 0.25 s each that ends near 3.8 s after the line, below 4.5; with 0.5 s it can fail. Steps of 0.25 s for a whole lap would save little, so first skip coarsely: `$sim.Plan()` gives `Finished` and `SinceLine`. Skip until `Finished` has gone up, then to about 2.3 s after the line, then try in steps of 0.1 to 0.25 s. Don't widen the limits.
- **Laps with an incident don't trip `Skip-Time`**: `laps: a lap doesn't count` is logged only for gaps, missing positions or a wrong lap time (`LapRecorder::add()`, `ReferenceLap.cpp:25`, printed at `:809`). An incident only marks the lap. So no exception should be needed in `reference`; if a message does appear, it is a lost lap.
- **Variable names**: a test block runs inside `Wait-Skipping`, where `$seconds`, `$what`, `$by`, `$skipped`, `$ok` and `$test` are its own. PowerShell ignores case and looks names up through the callers. `Test-Drivers` has its own `$seconds = 6`, and `graphs` and `metrics` have a loop variable `$by`: don't use those inside a test block.
- **Order**: change, skip, check. `Wait-Skipping` tests before it skips, so a state from before passes at once.
- **`SMOKE_FORCE_FAIL=1`** flips the first `Assert` after `$script:flip` is set. `Skip-Time` has none, so that stays right.
- **Capture loops** in `gear` and `drivers`: capture, check, then `Skip-Time 0.3`. Real time runs on too and isn't counted, which is harmless. In `drivers` read `[Lap]::Now` after the window is found and right before the capture, as now.
- **Real time still counts**: laps, B's plan and expiry go on during page calls and menus. After the restart in `reference` (`:3682-3685`) B's old plan goes on, so don't skip a whole lap of B's (9.9 s and more) before `Wait-Row '123'`.
- **Never skip** while a menu is open or during a drag, nor before `$sim` exists, nor with a disposed one. Never in `menu`.
- **During a skip** the main loop still handles configuration: the box in `drivers` appears within one. If a step takes over about 0.23 s, a lap is lost and `Skip-Time` says so.
- `Skip-Time` off track (`stacks`) is new: the app is then CONNECTED, still waits for rows and confirms steps. `lineup` never skips there, so try that first.

Phase 4: the numbers
- **180 s is unlikely.** A full run was 477 s after phase 1 and about 444 s with the faster `lineup`. A rough estimate for all conversions is 290 to 320 s (not measured). Then the run is over the 270 s at which the limit of 300 s becomes John's decision: build the limit anyway, report the time of each case.
- If the full run is over 300 s, it fails by the limit although every case passes. That is right and must be reported as such.
- **The contract's checks don't fit any more**: they want three totals under 180 s and name 23 cases (without `drivers`). Not to be changed in this phase; report it.

Phase 4: the limit
- `SMOKE_LIMIT=1` relies on `vrlayer` taking over 1 s, which it does because it starts the app.
- `== OVER LIMIT` must not start with `FAIL`, and `== PASS vrlayer` must still be printed.
- `tests/check-test.sh` uses a stand-in for `sim-pc.sh`, so it doesn't cover the limit. Only the four tries do. Also check once that all names in another order get the limit.

Phase 4: general
- Decision log against the code: "Convert `stacks` and `graphs` last" and "the held-back cuts are the fallback" are replaced by the spec's own update. No other contradiction found.
- Run `smoke all` in the background: a foreground command is limited to 600 s, and it may wait for another run first.
- The hash in "Three full runs" leaves out `docs` and `*.md`, so notes and `CLAUDE.md` can change after those runs, code can't.

Phase 3 (kept)
- Order in a skip: offset, `step`, row and tick, event. The app reads `step`, then the offset. A new app reads the current `step`; it is never reset.
- An event that is left over makes one loop run without a new row, which is harmless: `LapRecorder::add()` ignores an unchanged `SessionTime`.
- The first step can take longer, because the app may be in `Present`. The limit is 2 s.
- Each case has a limit of 120 s (`Invoke-Smoke`).
- `updateinstall`: the updater hands its environment on to the app it starts. Without the memory the app logs one line and uses real time.
- The thresholds stay: a lap needs `dt <= 0.25` (`LapTrace.h`), a teammate expires after 1 s (`TeamTelemetry.cpp:461`), `SHARE_SECONDS` is 10, `SampleClock` doesn't catch up after 1 s (`Rows.h`), `INCIDENT_DELAY` is 2.5 (`ReferenceLap.h:45`).
- Results: a step takes about 0.03 ms, the slowest took 15 ms in five runs of `lineup`. Notes: `docs/ideation/faster-smoke-tests/implementation-notes-phase-3.html`.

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
