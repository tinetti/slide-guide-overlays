# Implementation Spec: Reference Presets - Phase 1: Corners and optimum laps

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

A lap gets three new things: the time at every position, a mark that says whether it was clean, and the source (driver and car geometry) of each position. With those, an optimum is an ordinary `Lap` whose pieces come from different laps. It draws, saves and loads like any other.

Everything in this phase is pure code with unit tests. The only change in the running app is that a lap with an incident no longer becomes the best lap. Presets come in phase 2, teammates in phase 3.

Start from `main` after `feat/panel-layouts` and the gear metric (`docs/ideation/gear-metric/`) are built and merged. Functions are named here instead of line numbers, because those branches move them. The gear is part of every sample by then, so joining corners takes it along without extra code.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Leave out the whole lap after an incident** — rejected: only that corner. John's choice; stricter and simpler.
- **The incident rule also applies to "my best lap" from now on; the file already there stays** — rejected: only the new presets. One rule is simplest.
- **Borders come from the user's best lap** — rejected: where all laps are at full throttle, or iRacing's sectors. One careless lap would merge corners, and sectors are too coarse. Without a best lap yet, laps are compared whole.
- **An optimum is stored as an ordinary lap with a time at each position** — rejected: keep every lap and calculate again. It can be improved corner by corner without a growing store of laps.
- **When the borders move, the optimum keeps its lap and only later laps are compared at the new borders** — rejected: promise that every corner is always the fastest ever driven. That needs every lap or frozen borders; the total still never goes up.
- **A best lap from an older version gives borders, but doesn't enter the all-time optimum** — rejected: estimate its corner times from speed. The file has no times, and an estimate could keep a wrong corner for good.
- **No smoothing where two pieces meet** (out of scope) — it would show values nobody drove.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: `tests/telemetry_tests.cpp`, with laps made by a helper from a list of (length in laps, seconds, throttle) pieces.

**Why this approach**: it is all pure code, and the unit run needs no window or iRacing.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `OptimumLap.h`, `OptimumLap.cpp` | Corner borders and joining laps. No iRacing, config or overlay dependency |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `LapPos::incidents` (-1 = unknown) |
| `ReferenceLap.h`, `ReferenceLap.cpp` | New fields of `Lap`; times and clean mark in `LapRecorder`; file format `SGL3`; `offerBest()` takes only clean laps |
| `TeamTelemetry.cpp` | `team_myLapPos()` fills `incidents` from `ir_PlayerCarMyIncidentCount` if `isValid()` |
| `tests/telemetry_tests.cpp` | Suites `optimum` and `cleanlaps`; `--ibt` also shows incident timing |
| `tests/smoke.ps1` | `FakeSim` publishes `PlayerCarMyIncidentCount` = 0, or no simulated lap counts any more |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `CLAUDE.md`, `README.md` | Clean laps, the file format, corners |

## Implementation Details

### Step 0: how late does iRacing count an incident?

A finished lap must wait until an incident just before the line has been counted. Nobody has measured that delay.

1. In `listIbt()`, read `PlayerTrackSurface` (0 = off track) and `PlayerCarMyIncidentCount` as optional variables, and print every rise of the count with the time since the car last went off track.
2. Run it on the `.ibt` files on the Sim PC (`Documents\iRacing\telemetry`), read only. Never copy or commit one.
3. Set `INCIDENT_DELAY` to the longest plausible delay, rounded up, at most 2.5 s (the recorder gives up at 3 s). If the files say nothing, use 1.5 s and write that in the notes as unmeasured, for John's live check in phase 2. Also note whether an offline test session counts incidents.

### Lap and recorder

**Pattern to follow**: `LapRecorder::add()` in `ReferenceLap.cpp`

```cpp
enum class LapMark { Unknown, Clean, Incident };    // Unknown: the count isn't known for the whole lap

struct LapSource { std::string driver; SlipGeom geom; };

struct Lap
{
    // ...the existing fields
    LapMark                mark = LapMark::Unknown;
    int                    session = 0;     // iRacing's SubSessionID; 0 = none. Used from phase 2 on
    std::vector<float>     at;              // LAP_BINS: seconds from the line to the start of each bin; empty = not known
    std::vector<LapSource> sources;         // only for an optimum; empty = `driver` and `geom` for the whole lap
    std::vector<uint8_t>   source;          // LAP_BINS indexes into `sources`
};
```

**Key decisions**:

- The recorder calculates the times, not `LapTrace`, because a teammate's rolling trace has no lap start.
- The time of a bin is when the car crossed its start, by linear interpolation in position between two samples. The start of the lap is when it crossed the line, also interpolated.
- When iRacing's lap time arrives, all times are scaled by `lap time / measured time`, so they end exactly at the lap time.

**Implementation steps**:

1. For each sample that continues the one before, set the time of every bin whose start lies between them. At the line, close the old lap and open the new one at the interpolated crossing.
2. Remember the incident count at the line. Another count during the lap makes it `Incident`. -1 anywhere makes it `Unknown`, unless it is already `Incident`.
3. A finished lap keeps waiting until it has its time **and** `INCIDENT_DELAY` has passed. A change of the count in that time marks both the finished lap and the one in progress, since it can't be known whose it was.
4. `add()` still returns true for every timed lap and `last()` returns it, whatever its mark. Import and "use last lap" depend on that.
5. `LapStore::offerBest()` refuses a lap that isn't `Clean`.

**Feedback loop**:

- **Playground**: a test helper that drives a lap from pieces, at a given sample rate
- **Experiment**: 60 and 20 samples a second; corners of different speed; incident in mid-lap, just before the line, just after it; count unknown from the start or halfway
- **Check command**: `tests/sim-pc.sh unit`

### Corner borders

```cpp
// Bins where a corner starts, ascending; the first is always 0, the line. {0} if nothing is known.
std::vector<int> cornerBorders( const Lap& best );
```

1. Full throttle is `extra` and `throttle >= 0.95`.
2. Ignore lifts shorter than 0.3 s (also covers gear changes), then ignore full-throttle stretches shorter than 1 s.
3. Every stretch that is left has a border 0.5 s before its end, the lift. So a corner includes the straight after it, because John wants to prioritize exit speed. (Changed on 2026-12-28; it was the middle of the stretch by time.) The 0.5 s keep a lap that brakes a little earlier from braking in the corner before.
4. The line is always a border, because a lap starts and ends there. A stretch across the line also has the border before its lift, so the straight after the line is a part of its own: its time comes from the last corner of the lap before, not from the first corner. Its length counts on both sides of the line.
5. A lap without `at` (a file of an older version) gets estimated times for these limits only: each bin takes `1 / speed`, scaled to the lap time. Use at least 1 m/s.

The limits are constants with a comment, not settings.

### Joining

```cpp
// Takes over each corner in which `lap` is faster. An empty optimum becomes the whole lap. Returns whether it changed.
// Does nothing for a lap that isn't clean, has no times, or is for another track.
bool improveOptimum( Lap& optimum, const Lap& lap, const std::vector<int>& borders );

const LapSource lapSourceAt( const Lap& lap, float pct );    // `driver` and `geom` of the lap itself without sources
```

1. The time of corner [a, b) is `at[b] - at[a]`, with the lap time as the end of the last one.
2. If the lap is faster there, copy its bins (also unknown ones) and its source. Compare in `double`, strictly faster.
3. Rebuild `at` from the corners' own times, one after the other. The optimum's `time` is their sum, `mark` is `Clean`.
4. Set `delta` to NAN in every bin: values from different laps relative to a changing best lap mean nothing together.
5. Reuse a source with the same driver and geometry, and remove unused ones. With 255 sources in use, leave the corner as it is.

**Feedback loop**:

- **Playground**: laps with three corners of chosen times
- **Experiment**: a lap that is slower overall but faster in one corner; equal laps; borders moved between two laps; two geometries; a lap without full throttle
- **Check command**: `tests/sim-pc.sh unit`

### Files

**Pattern to follow**: `lapWrite()` and `parseLap()`

`SGL3` has the content of `SGL2` (the gear metric's format: `SGL1` and a gear byte per bin) in the same order, plus: after the car, `session` (int), `mark` (byte), whether there are times (byte) and the number of sources (byte), each with driver and geometry; per bin one source byte beside the flags, and a tenth float, the time. `lapRead()` accepts all three, `lapWrite()` writes only `SGL3`. A file in either older format has no times. Reject times that aren't finite, go backwards or exceed the lap time, and source indexes that are out of range. Update `MAX_FILE`.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite optimum: ok` and `suite cleanlaps: ok`, printed only without failures in them, like `suite laps: ok` |

**Key test cases** (`optimum`):

- Borders 0.5 s before the lift; a 0.2 s lift and a 0.5 s blip make none; full throttle across the line gives the line and the border before the lift; no full throttle gives one corner
- A lap that is slower overall improves one corner, and only that one changes
- The total equals the sum of the corners, and never goes up over 200 random laps with borders that change
- Each position gives the driver and geometry it came from, also after writing and reading
- An `SGL1` and an `SGL2` file load, have no times, give borders, and are refused by `improveOptimum()`; the `SGL2` one keeps its gears
- Each position of an optimum has the gear of the lap it came from, also after writing and reading

**Key test cases** (`cleanlaps`):

- Times agree with the lap time, and with the known times at three positions, within 0.05 s at 60 and 20 samples a second
- The marks for each incident case above, and the lap after an incident is clean
- `offerBest()` takes only clean laps; `last()` still has the others
- Damaged `SGL3` files are ignored: cut off, a bad source index, times that go backwards

### Regression

- `tests/sim-pc.sh smoke reference import`

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Recorder | Cut corner counted as clean | iRacing counts later than `INCIDENT_DELAY` | A wrong corner stays in the optimum | Step 0; John's live check |
| Recorder | No lap ever counts | The incident variable is missing | Best lap never changes | Log once: "laps: no incident count" |
| Borders | One border too few or many | Unusual throttle use | Coarser or finer corners | Total still never goes up; borders are logged in phase 2 |
| Joining | Step in speed at a join | Two laps with different exit speed | A jump in the curve | Accepted; the border is 0.5 s before the lift, where both laps are normally still at full throttle |
| Files | An older app ignores `SGL3` | Going back to an older version | It starts a new best lap over it | Accepted, mention in the PR |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke reference import
```

## Open Items

- [ ] `INCIDENT_DELAY`, from step 0
