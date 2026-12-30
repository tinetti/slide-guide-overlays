# Implementation Spec: Corner List Bars

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Everything that decides what shows is pure code, so the unit tests cover it. `Corners.cpp` calculates the averages from the passes that `DriveHistory` already keeps. `CornerDisplay.h` turns the times into a table: `cornerBars()` takes one column of differences and returns one bar per corner, and is called once for each time column. `OverlayCornerList.h` only draws the cells.

A time column added later is a name in `CORNER_LIST_COLUMNS` and a value in `CornerListTimes`. The width in characters follows from the number of columns. There is no registry and no setting.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Bars inside each time's cell** — rejected: fully colored cells, or strips under the times. John chose B from the mockups.
- **Color and rank in every time column** — rejected: one bar column in place of +/-. John wants every column, also later ones, to show how it compares.
- **Green only if faster than REF** — rejected: the best of the column is always green. Green would otherwise also show on corners that lose time.
- **Bar length and brightness follow the rank** — rejected: the size of the difference. One big mistake would flatten all other bars.
- **Best 3 of the last 5 clean passes of the corner** — rejected: the last 5 passes including incidents, or only full laps.
- **With 1 or 2 clean passes AVG is the average of those** — rejected: a dash until there are 3.
- **The current corner keeps its place in the ranking by its last whole pass, but its bar is hidden while it runs** — rejected: rank it live, or leave it out. Both would make the other bars jump.
- **The bars have their own colors, all dark enough for white text; only green differs from the mockup** — rejected: the mockup's bright green, or `cornerColor()`, which belongs to the corner delta strip and must not change.
- **The LAP row's AVG comes from whole laps in the drive history** — rejected: a new list of iRacing's lap times.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit test suites `corner-list-bars` and `corner-average` in `tests/telemetry_tests.cpp`.

**Why this approach**: all rules are pure code; only the drawing needs the smoke case `corners`.

## File Changes

### New Files

None.

### Modified Files

| File Path | Changes |
| --- | --- |
| `Corners.h` | `CornerTimes::avg`, `cornerAverage()`, `CornerBoard::lapAverage()` |
| `Corners.cpp` | Calculate both; recalculate at the line |
| `CornerDisplay.h` | Bars, the table with its columns, new sample rows; the difference and its color go |
| `OverlayCornerList.h` | Draw cells with bars, the AVG column, the new log line |
| `tests/telemetry_tests.cpp` | Two new suites; the row tests rewritten |
| `tests/smoke.ps1` | `Wait-ListRow` with AVG, pixels of the bars |
| `README.md` | What the columns and bars mean |
| `CLAUDE.md` | The corner list's description and log format |

## Implementation Details

### Averages (`Corners.h/.cpp`)

```cpp
// The average of the best 3 of these, or of all if there are fewer. NAN = none
float cornerAverage( std::vector<float> times );
```

1. `calculate()` goes through `passes()`, newest first, and gives the first 5 clean ones to `cornerAverage()`.
2. The same for `passes( 0, 0 )`, whole laps, into `m_lapAverage`.
3. A pass that isn't clean yet sets `m_settles`, for laps too. `add()` also recalculates when the car crosses the line, so the lap's average works without corners.

**Feedback loop**: suite `corner-average`; try 0, 1, 2, 3, 5 and 6 passes, incidents, Active Reset and a new session.

### Bars and rows (`CornerDisplay.h`)

```cpp
struct CornerBar { unsigned color; float length; };     // length: share of the cell, 0 = no bar
std::vector<CornerBar> cornerBars( const std::vector<float>& deltas );
```

- Differences are compared in whole hundredths. Up to 0.05 s: gray, length 0.12. NAN: no bar.
- Otherwise: the share of the corners on the same side of REF that differ by no more than this one. The worst has 1, and equal ones the same.
- The colors run from dark to full red (`0xc72121`) or green (`0x14843c`).
- LAP row: no bars; text green, red or gray, white if there is no difference to show.
- Corner in progress with a running time: LAST shows it, without a bar. The ranking uses its last whole pass.

**Feedback loop**: suite `corner-list-bars`; try all slower, all faster, ties, one outlier, NAN, one corner.

### Drawing (`OverlayCornerList.h`)

Columns are 8 characters wide, with the text ending half a character before the right edge. The cell has a dark background, then the bar from the left, then white text. The mark of the current corner stays under the number and REF.

### Smoke case `corners`

Rows are now `REF BEST AVG LAST`. The pixels of LAST show a full green bar in corner 1, a full red one in corner 2 and none in corner 3, where the car is. BEST in corner 3 has a short gray one.

## Testing Requirements

See the two suites above. Also: white text has a contrast of at least 4.5 on every bar, and the text size in the default window is as before (15.96 px at 316 x 256).

### Manual Testing

- [ ] John compares the list with version B in `mockup/corner-list.html` on the Sim PC
- [ ] John uses it while driving, also in VR

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Averages | Late | A pass counts as clean 2.5 s after its end | AVG and BEST follow LAST with a delay | Accepted, as BEST does today |
| Averages | Slightly off in the LAP row | Measured by the app, not by iRacing | About 0.01 s | Accepted in the contract |
| Bars | Rounding | 0.6 s calculated in two ways | Equal corners would get different bars | Compare whole hundredths |
| Bars | Small losses look bad | The worst corner lost only 0.06 s | Full red bar | Accepted: rank, not size; gray up to 0.05 s |
| List | No times by position | Old or imported reference | No differences | The reason shows instead, as before |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke corners
```
