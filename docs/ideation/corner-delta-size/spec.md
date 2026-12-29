# Implementation Spec: Corner Delta Size

**Contract**: ./contract.md
**Estimated Effort**: S

## Technical Approach

The corner delta strip at the top of a panel gets a size of its own: `General.corner_delta_size`, whole percents from 100 to 300, default 100, for monitors, VR and the preview in the window. Its height and the size of its text are pure functions in `CornerDisplay.h`. The setting takes the same way as the opacities: page, command, `main.cpp`, config, `onConfigChanged()`. What is below the strip already takes its place from `cornerH` in `drawPanel()`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Text shrinks in a corner that is too narrow, but not below its size at 100%** — rejected: one text size everywhere. John's choice; a higher strip would show fewer times.
- **One slider for monitors and VR** — rejected: two. John's choice.
- **Percent of today's height, 100% by default** — rejected: percent of the panel's height, or pixels. Nobody's panels change with the update.
- **The slider starts at 100%** — rejected: 50%. Under 9 pixels all text disappears.
- **Only the 14% of the row and the 20 pixels scale, not the smallest height of 4 pixels** — rejected: scaling the finished height with an extra limit of half the row.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests for the pure functions and the command; `ui/panel.html` in a browser for the slider and preview; `tests/sim-pc.sh smoke corners` for the overlay.

**Why this approach**: only the drawing needs the real window.

## File Changes

### New Files

None.

### Modified Files

| File Path | Changes |
| --- | --- |
| `CornerDisplay.h` | Limits, `limitCornerSize()`, `cornerStripHeight()`, `cornerTextPx()` |
| `OverlaySlipAngleFrontRear.h` | `readCornerSize()` / `writeCornerSize()`, `m_cornerSize`, height and text of the strip |
| `PanelMessages.h` | Command `CornerSize`, state `cornerSize` |
| `PanelMessages.cpp` | Parse the command, write the state |
| `main.cpp` | State and command |
| `ui/panel.html` | Slider with number field, preview, redraw key, sample state |
| `tests/telemetry_tests.cpp` | Suite `corner-size` |
| `tests/smoke.ps1` | Assertions in the `corners` case |
| `CLAUDE.md` | Corner delta, the window's settings |
| `README.md` | The setting |

### Deleted Files

None.

## Implementation Details

### Height and text size

**Pattern to follow**: `gearStripHeight()` in `Gear.h`, `limitTextSize()` in `TextSize.h`

```cpp
static const int MIN_CORNER_SIZE = 100, MAX_CORNER_SIZE = 300, DEFAULT_CORNER_SIZE = 100;   // percent
int   limitCornerSize( double percent );
float cornerStripHeight( float rowHeight, int percent );    // max(4, min(round(20 s), round(0.14 h s)))
// full: font size that suits the strip, least: at 100%, width: of the text at `full`. 0 = doesn't fit
float cornerTextPx( float full, float least, float width, float room );
```

**Key decisions**:

- At 100% the height equals `gearStripHeight( h, false )` for every row, and the text is drawn exactly as before.
- A strip under 9 pixels at 100% never had text. When a larger one has it, `least` is the size for 9 pixels, not for a height that couldn't show any.
- A shrunken size is rounded down to whole pixels, so the text of the corner in progress grows in steps instead of shimmering.
- `number + time` is tried first, down to `least`; then the number alone by the same rule.
- `drawStripText()` for gears and drivers keeps its behavior.

**Feedback loop**:

- **Playground**: suite `corner-size`
- **Experiment**: rows of 8, 26, 116, 143 and 400 pixels at 100, 200 and 300%; text that fits exactly, one pixel too wide, and too wide at `least`; settings of -1e300, 99.4, 149.6 and 1e300
- **Check command**: `tests/sim-pc.sh unit`

### Setting, command and page

**Pattern to follow**: `gearTint` in all files; the command is `{"cmd":"cornerSize","value":150}`

- The control has the id `cornerSize`, joins the two lists of sliders and the list for Enter in `panel.html`, and has the label "Size of the corner delta, %", after the gear mismatch.
- The preview's strip gets its own height, `FRONT_STRIP * size / 100`. The gear strip keeps `FRONT_STRIP`. The size must be in the redraw key of the plot.

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser, with sample state
- **Experiment**: 100, 150 and 300 with a gear in the same panel; values of 99, 301 and an empty field
- **Check command**: `bun test tests/panel-rules.test.js`, then the browser

### Smoke assertions

In `corners`, where the third corner is driven and the strip reads `green red gray`: assertions whose texts start with `corner size saved:`, `strip:`, `text:`, `gears:`, `preview:` and `back:`. The panel is 120 pixels high, so the strip is 16 pixels at 100% and round(116 * 0.42) = 49 at 300%. No new laps.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `corner-size`, printed as `suite corner-size: ok` only if none of its tests failed |
| `tests/smoke.ps1` | `corners` |

### Manual Testing

- [ ] John drives a few laps at the size he likes, on the monitor and in VR

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Height | No room for the curves | 300% with gears and drivers in a low row | Curves are a line | `graphH` already has a smallest height |
| Text | Size 0 or below | Corner narrower than its margin | DirectWrite refuses | `cornerTextPx()` returns 0 and nothing is drawn |
| Setting | Bad value | config.json edited by hand | Huge strip | `limitCornerSize()` |
| Preview | Doesn't follow | Size missing in the redraw key | Slider seems broken | Smoke assertion |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke corners

# Last, on the final code: the full run, saved for the contract's check
f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ':!docs' ':!*.md' | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"
mkdir -p x64 && tests/sim-pc.sh smoke all > "$f" 2>&1; tail -3 "$f"
```

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
