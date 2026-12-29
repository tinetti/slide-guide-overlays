# Implementation Spec: Corner Marker Gear

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

The corner marker (`OverlayCornerMarker.h`) today flashes the corner's number on both sides and is empty in between. It becomes: a small corner number at the top of both sides that always shows, and below it the reference's lowest gear, which flashes only on the side the corner turns to. When it flashes (`cornerFlashes()`, `MarkerTimer`), the bell, the switches, the places and the VR slots don't change.

What belongs to a corner of the reference (its gear and where its number appears) is calculated in `Corners.cpp` and kept by `CornerBoard` beside its corners. What shows for a position is pure code in `CornerDisplay.h`. The overlay only draws. No new settings, no new commands, no new files.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The gear is the lowest one the reference uses in the corner** — rejected: the gear at its slowest point, or after the first downshifts. John's choice. A short or mistaken downshift in the reference counts too.
- **The small number shows on both sides, green where the corner turns to and gray on the other** — rejected: only on the turn's side. John's choice; nothing jumps, and the color gives the direction before the flashes.
- **The number changes at 2x the corner's start distance before the lift** — rejected: at the exit of the corner before, at the corner list's own border, or right after the last flash. John's choice.
- **If the first flash comes before that place, the number changes with it** — rejected: always at 2x the distance. A gear would flash under the number of the corner before.
- **An unknown gear flashes as "-"** — rejected: flashing the corner number, or nothing. A corner number could be taken for a gear, and the moment to lift is still useful.
- **Gears and places are calculated again whenever the reference's time changes** — rejected: only when another lap is the reference, like the corners. An optimum improves in place, so the marker would keep flashing an old gear.
- **The simulated laps get gears that change within each corner** — rejected: keeping the simulator's constant gear 3. Any gear in the corner would pass as the lowest.

Decided while writing this spec:

- **While a gear shows, the number is that of its corner.** The third flash lasts 1 s, and the next corner's place can come sooner. Number and gear must never disagree.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for everything pure, then `tests/sim-pc.sh smoke corners` for the overlay.

**Why this approach**: gear, places, colors and room are pure functions; only drawing needs the real window.

## File Changes

### New Files

None.

### Modified Files

| File Path | Changes |
| --- | --- |
| `Corners.h` | `Corner::straight`, `CornerMark`, `cornerMarks()`, `CornerBoard::marks()` |
| `Corners.cpp` | The same; shares the walk back from the lift with `findCorners()` |
| `CornerDisplay.h` | `numberPlaces()`, `numberAt()`, `gearFlashesOn()`, `numberColor()`, room for number and gear; `markerShare()` and `markerBrightness()` go |
| `OverlayCornerMarker.h` | State and drawing, log lines of a dev build, header comment |
| `tests/telemetry_tests.cpp` | Suite `marker-gear`; tests of the removed functions go |
| `tests/smoke.ps1` | Gears in `CornerPlan`, a helper that measures number and gear apart, the `corners` case |
| `CLAUDE.md` | Section on `OverlayCornerMarker.h`, `CornerBoard`, the gears of `CornerPlan` |
| `README.md` | The paragraph on the marker |

### Deleted Files

None.

## Implementation Details

### Gear and place per corner

**Pattern to follow**: `findCorners()` and `CornerBoard::setReference()` in `Corners.cpp`

```cpp
struct Corner { int start, lift, brake, turn;
                int straight; };    // bins of full throttle before the lift, which `start` never goes past

// What the marker shows for a corner
struct CornerMark
{
    int place;      // bin where its number appears: twice CornerRules::borderM before the lift, but not before its straight
    int gear;       // the lowest forward gear from the lift to where the next corner starts, GEAR_UNKNOWN = none known
};
std::vector<CornerMark> cornerMarks( const Lap& lap, const std::vector<Corner>& corners, const CornerRules& rules );
```

**Key decisions**:

- `straight` is the last field, so `{ 900, 1000, -1, 1 }` in the tests stays valid.
- The walk back in meters becomes one static function for `findCorners()` and `cornerMarks()`, called with the distance and the longest way. So does filling unknown bins with the last known row.
- Gears come from bins the lap really has (`getBin()` returned true) and only count from 1 up.
- `CornerBoard::setReference()` calls `cornerMarks()` after its early return, outside of `if( another )`.

**Implementation steps**:

1. Write the failing tests of `cornerMarks()` and of an optimum that improves in place.
2. Extract the two helpers without changing `findCorners()`; the suite `corners` must stay green.
3. Add `straight`, `cornerMarks()` and `marks()`.

**Feedback loop**:

- **Playground**: a new `test_marker_marks()` in `tests/telemetry_tests.cpp`, with laps like those in the suite `corners`
- **Experiment**: gears 6, 0, 3, 4 in one corner; all unknown; reverse; a corner across the line; distances 0, 30 and 200; a straight shorter than 2x; the same version with a faster time and other gears
- **Check command**: `tests/sim-pc.sh unit`

### What shows where

**Pattern to follow**: `cornerFlashes()` and `markerTextPx()` in `CornerDisplay.h`

```cpp
// The bin where each corner's number appears: its mark's place, or its first flash if that comes earlier
std::vector<int> numberPlaces( const std::vector<CornerMark>& marks, const std::vector<Flash>& flashes );
// The corner whose number shows at this position: the one whose place was passed last. -1 without corners.
int      numberAt( const std::vector<int>& places, float pct );
bool     gearFlashesOn( int turn, bool left );      // both sides without a direction
unsigned numberColor( int turn, bool left );        // 0xRRGGBB: green where it turns to, otherwise gray
static const float NUMBER_SHARE = 0.25f;            // of the height, at the top; the gear has the rest
```

**Key decisions**:

- A flash is earlier than a place if it is less than half a lap before it. A plain comparison fails across the line.
- `numberAt()` keeps no state, so it is right at once after an Active Reset.
- Green is the app's `0x22e04a`.
- `markerTextPx()` loses `share` and gets the height of its area. It still never returns less than 1.
- The size is that of a text of the same length made of `8`, not of the text itself: "-" has almost no height and would fill the whole window. So sizes don't depend on the digit either.

**Feedback loop**:

- **Playground**: `test_marker_number()` and `test_marker_room()`
- **Experiment**: flash intervals of 0.1, 0.333 and 2 s; places on both sides of the line; positions exactly on, one bin before and after a place; turn 1, -1, 0 on both sides; windows of 220x220, 400x40, 40x400 and 5x5
- **Check command**: `tests/sim-pc.sh unit`

### The overlay

**Pattern to follow**: the present `onSample()` and `drawNumber()`

**Implementation steps**:

1. `onSample()`: with a known position off pit road and corners, the number is the flashing corner's, else `numberAt()`. The gear shows while `MarkerTimer` says so and `gearFlashesOn()`.
2. In Move & resize without driving: corner 1 to the left, gear 3, steady.
3. `onUpdate()`: the number in the top `NUMBER_SHARE`, the gear below with `gearText()`, white. Both with `drawOutline()`, both inside the one opacity layer.
4. The bell doesn't depend on what is drawn: the left side rings for right corners too.
5. Log lines of a dev build, left side only: `marker: corner 2, flash 3 at 41.2%, gear 3` and, when the number changes, `marker: number 2 at 27.3%` or `marker: no number`.

**Feedback loop**:

- **Playground**: the `corners` smoke case
- **Experiment**: a left and a right corner, between flashes and during the third, on pit road, without a reference, in Move & resize without driving
- **Check command**: `tests/sim-pc.sh smoke corners`

### The smoke case

**Implementation steps**:

1. `CornerPlan` gets `Gear`: 5 on the straights (the helper that reads gear strips knows no color for 6) and for the first fifth of a corner, then a short neutral, then the lowest until 0.7 of it, then one higher. Lowest gears 4, 3 and 2 in corners 1, 2 and 3, so none equals its corner's number. `FakeSim` publishes it with the plan. Adapt the assertion on the gear panel that expects 3.
2. A C# helper beside `[Win]::Heights()` captures one side and returns the color of the number (`green`, `gray`, `none`) and the height of the white gear below it. `Heights()` counts only pixels with much blue, so it misses green.
3. Replace `Get-FlashHeights`, the check for `0 0` between flashes and the 0.5 size ratio, here and in Move & resize. Fit `Assert-Flashes` to the new log line.
4. Assertions, whose texts start as the contract's check expects: `marker colors:`, `marker change:`, `marker gear:`, `marker side:`, `marker hidden:`, `marker sample:`.
5. Places in the lap of 11 s at 40 m/s: with 30 m the numbers change at 95.5, 27.3 and 59.1%; with 20 m at 0, 31.8 and 63.6%. With 10 m the first flash would be earlier: 3.0, 34.9 and 66.7%; the unit tests cover that rule, to save time here.
6. Use the laps that the case already drives: a full run takes about 267 of 300 s.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `marker-gear`, printed as `suite marker-gear: ok` only if none of its tests failed |

**Key test cases**: those under the experiments above, and that `corners` and `corner-display` still pass.

### Manual Testing

- [ ] John drives a few laps with a reference lap, on the monitor and in VR

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Gear per corner | No gear known | Lap from an old version, import without a Gear column | No gear to show | "-" flashes |
| Gear per corner | Old gear | Optimum improves in place | Wrong gear | Calculated whenever the time changes |
| Gear per corner | Mistaken downshift in the reference | The driver of the reference | A gear too low | Accepted by John |
| Number | Wrong corner across the line | Last corner's place before the line | Number of another corner | Distances around the lap, unit tests |
| Number | Corners change during a flash | A rule is changed | Index out of range | Keep the bounds check, for `marks()` too |
| Drawing | Size below 1 | Flat image in VR | DirectWrite refuses, the app closes | `markerTextPx()` returns at least 1 |
| Drawing | Huge dash | Size taken from the ink of "-" | Unreadable | Size from `8` |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke corners

# Last, on the final code: the full run, saved for the contract's check
f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ':!docs' ':!*.md' | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"
mkdir -p x64 && tests/sim-pc.sh smoke all > "$f" 2>&1; tail -3 "$f"
```

Another session can hold the Sim PC; the script waits for it.

## Rollout Considerations

- No migration: settings, places and the VR protocol stay the same. The VR layer doesn't change, so iRacing needs no restart.
- Rollback: revert the PR.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
