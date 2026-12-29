# Implementation Spec: Faster Smoke Tests - Phase 3: Virtual clock

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

The app gets one clock for everything that depends on driving time: real time plus an offset. Only a `dev` build started with `SLIDE_GUIDE_TEST_CLOCK` can have an offset. A test skips time by raising it in steps of 1/60 s. In each step the simulated iRacing writes its row, the simulated relay sends what is due, and the app processes all of it, adds its samples and confirms the step, without drawing. So every rule about gaps, speed and expiry sees normal driving, and none of them changes.

Build the handshake first and prove it on `lineup`, which has the longest waits and the strictest columns. The other cases follow in phase 4. If `lineup` can't be made reliable, stop and report that instead of loosening its checks.

**Main changed after this plan was approved.** What that means here:

- `FakeSim` writes each row to the next of three buffers with `Publish()` (#53), or the app can read a half-written row and drop a lap. Each step of `Skip` must go through `Publish()` too.
- `LapPlan` (`SetPlan`, `Plan`, `CheckDrivers`, `DrivePlan`) uses `Lap.Clock` as well, so it moves to `Lap.Now` with the rest. After this phase `Lap.Clock` is read only by `Lap.Now`.
- A new case, `drivers`, has a simulator too. The cases themselves use the clock only from phase 4 on, apart from `lineup`.
- The log line `laps: a lap doesn't count: <why>` says why a lap was lost. A run with one of these during a skip is a failure of the clock, also if the case passes.
- `ShowWindow()` is called a second time in some cases (#55). Don't change that.

## Decisions Considered and Rejected

- **A clock that tests advance in steps of 1/60 s** — rejected: run everything 10 times faster. The gaps between samples would break the lap rules, a short stall would drop a lap, and gear changes would get too few samples.
- **Build the clock for sure** — rejected: only if cuts and a faster script aren't enough. The user's choice.
- **Never one jump** — `SampleClock` doesn't catch up after a pause of over 1 s, a gap of over 0.25 s ends a lap, and teammates expire after 1 s.
- **New clock tests print their own suite line** — rejected: only check that the unit tests pass. That would pass without them.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit` for the app's part, `tests/sim-pc.sh smoke lineup` for the handshake

**Playground**: unit tests that create the shared memory themselves, then `lineup` on the Sim PC.

**Why this approach**: the clock's own rules are pure enough for unit tests; the handshake can only be proven between the two processes.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Clock.h` | The clock's functions and the shared memory's layout |
| `Clock.cpp` | Their code. Not header-only: apart from one file the app isn't built as C++17, so there are no inline variables |

### Modified Files

| File Path | Changes |
| --- | --- |
| `TeamTelemetry.cpp` | `nowSec()` and `nowUs()` use the clock |
| `OverlaySlipAngleFrontRear.h` | `SampleClock` and the sample data in Move & resize use the clock |
| `Overlay.cpp` | `FramePace` uses the clock; no drawing while time is skipped |
| `main.cpp` | Opens the clock, reads it after `ir_tick()`, confirms at the end of the loop |
| `iron.vcxproj` | The new files |
| `iron.vcxproj.filters` | The new files |
| `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Tests of the clock, with `suite test-clock: ok` |
| `tests/smoke.ps1` | The simulators on the same clock, `Skip-Time`, `Wait-Skipping`, `lineup` |

## Implementation Details

### Clock.h / Clock.cpp

**Pattern to follow**: `vrLayerReader()` in `VrLayerSetup.h/.cpp` for a test variable that only counts in a `dev` build

```cpp
// Shared with tests/smoke.ps1 (TestClock), which creates it. 24 bytes, all zero at first.
struct TestClockShared
{
    volatile long long offsetUs;
    volatile long      step;        // raised by the test after the data of that step is there
    volatile long      seen;        // the last step the app has finished
    volatile long      skipping;    // 1: only samples, no drawing
    volatile long      frames;      // finished loops with drawing
};

std::string testClockName( const std::string& version, const std::string& env );  // env for "dev", otherwise empty
bool   clock_open( const std::string& name );   // false if there is a name but no such memory
void   clock_latch();                           // once per loop, right after ir_tick()
void   clock_done();                            // once per loop, at its end
bool   clock_skipping();                        // as of the last clock_latch()
double clock_sec();                             // steady_clock plus the latched offset
```

**Key decisions**:

- Without a name, `clock_sec()` is `steady_clock` and the other functions do nothing.
- The offset, step and `skipping` are latched together, so they don't change within a loop. The test writes the offset, then `step`; the app reads `step` first, then the offset (interlocked functions, for the order).
- Latch *after* `ir_tick()`: the app waits in there for the row of the next step. Latched before, each step would be confirmed one loop late and wait up to 16 ms.
- The app never waits for the test, so a test that died can't hang it.
- Log one line when it is open (`test clock: on`), and one if the memory isn't there. Nothing without the variable.

### Which clocks move

| Moves | Stays real |
| --- | --- |
| `nowSec()`, `nowUs()` (`TeamTelemetry.cpp`): expiry, sending, sharing, round trips | The VR heartbeat (`VrPublisher.cpp`): other processes compare it with their own clock |
| `SampleClock` in `onSample()` | `Present()`, `VrImageSettle` |
| `sampleRowData()`'s time in Move & resize | The state for the page every 250 ms, and the page's own timers |
| `FramePace` in `Overlay::update()` | Windows, menus, files, updates, the VR layer setup, the wait for a second copy |
| | `seq` in `TeamTelemetry.cpp` (wall clock, must rise across restarts), all of `xr_layer/`, `irsdk/` |

`laps_tick()` uses iRacing's `SessionTime`, which comes from `FakeSim`, so `ReferenceLap.cpp` doesn't change.

### No drawing while skipping

In `Overlay::update()`, return right after `onSample()` if `clock_skipping()`. That leaves out both images, the VR heartbeat and `Present()`, which would otherwise take a monitor frame for each step. In `performance_mode_30hz` nothing changes.

### Main loop

Beside `SLIDE_GUIDE_TEST_VR_LAYER`: `clock_open( testClockName( appVersion(), env ) )`. `clock_latch()` right after `ir_tick()`, before `team_tick()`. `clock_done()` as the last statement of the loop, on every path through it: it sets `seen`, and raises `frames` if the loop drew.

### The simulators and Skip

**Overview**: C# in `tests/smoke.ps1`.

1. `TestClock` creates the memory with a random name (`Local\SlideGuideTestClock-<guid>`), and `Start-App` always passes it in `SLIDE_GUIDE_TEST_CLOCK`. The offset stays when the app restarts, because both simulators keep running.
2. `Lap.Now` = `Lap.Clock` plus the offset. `FakeSim`, `FakeRelay` and their `Since` / `lappingSince` use it instead of `Lap.Clock.Elapsed`.
3. `FakeSim.OnTick` and `FakeRelay.OnTick`: move the body to a method that `Skip` can call. While `TestClock.Paused` is set, the timer callbacks return at once, before they take the lock, or they would pile up.
4. `TestClock.Skip(sim, relay, seconds)`. `relay` may be null; without a `sim` it throws, because without iRacing's event each step takes 16 ms.

```text
Paused = true; skipping = 1
for each 1/60 s:
    offset += 1/60 s
    every 3rd step: relay pass (50 ms, as its timer)
    step number + 1 is written, then the sim's row and tick, then its event
    wait until seen == step      (spin and yield, no Sleep(1); 2 s without an answer: throw)
skipping = 0; Paused = false
wait until frames has risen by 2, then 50 ms for the desktop to show it
```

The step must be visible before the event wakes the app. If the app happened to run between the two, it confirms a step with the row before it: the next row is then 2/60 s later, which every rule allows.

5. In PowerShell: `Skip-Time([double]$seconds)`, and `Wait-Skipping([scriptblock]$test, [double]$seconds, [string]$what, [double]$by = 0.5)`, which is `Wait-Until` with `Skip-Time $by` between the tries and `$seconds` of skipped time as its limit. Both use the case's `$sim` and `$relay`.

### lineup

- The first lap: `Wait-Skipping` for the text, 25 s, by 1 s. The window's text lags by up to 250 ms of real time, so a little more is skipped than needed.
- The sleeps of 6, 4 and 4 s: `Skip-Time`.
- `Wait-Centers` and `the stretch has just passed`: `Wait-Skipping`.
- `Wait-Moving` (`Get-MovingRows`) stays real: it proves that rows move and are drawn without skipping.
- All tolerances stay (8 and 40 columns), and `suite lineup-metrics: ok` too.

**Feedback loop**:

- **Playground**: print the number of steps and the real time of each `Skip` in the log.
- **Experiment**: skip 1 s and 20 s; with and without a relay; across an app restart; with the app killed (must fail in about 2 s with a clear message).
- **Check command**: `tests/sim-pc.sh smoke lineup`, five times in a row without a failure

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`, `test_clock()`), written first

- `testClockName()`: the name for `dev`; empty for `2026.12.27`, `2026.12.27.1` and an empty version, and for an empty variable
- Without a clock: `clock_sec()` follows `steady_clock`, `clock_skipping()` is false
- With memory made by the test: an offset counts only after `clock_latch()`; `clock_done()` sets `seen` to the latched step, not to a newer one; `frames` rises only when not skipping
- `clock_open()` with a name that doesn't exist: false, and real time
- End with `suite test-clock: ok`, like `suite lineup: ok`. Leave the clock closed for the tests after it

### Smoke

- `lineup` as above, and `SMOKE_FORCE_FAIL=1`
- Then once, unchanged, all cases with a simulator: `stacks graphs gear metrics menu reference drivers layouts share import`

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Clock | Active in a release | The variable is set on a user's PC | Wrong graphs | `testClockName()` and its unit test. `main.cpp` must pass `appVersion()`, never a version that a test variable can change (`SLIDE_GUIDE_TEST_VERSION`), and nothing else may call `clock_open()` |
| Skip | Hangs | The app ended or shows a message | The case runs into its 120 s limit | 2 s for each step, then a clear error |
| Skip | Steps take 16 ms | Event or latch in the wrong order | Skipping is as slow as waiting | Log the real time for each skip; aim for 1 to 3 ms a step |
| Relay | Teammate's lap breaks | Packets late or lost in the socket | Not lined up | One relay pass for every 3 steps, never a burst |
| Timers | A burst of ticks after a skip | Callbacks waited for the lock | Double rows | They return before the lock |
| VR | A slot looks stale | No heartbeat for over 1 s of real time | `VrSlot.Showing()` leaves it out | `Skip` waits for drawn frames at its end |

## Validation Commands

```bash
tests/sim-pc.sh unit        # with "suite test-clock: ok"
tests/sim-pc.sh smoke lineup
SMOKE_FORCE_FAIL=1 tests/sim-pc.sh smoke lineup   # must fail, with "(forced to fail)"
tests/sim-pc.sh smoke stacks graphs gear metrics menu reference drivers layouts share import
```
