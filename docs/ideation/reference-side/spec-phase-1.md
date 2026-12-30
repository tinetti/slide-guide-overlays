# Implementation Spec: Reference Side - Phase 1: Position estimate and laps with heading

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

iRacing gives no left-to-right position live, but exact heading (`YawNorth`), speed and `LapDistPct`. Adding up heading and speed gives the driven path, except for an unknown constant offset (2 numbers) and a slow drift. At the same `LapDistPct` two cars are level, so the vector between them must be at a right angle to the direction of the track. Each corner turns that direction, which makes both numbers of the offset known. A small Kalman filter does this. A Python prototype on 8 real recordings had the right side 100% of the time in 9 cases (over 1 m apart), typical error at most 9 cm, shown 84 to 94%.

Laps get the heading per bin and the driven path per bin. Laps are aligned to each other with the same rule over the whole lap, before parts are joined into an optimum.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-reference-side`, never in the main checkout, on the branch `ideation/reference-side`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `e687db7`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments. John asked for the least code complexity.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- Never copy, commit or print the contents of John's recordings. Never change or delete them.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Estimate the position from heading, speed and LapDistPct**: rejected: Read latitude and longitude. iRacing writes them only to .ibt files
- **Store the heading in laps**: rejected: Work it out from the yaw rate in existing laps. In the prototype this was off by up to 3 m typically, with the wrong side up to 43% of the time
- **Continue the path over the line without a correction**: rejected: Treat the reference's start and end as the same spot. They are up to 3 m apart sideways; the prototype had the wrong side in 12% of a Monza case until this was fixed
- **Bar colored by closing in or moving away, with chevrons from the middle (C6c)**: rejected: Lit halves, a small car, leaning lines and arrows, two rows, solid arrows, marks at the bar's end. John's choice from the mockups
- **Chevrons up to 100% of half the panel, at 12 degrees**: rejected: 45% or 80% at 6 degrees. John's choice
- **Chevrons show John's heading**: rejected: The reference's heading. They point into the bar while he closes in and away from it while he moves away
- **Inside the panel at the top**: rejected: Outside, above the panel. Outside it would cover the panel above, and windows and the VR image would have to grow
- **An own size slider**: rejected: Sharing the corner delta's, or a fixed size. John's choice
- **At least 95% correct side**: rejected: 99%. John's choice; stricter would hide the bar more often
- **Old best and saved laps stay; an old optimum starts again from new clean laps**: rejected: Keep optimums that are partly without a path, or keep a second set of laps. John asked for the least code complexity. Critic: the plan had promised that a new lap or import is enough, which isn't true for best laps and optimums
- **Everything is one tier**: rejected: MVP and Full. John chose all presets, and the checks need them; critic: an MVP couldn't have been accepted on its own
- **Accuracy is also measured with a reference sent through packets**: rejected: Only .ibt recordings. Critic: teammates' laps arrive at 20 samples a second with losses. The prototype still had the right side 100% of the time with 15% lost

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests with made-up tracks for the pure code; `tests/sim-pc.sh side` on real recordings for the accuracy.

**Why this approach**: everything here is pure code, and only recordings have a true position to compare with.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `SidePosition.h` | Pure: path integration, `alignPath()`, the live estimate, resets. Header-only like `CornerDisplay.h`, or with a `.cpp` if it gets long |
| `testdata/side_recordings.txt` | The cases for `--side`: file names only |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `RowData::heading` (YawNorth, rad), NAN = not known |
| `LapTrace.h` | `between()` mixes the heading the short way around (over +-pi); NAN stays NAN |
| `ReferenceLap.h/.cpp` | `Lap::path`; `LapRecorder` fills it; files as `SGL4`; an old optimum isn't read |
| `OptimumLap.cpp` | `improveOptimum()` aligns the lap's path before it takes over corners |
| `IbtFile.h/.cpp` | Optional variable `YawNorth`; a way for the tool to get every row with Lat and Lon |
| `TeamTelemetry.cpp` | `localRowData()` sets the heading from `ir_YawNorth` (NAN if the variable isn't valid) |
| `main.cpp` | Calls `side_tick()` right after `laps_tick()` |
| `tests/telemetry_tests.cpp` | Suites `side-estimate` and `side-laps`, mode `--side` |
| `tests/sim-pc.sh`, `tests/sim-pc.ps1` | Command `side` (also in the `ValidateSet`) |
| `CLAUDE.md` | A section on the estimate, `SGL4`, the `side` command |

## Implementation Details

### Conventions

East is x, north is y. Direction of travel `course = pi/2 - YawNorth + atan2( vy, vx )` (`vy` is positive to the left). Each step adds the mean of the two velocities times `dt`. Checked on the recordings: 0.15 degrees of noise, 0.005 of bias. Pitch makes no difference. Use doubles while adding up; floats per bin are precise enough.

### Lap::path

```cpp
struct PathPoint { float x = 0, y = 0; };
std::vector<PathPoint> path;    // LAP_BINS: where the car was, meters from its first position on this lap; empty = not known
```

`LapRecorder::add()` adds up the path from sample to sample and fills the bins between two samples as it does for `m_at`, also at the line. If a heading is missing anywhere on the lap, the whole path is empty: all or nothing, so nothing else has to deal with parts.

A lap's start and end are different spots sideways (up to 3 m). Never close the loop.

### alignPath()

```cpp
// Moves `path` so that it is level with `base` everywhere: a constant and a drift that grows evenly over the lap
void alignPath( std::vector<PathPoint>& path, const std::vector<PathPoint>& base );
```

With `t(i)` the unit direction of `base` at bin i (central differences) and `s = (i + 0.5) / LAP_BINS - 0.5`, solve the least squares for `c0, c1` (2 numbers each) in `( path(i) - base(i) + c0 + c1 * s ) . t(i) = 0`: 4 unknowns, normal equations, with `0.02 * LAP_BINS` added to the diagonal of the two for `c1`. Prototype: worst error 0.33 m over a lap, typically 0 to 7 cm.

### improveOptimum()

- If both laps have a path: a copy of the new lap's path is aligned to the optimum's, then its corners are taken over like the other data. The optimum's path then has real sideways jumps at the joins. That is right.
- If one of them has none: the optimum's path becomes empty. Times and corners work as today.
- `LapStore::read()` ignores a file of an optimum without a path (from an older version), so the optimum starts again. Best and saved laps without a path are kept. Log one line when an optimum is dropped.

### Files

`SGL4` is `SGL3` plus one byte that says whether the path is known, and per bin the heading and the path (3 floats), all finite. Versions 1 to 3 are still read, without heading and path. Only 4 is written. Update `MAX_FILE` and the comment.

### SidePosition: the live estimate

```cpp
struct Side
{
    bool  known = false;        // offset can be shown
    float offset = 0;           // meters to the reference, right is positive
    bool  headingKnown = false; // needs no position
    float heading = 0;          // degrees that the user points further right than the reference
};
```

State: the user's own path `P`, offset `C` (2 numbers) with covariance `V` (2x2). For every new `SessionTime`:

1. Not `droveOn()`, pit road, or not driving: start again with `P = 0`, `V = 15^2 * I` and `C` so that the car is where the reference is. On pit road and without a reference path nothing is known.
2. `V += 0.1^2 * dt * I`. When the line is crossed also `V += 0.3^2 * I` (the drift of the reference over its lap). **`C` does not change at the line**: treating the reference's end and start as one spot gave the wrong side in 12% of a case.
3. `r` = the reference's path at `pct`, mixed between two bin centers `(i + 0.5) / LAP_BINS`, `t` = its direction there, `D = P + C - r`. Mix `r` and `t` only within one source of an optimum (`Lap::source`).
4. Measurement `D . t = 0` with variance `0.5^2 / dt`: `K = V t / ( t . V t + 0.5^2 / dt )`, `C -= K ( D . t )`, `V -= K ( V t )^T`.
5. `D` again; with `n = ( -t.y, t.x )` (left) the offset to the reference is `D . n` (the user is that far left, so the reference is right). Known if `sqrt( n . V n ) < 1 m`.

**Another reference** (the lap changed, or an optimum's time did, as `CornerBoard` notices it): the estimate keeps its own copy of the reference's path. The new path is aligned to the old one, so the state stays valid and beating the best lap doesn't blank the bar. Without an old path, or for another track, start again.

**Active Reset**: keep the user's samples of this session (run number, pct, heading, speed, `P`; at most an hour) and per run the last `C` and `V`. After a jump, look for the sample with pct within 0.0002, speed within 0.3 m/s and heading within 0.15 degrees, the best match first. Then the car is at that spot: set `C` from it and `V = 0.3^2 * I`, but only if that run's offset was known at its end. Below 5 m/s don't look. In the recordings 19 of 22 jumps matched, mostly to the centimeter, one was 1.9 m off.

Runtime: `side_tick( status )` and `side_now()`, main thread only.

**Feedback loop**:
- **Playground**: suite `side-estimate` with a circle (radius 100 m) and an 8-shaped track, where heading, speed and pct are exact for a given sideways distance.
- **Experiment**: 2 m left, 2 m right and 0; crossing the line; a reset to a driven spot and to one that wasn't; a reference that changes; an optimum joined from laps 3 m apart; a straight before any corner (must stay unknown).
- **Check command**: `tests/sim-pc.sh unit`

### telemetry-tests.exe --side and tests/sim-pc.sh side

`--side <list> <folder>`: `<folder>` is `[Environment]::GetFolderPath('MyDocuments')\iRacing\telemetry` on the Sim PC (it is in OneDrive). Each line of the list has the driven recording and the ones for the reference. Recordings on the same track, cars can differ:

| Driving | Reference from |
| --- | --- |
| `ferrari296gt3_paulricard gp 2026-12-29 17-25-16` | `mercedesamgevogt3_paulricard gp 2026-12-29 14-10-02` |
| `mercedesamgevogt3_roadamerica 2026 full 2026-12-24 23-17-48` | `mercedesamgevogt3_roadamerica 2026 full 2026-12-28 13-12-20` |
| `mercedesamgevogt3_roadamerica 2026 full 2026-12-28 13-12-20` | `mercedesamgevogt3_roadamerica 2026 full 2026-12-24 23-17-48` |
| `bmwm4gt3_monza full 2026-12-20 10-44-27` | `bmwm4gt3_monza full 2026-12-19 18-33-26` |
| `bmwm4gt3_monza full 2026-12-19 18-33-26` | `bmwm4gt3_monza full 2026-12-20 10-44-27` |

- **Pairs**: the fastest complete lap of the reference recording, through `LapRecorder`. **Teammates**: the same pairs, with every third row of the reference, 5% left out (fixed seed), each through `encodePacket()` / `decodeDatagram()` once phase 3 has added the heading; until then without the packets. **Optimums**: at least Paul Ricard, Monza and Road America, from all complete laps of the reference recordings (add the driven one's, and leave those laps out of the count). Recorded laps are `Unknown`, so the tool marks them clean; it changes the times so that the laps win corners in turn, or one lap could win them all. At least 2 sources, or the case fails.
- The estimate runs over the driven recording exactly as `side_tick()` does. The truth comes from `Lat` and `Lon` (WGS84 to local meters) of both recordings: the sideways distance at the same pct, against the reference's direction.
- Counted: on the track (`PlayerTrackSurface` 3), off pit road, over 10 m/s. One line per case: right side in % (known and over 1 m), shown in %, seconds over 1 m, typical and 95% error. A case fails under 95%, under 75%, under 30 s, or if a recording is missing.
- The last line is `PASS: side, 5 pairs, 3 optimums, 5 teammates`, or `FAIL: ...` and exit code 1.
- The whole command must take under 100 s with a warm build, because the acceptance check stops at 120 s. Run cases in parallel threads if needed.
- If the app's rules find no complete lap in one of these files, use another recording of the same track from that folder and say so in the notes. Don't loosen the rules or limits.

## Testing Requirements

| Suite | Cases |
| --- | --- |
| `side-estimate` | As in the feedback loop above; no heading; pit road; 20 samples a second |
| `side-laps` | Path from the recorder, also over the line; one missing heading empties it; `SGL4` round trip; `SGL1` to `SGL3` still read; damaged path refused; an old best stays while a slower lap with heading is offered; an old optimum isn't read and starts again; an optimum joined from two laps has both paths in one frame; a lap without path empties the optimum's path but improves its time; heading mixed over +-pi |

## Failure Modes

| Component | Failure | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Estimate | Too sure, wrong side | Few corners since the start | Misleads the driver | Limit of 1 m, measured by `side` |
| Estimate | Wrong match after a reset | Same spot, similar speed on another lap | Off by up to 2 m until the next corners | Tight limits, 0.3 m uncertainty, the filter corrects it |
| Estimate | Track direction undefined | Two equal path points at very low speed | NAN | Skip the measurement if the direction has no length |
| Laps | NAN in a file | iRacing gives none | File unreadable | All or nothing, finite check |
| Tool | Recording deleted | John cleans up | No proof | Fails, never skips |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit    # suites side-estimate and side-laps: ok
tests/sim-pc.sh side
tests/sim-pc.sh smoke reference drivers corners
```
