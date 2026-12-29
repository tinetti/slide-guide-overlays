# Implementation Spec: Corner Practice - Phase 1: Corners and their times

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

A new pure module `Corners.h/.cpp` finds the corners of a lap by three rules, keeps what the user drove by track position, and cuts that into passes of corners. A small runtime part (`corners_*`, like `laps_*`) runs once per main loop iteration, right after `laps_tick()`. Nothing is drawn in this phase; the window gets the three rules, and the log shows the corners.

`cornerBorders()` keeps its behavior and fixed values, because the optimum laps depend on it. Only its search for full-throttle stretches moves into a function with the thresholds as parameters, which both use.

The driven times are kept by position for the whole session and not as one best and last time per corner. When the reference changes, they are cut again at the new corners, so BEST and LAST survive a new reference.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice` (never in the main checkout), on the branch `ideation/corner-practice`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `f91462b`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The app counts corners itself, by rules that the user can change, when a reference is loaded**: rejected: Correcting single numbers per track, or a table of official numbers. John's choice; the rules work on every track without maintenance
- **Colors follow the corner live and are fixed at the next corner**: rejected: Only a final color, or judging the corner without its straight. Quick, and a slow exit still counts
- **Single passes count, from full laps and Active Reset**: rejected: Only corners of complete laps. John practises both ways
- **The list shows three times and one difference**: rejected: Differences only, or columns that can be chosen. John's choice; fewer settings
- **Green and red shades by the size of the difference**: rejected: Racing colors with purple. Shows how much, not only which way
- **Flashes 0.25 s apart by default, adjustable**: rejected: 1 s, 0.5 s or fixed distances. John's choice
- **BEST is the best clean pass of this session**: rejected: Best ever, or the corners of the best lap. Shows whether today's practice works, also with Active Reset
- **The app keeps the driven times by track position for the session, and cuts them into corners again when the corners change**: rejected: Keeping one best and last time per corner. With the best lap as reference, every new best lap would otherwise empty the list
- **List and marker are overlays of their own**: rejected: A new kind of panel in a stack. Everything in a stack assumes a graph over time with rows of equal height
- **Eight VR slots, falling back to four when an older mapping is still open**: rejected: Sharing the four slots. The list or marker would silently be missing next to four stacks
- **The list and the marker are off until the user switches them on**: rejected: On by default. Teammates who update shouldn't get three new windows
- **One smoke case for all three features**: rejected: One case each. A full run takes about 267 s of the 300 s limit
- **A reference without times by position (a lap saved by an old version, or imported from Garage 61 before this) gives corners and the marker, but no times; the list says to import or save it again**: rejected: Estimating the times from the speed. The car's line is longer or shorter than the track's middle, so an estimate can be off by more than the 0.05 s that count as equal
- **The bar, list and marker use the new rules; the optimum laps keep cornerBorders() with its fixed values. Both share the search for full-throttle stretches**: rejected: The adjustable rules for the optimum laps too. Critics: the contract didn't say which; this is the smaller change, and settings for the display don't affect lap times
- **The distance before the lift is calculated from the reference's speed and times**: rejected: Reading the track's length from iRacing. Critic: the app doesn't know the length; laps already have speed
- **Corner delta is only for the user (me)**: rejected: Every driver, like all other metrics. Critic: corner times for teammates are out of scope, so it would have no meaning for them
- **Hide panels and the switches for monitors and VR also control the list and the marker**: rejected: Switches of their own for each place. Critic: new overlays would ignore them; for the user they are all panels
- **In the fallback with four slots, stacks go first, and the window says that iRacing must be restarted for the rest**: rejected: Leaving something out without a word. Critic: the list or marker would silently be missing
- **Phase 1 first checks in a recorded .ibt what Active Reset does to time, position and incident count**: rejected: Simulating it from a guess. Critic: the simulated reset could pass while the real one fails
- **The acceptance check reads the saved output of a full smoke run on the same code**: rejected: Running all cases in the check. Critic: the verifier stops a command after 120 s
- **The VR slot tests get a new suite, vrslots-eight**: rejected: Extending the suite vrslots. Critic: its line is already printed today, so the check would pass without the feature

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests (`tests/telemetry_tests.cpp`) for pure code, the smoke case `corners` for what is drawn, and `ui/panel.html` in a normal browser (sample state) for the page.

**Why this approach**: nearly everything here is pure code, so the unit tests show each mistake directly.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Corners.h` | Rules, corners, driven history, and the `corners_*` runtime functions |
| `Corners.cpp` | Their implementation |

### Modified Files

| File Path | Changes |
| --- | --- |
| `OptimumLap.h`, `OptimumLap.cpp` | Extract the search for full-throttle stretches, and make `binTimes()` usable from `Corners.cpp`. `cornerBorders()` gives the same results as before |
| `ReferenceLap.h`, `ReferenceLap.cpp` | `laps_sessionBest()` and the time of the user's last finished lap in this session |
| `Garage61File.cpp` | Fill `Lap::at` |
| `PanelMessages.h`, `PanelMessages.cpp` | Command `cornerRule`, and the rules in the state |
| `main.cpp` | `corners_tick()`, the command, the state |
| `ui/panel.html` | Three number fields in Settings, and the sample state |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | New files |
| `tests/telemetry_tests.cpp` | Suite `corners` |
| `tests/smoke.ps1` | `CornerPlan` for `FakeSim`, and the case `corners` |
| `tests/check.sh`, `tests/sim-pc.sh`, `tests/sim-pc.ps1` | The name of the new case, wherever cases are listed |
| `CLAUDE.md` | Corners, the rules, the new case |

## Implementation Details

### 0. What Active Reset does (before any code)

**Overview**: the plan assumes that a reset is a jump in `LapDistPct` while `SessionTime` goes on. Nobody has checked.

1. Look read-only at the `.ibt` files on the Sim PC (`ssh john@skytech.local`, PowerShell; iRacing's telemetry folder is under John's Documents). Never change, move, copy into the repo or commit one. Use a throwaway script or program outside the repo; the format is in `irsdk/irsdk_defines.h` and `IbtFile.cpp`.
2. Search for jumps of `LapDistPct` back to nearly the same position two or more times in a file while `IsOnTrack` stays or returns within seconds.
3. Note what `SessionTime`, `LapDistPct`, `IsOnTrack`, `IsOnTrackCar`, `OnPitRoad` and `PlayerCarMyIncidentCount` do around it, and model the simulated reset on that.
4. If no file has one, do not stop. Build for these: a jump in either direction, `IsOnTrackCar` false for a while, an incident count that goes down or up at the jump, and time that goes on or back. Write in the implementation notes that John must record a file with a few Active Resets, and that it is open.

### 1. Corners of a lap

**Pattern to follow**: `OptimumLap.cpp:35` (`cornerBorders()`)

```cpp
struct CornerRules { int fullMs = 1000; int offMs = 300; int borderM = 30; };   // limits: 100-5000, 50-2000, 0-200

struct Corner
{
    int start;      // bin; the corner ends where the next one starts, the last one where the first does
    int lift;       // bin: the end of the full throttle
    int brake;      // bin, -1 = the lap doesn't brake in it
    int turn;       // 1 = left, -1 = right, 0 = neither
};

// In the order of their lifts after the line. Empty if there is none.
std::vector<Corner> findCorners( const Lap& lap, const CornerRules& rules );
```

**Key decisions**:

- A lift counts after at least `fullMs` at full throttle (95%) and if it lasts at least `offMs`. Shorter lifts belong to the straight. The search goes around the line, so a straight across it is one straight, and a lift exactly at the line is found.
- `start` is `borderM` before the lift, but not before the start of that straight. The distance comes from the lap's speed and times (`hypot(vx,vy)` times the bin's duration); the app doesn't know the track's length. If the lap has no times, use `binTimes()`, which estimates them.
- `brake` is the first bin from the lift on, within the corner, with the brake at 5% or more for at least 0.1 s. If the lap already brakes at the lift, it is where that braking began, before the lift, but not before the start of the straight. Drivers overlap the pedals: on a real lap of Suzuka 5 of 10 corners brake 4 to 12 m before the throttle is under 95%.
- `turn`: add up yaw rate times time from the lift on. The direction in which the sum first passes 10 degrees counts, so a chicane has the direction of its first part. If it never does, the sign of the whole corner's sum if that is over 2 degrees, else 0. Positive yaw rate is to the left (`SLIP_ANGLE_FRONT_REAR.md:292`).
- One lift gives one corner that is the whole lap.

**Implementation steps**: write tests; extract `fullThrottleStretches( full, at, shortestLift, shortestStraight, around )` with the existing corner tests staying green and unchanged; write `findCorners()`.

**Feedback loop**:

- **Playground**: made-up laps, with the helpers of the tests at `telemetry_tests.cpp:2902`
- **Experiment**: 0, 1, 3 and 40 corners; each rule just below and above its limit; a straight across the line; a lift at the line; a chicane left-right; a corner without braking; braking that starts before the lift; a lap with unknown bins and one without times
- **Check command**: `tests/sim-pc.sh unit`

### 2. What the user drove

```cpp
struct Pass { float time; bool clean; double end; };

// The user's driving in this session by track position, so that it can be cut at any corners
class DriveHistory
{
public:
    void add( const LapPos& pos, double t );    // each frame; decides itself whether the car drove on
    void interrupt();                           // not driving
    void clear();
    // Newest first; only passes driven without a break from bin `start` to bin `end`
    std::vector<Pass> passes( int start, int end ) const;
    // Seconds since `start` was passed, NAN if the car hasn't driven here from there without a break
    float since( int start ) const;
};
```

**Key decisions**:

- It holds pieces of at most one lap: a start time, the time per bin (`LAP_BINS` floats, NAN = not driven), whether it follows the piece before across the line without a break, and the times of incidents. That is 32 KB per piece. Keep the newest 500 pieces.
- A break is what `LapTrace::add()` calls not continuing, plus pit road, not driving and time going back. Put that rule in one function that both use; don't copy it. Several bins passed in one step get interpolated times, as `m_at` does (`ReferenceLap.cpp:63`).
- A pass that wraps needs two pieces that follow each other. A corner that is the whole lap has `start == end` and goes from one passing to the next.
- Clean: the incident count is known and no change lies between the start and `INCIDENT_DELAY` (2.5 s) after the end. Until that time is over the pass isn't clean yet, so it can't be the best. If a break comes earlier, the wait ends there: otherwise a corner repeated with Active Reset would never count. A change at or after the break doesn't belong to it.

**Feedback loop**:

- **Playground**: a helper in the tests that drives positions at 60 Hz, with jumps and incidents
- **Experiment**: a full lap; a reset before, in and after a corner; three repeats without finishing a lap; an incident 2 s and 3 s after the end; a wrap; 30 Hz instead of 60; time going back; 501 pieces
- **Check command**: `tests/sim-pc.sh unit`

### 3. Runtime

**Pattern to follow**: the `laps_*` functions at `ReferenceLap.cpp:744`

```cpp
struct CornerTimes { float ref, best, last; };                  // seconds, NAN = none

class CornerBoard                                               // pure; the runtime holds one
{
public:
    void setReference( const Lap* lap, unsigned version, const CornerRules& rules );    // each frame, cheap if nothing changed
    void add( const LapPos& pos, double t );
    const std::vector<Corner>& corners() const;
    CornerTimes times( int corner ) const;
    bool hasTimes() const;                                      // the reference has times by position
    int  current() const;                                       // corner the car is in, -1 = not known
    int  pass() const;                                          // number of the pass in progress, -1 = none
    float delta( int pass ) const;                              // live, then final; stays as it was after a break. NAN = none
};

void corners_tick( ConnectionStatus status );                   // after laps_tick()
const CornerBoard& corners_board();
CornerRules corners_readRules();                                // from General, limited
```

**Key decisions**:

- Corners are found when another lap is shown (`laps_version()`), when the rules change, and when track or car change. `laps_version()` doesn't change when the shown optimum improves: then the corners stay, but the reference times are read again. The lap's time always goes down in that case, so compare it.
- The live difference is the time since the corner's start minus the reference's time from there to the same position. At the corner's end it is the final one and never changes again.
- A pass without its start (after a reset, out of the pits) has no difference.
- Passes are numbered through the app's run. Their differences are kept, so that phase 2 can color what was drawn before the reference changed.
- `best`, `last` and `ref` are calculated when something changed, not each frame.
- History is cleared when track, car or session change.
- Log one line when the corners change: `corners: 3, at 21.0% 48.2% 90.1%`.

### 4. Garage 61

Add `Lap::at` in `garage61ReadLap()` (`Garage61File.cpp:175`): rows are 1/60 s apart, so interpolate the passing of each bin, count from the line and scale to `lap.time`. The file starts and ends within 1% of the line; the few bins that wrap belong to the start or the end by position. Values must not go down and must stay within the lap time. The lap stays `Unknown`, so nothing else changes.

### 5. Rules in the window

**Pattern to follow**: `opacity` (`PanelMessages.cpp:166`, `ui/panel.html:350`, `1545`)

`{"cmd":"cornerRule","rule":"full","value":1000}`, also `"off"` and `"border"`; whole numbers within the limits, anything else is refused. Keys `corner_full_ms`, `corner_off_ms` and `corner_border_m` in `General`. State: `"cornerRules":{"full":1000,"off":300,"border":30}` and `"corners":3`.

Settings gets a group "Corners": "Full throttle before a corner, ms", "Off throttle in a corner, ms", "Corner starts before the lift, m", and a line "3 corners in the reference lap", or "No reference lap" or "No corners found". Number fields only, no sliders.

### 6. Simulated driving

A new class `CornerPlan` beside `LapPlan` in `smoke.ps1`; `LapPlan` stays as it is, because other cases read its brake. 40 m/s, and a line in the middle of a straight. Corner 1 turns left and brakes 0.4 s after the lift. Corner 2 turns right and brakes. Corner 3 turns left and doesn't brake. Lap kinds: one to become the reference, one with corner 1 at least 0.4 s faster and corner 2 at least 0.4 s slower. `FakeSim.Reset()` jumps back to a position, as found in step 0. The case so far: record a reference, check the number of corners in the page, change a rule and see the number and the setting change.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `corners`: everything above, printed as `suite corners: ok` like the others (`:6766`), and only if all of it passed |
| `tests/smoke.ps1` | Case `corners`: corners in the page, rules saved and applied |

**Key test cases** beyond the experiments above: another reference gives the right best and last times for the new corners; an optimum that improves while shown gives new reference times and the same corners; corners of the optimum laps are as before; a reference without times has corners but `hasTimes()` is false; commands with wrong types and values just outside the limits are refused.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| `findCorners()` | No corner found | Reference never at 95% throttle, or rules too strict | Nothing to show | Empty result, said in the window |
| `DriveHistory` | A reset taken for driving | Small steps after a tow | Wrong time | The speed rule of `LapTrace` |
| `DriveHistory` | Memory | Endurance race | Grows | At most 500 pieces, 16 MB |
| `CornerBoard` | Reference vanishes while driving | iRacing closes, preset without a lap | Dangling pointer | Copy what is needed, keep no `Lap*` between ticks |
| `CornerBoard` | Old reference times | Optimum improves in place | Wrong colors | Compare the lap's time each tick |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corners: ok'
tests/sim-pc.sh smoke corners reference drivers import settings
tests/check-test.sh
```
