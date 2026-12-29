# Implementation Spec: Grid lines and panel borders

**Contract**: ./contract.md
**Estimated Effort**: M

**Start condition**: the gear metric (PR #43) and the panel text size are both on `main`, with their smoke cases passing. Then merge `main` into `feat/grid-lines` and read `drawPanel()` again: names below marked (gear) or (text size) come from those branches and may have changed.

## Technical Approach

All drawing stays in `OverlaySlipAngleFrontRear.h`. Each panel draws its own background and border, and everything else inside a smaller area, so the existing drawing functions only get another origin, width and height. The five lines are one constant table in `Rows.h`, used for every panel.

The base class stops filling the stack's background through the existing `hasCustomBackground()`. No setting, message, layout field or shared memory field is added.

The look to match is `mockup/grid-options-4.html`, option 11. Its opacities are final:

| Part | Value |
|---|---|
| Lines | gray `(170, 170, 170)`, 1 pixel high, from side to side inside the border |
| 50% | opacity 0.65 |
| 25 and 75% | opacity 0.39 |
| 10 and 90% | opacity 0.195 |
| Border | `(235, 240, 245)`, opacity 0.9, 2 pixels wide, outer radius 8 |
| Background | `background_col`, default black 0.7, with the same rounded shape |

On an opaque black background the lines are 111, 66 and 33 of 255.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Lines at 10, 25, 50, 75 and 90%, fading outwards (option 11)** — rejected: quarters only, middle only, dotted, eighths, values at the edge, lines at 5/10/25% mirrored, equal brightness, 5 and 95%. John's choice from mockups.
- **The brightest line has 65% opacity** — rejected: 20, 35 and 50%. John's choice; fainter lines vanish in VR against a bright sky.
- **Border B1: 2 pixels, almost white, corners of 8 pixels, panels touch** — rejected: thin or gray outline, square corners, gaps of 4 or 6 pixels, corners of 14 pixels, the graph's color. John's choice from mockups.
- **The middle line shows in every panel, also where it isn't zero** — rejected: only where a graph is zero there. Part of option 11; every panel looks the same.
- **Build after both the gear metric and the panel text size are merged** — rejected: wait for gear only, or build on main now. All three change the same functions.
- **In VR the border and lines keep a fixed size: 2 pixels of the VR image, 0.8 mm** — rejected: let them scale with the panel. The text size work gives VR its own image with a fixed number of pixels per meter.
- **Curves, gear strip, tint and lines share one area inside the border; the percentages are of the graph's height above the gear strip** — rejected: inset only the curves. The strip would go under the border and not line up with the curves.
- **The frame of Move & resize gets the same corners of 8 pixels** — rejected: keep its `corner_radius` setting of 6. It would not match the panels' corners.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit` for the table and the area, `tests/sim-pc.sh smoke graphs` for the pixels

**Playground**: the unit tests, the smoke case with its simulated iRacing, and `ui/panel.html` opened in a normal browser for the previews

**Why this approach**: the numbers are pure code, and the smoke case already reads pixels of the real window.

## File Changes

### New Files

None.

### Modified Files

| File Path | Changes |
|---|---|
| `Rows.h` | The table of lines. Remove `graphHasCenter()`, which only `drawGuides()` and its unit test use |
| `StackLayout.h` | The area inside a panel's border |
| `OverlaySlipAngleFrontRear.h` | Background, border, inner area, new `drawGuides()`; remove the green band, `COLOR_TARGET_ZONE`, `COLOR_CENTERLINE` and the line between rows |
| `Overlay.cpp` | The frame of Move & resize uses a radius of 8; `corner_radius` is no longer read |
| `ui/panel.html` | The lines in `drawPlot()`; remove `NO_CENTER` |
| `tests/telemetry_tests.cpp` | Table and area |
| `tests/smoke.ps1` | New checks in `graphs` and `palette`; adapted checks elsewhere |
| `README.md`, `SLIP_ANGLE_FRONT_REAR.md`, `CLAUDE.md` | Lines and border instead of the green band; the retired keys |

### Deleted Files

None.

## Implementation Details

### Lines and area (pure code)

**Pattern to follow**: `graphScale()` in `Rows.h`, `stackRow()` in `StackLayout.h`

```cpp
// Rows.h: the lines behind the graphs of every panel. at: 0 (bottom) to 1 (top)
struct GuideLine { float at, opacity; };
static const GuideLine GUIDE_LINES[] = { { 0.1f, 0.195f }, { 0.25f, 0.39f }, { 0.5f, 0.65f }, { 0.75f, 0.39f }, { 0.9f, 0.195f } };

// StackLayout.h
static const int PANEL_BORDER = 2;
static const int PANEL_RADIUS = 8;
RowRect insidePanel( int width, int height );   // never smaller than 1 x 1
```

**Feedback loop**
- **Playground**: tests in `tests/telemetry_tests.cpp`, written first
- **Experiment**: the table is symmetric around 0.5 and rises towards it; `insidePanel()` for 800 x 120, for the lowest row at 25% zoom (7 pixels) and for 1 x 1
- **Check command**: `tests/sim-pc.sh unit`

### Panels

**Overview**: `drawPanel()` draws, in this order: background, lines, gear tint, metrics, gear strips, title and readout, border. The gear box stays outside.

**Key decisions**
- `hasCustomBackground()` returns true. `onUpdate()` then clears to transparent itself, once for each image it draws (text size: window and VR).
- Each panel fills a rounded rectangle with `background_col`. Two panels that touch leave their corners transparent.
- The origin moves by `PANEL_BORDER`, and all drawing gets the inner width and height. With gear, `rowWidth()` and the strip's position must be the inner ones, so the curves, the strip and the tint stay lined up. Check every use of `m_width`, `rowWidth()`, `sampleX()` and `gearX()`.
- Clip to the rounded inner shape with `PushLayer()` and a rounded geometry, not only the rectangle, or a curve at 0% pokes out of a corner. Keep the geometry and make a new one only when the size changes.
- A line's y uses the same mapping as `createValuePath()`: `0.5 * thickness + (1 - at) * (h - thickness)`, rounded to a whole pixel. `h` is the graph's height, above the gear strip. Draw it with `FillRectangle()`, so it is never blurred over two pixels.
- The menu button moves inside the border. `buttonRect()` is also used for clicks, so change only that function.
- The border is drawn last, with its center 1 pixel inside the edge. `drawButtons()` stays on top.
- The gear box is drawn as before, without a border.

**Implementation steps**
1. Extend the `graphs` smoke case and see it fail.
2. Custom background and border.
3. Inner area for curves, strips, tint, title and button.
4. New `drawGuides()`; remove the green band, its settings and the line between rows.
5. The radius of the Move & resize frame in `Overlay.cpp`.

**Feedback loop**
- **Playground**: the `graphs` smoke case
- **Experiment**: slip and speed panels in one stack; throttle at 0 and 1 with `only_changing_pedals` off; old `green_zone_col` and `show_target_zones: true` in the settings
- **Check command**: `tests/sim-pc.sh smoke graphs`

### Previews in the window

**Overview**: `drawPlot()` draws the five lines first, in every preview, instead of the middle line in some. The page's panels already have a rounded border, which stays as it is.

- A constant `GUIDES` with the same positions and opacities as `GUIDE_LINES`, and a comment in both places that names the other.
- y is `HEIGHT - 2 - (HEIGHT - 5) * at`, the mapping of `points()`. Give each path the class `guide`, `vector-effect: non-scaling-stroke` and the color `#aaaaaa`.

**Feedback loop**
- **Playground**: `ui/panel.html` in a normal browser, which shows sample state
- **Experiment**: a slip panel, a speed panel and one with background metrics
- **Check command**: `tests/sim-pc.sh smoke palette`

### Smoke checks that measure gray or edge pixels

Run these cases once before the change, so that a failure afterwards has one cause. Leave out known rows and columns; don't loosen a threshold. For each adapted check, make sure it still fails for what it was written for.

| Check | Problem | Change |
|---|---|---|
| `graphs`: green stripe | It is gone | Replace it with the new checks below |
| Text under the title is 0 or few pixels (`CountText`) | Counts the middle line and the side borders | Crop the border and leave out the line rows |
| `TextRight` / end of the title (`metrics`, `gear`) | Finds the right border | Crop the border |
| `metrics`: brightest pixel below 80 | Border 235, middle line 111 | Crop the border, leave out the line rows |
| `metrics`: steering in the background, `0x696A6B` with tolerance 18 | The middle line (111) matches, so it passes without a curve | Leave out the line rows |
| `gear`: newest gear in columns 397-399, tint in 399 | The border covers 398-399 | Read inside the border |

One helper that gives the inside of a row without the line rows should serve all of them.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
|---|---|
| `tests/telemetry_tests.cpp` | `GUIDE_LINES`: positions, symmetry, opacities. `insidePanel()`: normal, very low, 1 x 1 |

### Integration Tests

`graphs`, with an opaque black background:
- A slip panel and a speed panel have 111, 66 and 33 (within 6) at the five heights, in a column right of the title and away from curves
- No pixel in that column is green, with the old green band settings in the file
- The border is almost white in the middle of each side
- A curve at 0 and at 100% shows inside the border

`graphs`, with an opaque blue background:
- Where two panels meet, the outermost corner pixels aren't blue, and a pixel inside is

`palette`:
- The slip and the speed preview each have five `.guide` paths at the agreed heights

### Manual Testing

- [ ] John compares the running app with `mockup/grid-options-4.html`, option 11, and the previews with the panels
- [ ] John looks at a stack in the headset: the border and the 25, 50 and 75% lines can be seen
- [ ] Move & resize: the frame follows the panels' outer corners, and the selected stack is still marked in orange

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
|---|---|---|---|---|
| Panel | Nothing left inside the border | A row of 7 pixels at 25% zoom | Wrong geometry or a DirectX error, which ends the app | `insidePanel()` is at least 1 x 1; unit test |
| Panel | Old picture stays | `hasCustomBackground()` without a clear | Curves smear | Clear in `onUpdate()`, for each image |
| Panel | Clicks miss the button | Button drawn and tested at different places | The menu doesn't open | One function, `buttonRect()`; the `menu` smoke case |
| Panel | More GPU work | One layer for each panel and image | Lower frame rate in VR | Keep the geometry; compare the VR layer's own log lines with those from before |
| Gear | Strip and curves don't line up | Only one of them uses the inner width | Gears show at the wrong spot | Both use the inner area; the `gear` smoke case |
| Lines | 10 and 90% can't be seen in VR | Bright sky | Less to read | Accepted by John with option 11 |

## Validation Commands

```bash
tests/sim-pc.sh unit
tests/sim-pc.sh smoke graphs palette
tests/sim-pc.sh smoke all
bun test tests/panel-rules.test.js
! grep -nE 'green_zone|show_target_zones|TARGET_ZONE|centerline_col|COLOR_CENTERLINE' OverlaySlipAngleFrontRear.h
! grep -niE 'green (band|zone|stripe)' OverlaySlipAngleFrontRear.h SLIP_ANGLE_FRONT_REAR.md README.md CLAUDE.md
```

In `SLIP_ANGLE_FRONT_REAR.md`, list `green_zone_min_deg`, `green_zone_max_deg`, `green_zone_col`, `show_target_zones`, `centerline_col` and `corner_radius` with the settings that are ignored and can be deleted.
