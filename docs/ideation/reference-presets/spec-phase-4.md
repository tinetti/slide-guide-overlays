# Implementation Spec: Reference Presets - Phase 4: Whose corner is quickest

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

While the reference is the team optimum, every panel that shows the reference also shows whose corner it is: a strip along its bottom with a color for each driver, and the driver's short name in the box beside the panel. It needs no setting and no metric of its own.

Phase 3 already keeps the driver of every position in the team optimum (`lapSourceAt()`). The strip, the box and the wider window come from the gear metric (`docs/ideation/gear-metric/spec-phase-2.md`). This phase makes those two take a color and a text from somewhere else than a gear.

New here is that the box can appear without a change of the layout: when the preset is picked, or when the first clean team lap replaces a substitute.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The strip appears by itself on every panel with the reference, while the team optimum is shown** — rejected: a metric of its own in the palette, or only on the first such panel of a stack. John's choice.
- **The driver's name is in the box, shortened to three letters** — rejected: in the panel's title, or only inside the strip. It works like the gear's number.
- **Drivers are not blue and green next to each other** — rejected: the first mockup's colors. John finds those two hard to tell apart.
- **Team optimum only from cars like the user's** — rejected: any car everywhere.
- **An empty preset shows session optimum, then my best lap** — rejected: a flat panel. A substitute has no driver strip.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for names, colors and sections; `tests/sim-pc.sh smoke drivers` for the whole.

**Why this approach**: names, colors and sections are pure code; the simulated relay covers the rest.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `DriverStrip.h` | Pure code: short names and colors |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Gear.h`, `OverlaySlipAngleFrontRear.h` | Strip and box for any value with a color and a text; the driver history; when the box is there |
| `main.cpp` | Places the stacks again when the strip appears or goes |
| `tests/telemetry_tests.cpp` | Suite `drivers` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `drivers` (`ValidateSet`, the switch, `smoke_cases`) |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new file |
| `CLAUDE.md`, `README.md` | The strip and the smoke case |

## Implementation Details

### Names and colors (`DriverStrip.h`)

```cpp
// Every driver seen since the app started, in order. The user is always the first.
class DriverColors
{
public:
    int         id( const std::string& name );      // "" = the user
    unsigned    color( int id ) const;              // 0xRRGGBB
    std::string shortName( int id ) const;          // UTF-8, at most 3 characters
};
```

1. Colors: the user `4aa3ff` (blue), then `ffb02e` (orange), `ff5fc4` (pink), `ffffff` (white), `a866ff` (purple), `fff04a` (yellow). From the seventh driver on they repeat, without the user's.
2. The short name is the first three characters of the name in capitals: "Austin" gives AUS. If two drivers would get the same, the later one gets their first character and the first two of their last name. If that is taken too, both keep the same text and only the color tells them apart.
3. Cut by characters and not bytes. The user's name is `team_myName()`.
4. One object for the whole app, so a driver has the same color in every stack.

**Feedback loop**:

- **Playground**: a `test_driver_colors()`
- **Experiment**: one name; two that start alike; a name of one or two characters; accents and emoji; an empty name; eight drivers
- **Check command**: `tests/sim-pc.sh unit`

### The strip

**Pattern to follow**: the gear history, strips and box in `OverlaySlipAngleFrontRear.h`

1. For a metric with `who` = `reference` while the shown preset (not the chosen one) is `teamOptimum`, the trace also gets the id of `lapSourceAt( lap, pct ).driver` for each sample, -1 where the lap has no data. Keep ids and not source indexes: those change when a corner is replaced.
2. A curve that is on screen keeps the driver it was drawn from, also when a finished lap changes the optimum. What is shown is what the user was following at that spot.
3. One strip per panel, also with several reference metrics in it. It is as high as the foreground gear's strip and lies at the bottom, below any gear strips. Names go in the sections where they fit. There are no lines at the borders and no tint.
4. In the box, the short name is in the driver's color, below any gear numbers. It has to fit in the 48 pixels: about 22 pixels high at 100%.
5. Don't build a general strip system. Two callers with a color, a text and a history are enough.

### When the box is there

1. `getSideBox()` is also set for a stack with a reference metric while the shown preset is `teamOptimum`.
2. The main loop remembers whether that was so. When it changes, it calls `handleConfigChange()` once, after `laps_tick()`. That widens or narrows the window; the curves stay in place.
3. A change can come while the user drags a stack in Move & resize. Wait until the drag has ended, as with `applySavedPos()`.

**Feedback loop**:

- **Playground**: `Test-Drivers`, with `FakeRelay` laps as in phase 3
- **Experiment**: pick the preset before and after the first team lap; pick another one; a panel with gear and the reference; no reference panel at all
- **Check command**: `tests/sim-pc.sh smoke drivers`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Prints `suite drivers: ok` only if none of its checks failed |

**Key test cases**: the experiments above for names and colors, and:

- Sections by driver from an optimum with corners of three drivers
- A replaced corner doesn't change ids that are already in a history

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1`, `Test-Drivers` | The strip in the real app |

**Key scenarios**:

- With corners of the user and B, the strip has both colors in the right order, and the box has the color of the driver at the current spot
- With another preset, or a substitute, there is no strip and no box
- The first team lap makes the strip and box appear without a click; the curves keep their screen columns, and the saved placement is unchanged
- A panel with gear and the reference has the gear strips above the driver strip
- A panel without the reference has neither

### Manual Testing

- [ ] With a teammate's laps, John can tell at a glance whose corner he is in, on the monitor and in VR

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Box | The window changes size while driving | The first clean team lap | The box appears; the curves don't move | Accepted; it happens at most once or twice in a session |
| Box | Stacks are placed again every frame | The shown preset flips | Stutter | Only on a change, and the preset changes only at the finish line or by a click |
| Names | Two drivers look the same | Same short name and more than six drivers | Unclear whose corner it is | Accepted; the team has three |
| Strip | One color all the way | One driver is quickest everywhere, or no teammate has the new version | It says little | Correct; README explains it |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite drivers: ok'
tests/sim-pc.sh smoke drivers
tests/sim-pc.sh smoke gear reference lineup vrstacks
```
