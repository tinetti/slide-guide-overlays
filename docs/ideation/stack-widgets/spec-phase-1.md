# Implementation Spec: Stack Widgets - Phase 1: Strips outside the panels

**Contract**: ./contract.md
**Estimated Effort**: L

## Before you start

The gate "Reference Side is merged" must be open: all three phases of that project and the incident marks (#74) are on `main`, and this branch is rebased on it. Then:

1. Compare this spec with the code. Reference Side added a second strip at the top of a panel (`limitTopStrips()`, `SideDisplay.h`). It **stays untouched inside the panel** until phase 3.
2. The full smoke run on 1c672ad passed in 292 s (limit 300 s), so it needs no repeat. The new case `widgets` gets at most 20 s over all phases.

## Corrections after Reference Side (checked at 1c672ad)

These win over the rest of this spec.

- `belowCorners` is now `belowTops`. `stripsHeight()` is also used by `buttonRect()` and for `limitTopStrips()`, which now gets 0 for the corners. `drawPlot()` in the page has its own copy of that fit, which stays for Reference Side only.
- `isStrip()` is false for `referenceSide`. In this phase it counts as a curve, so a panel with only that and a gear strip stays a panel.
- All four lists must also be read in `onSample()`, `drawIncidents()`, `driversOf()` and the page's `showsPerson()`.
- The names and notes of strips stay in the panel's title.
- `prepareVrImage()`, `vrImageSize()` and `VrImageSettle` assume equal rows. `TextSize.h` and its tests change too.
- `convertOldLayout()` uses `p.front[0]`. Move strips out of `front` only after the teammates are resolved, or an old panel with only a gear reads past the end.
- Only 5 different strips exist, so a sixth in one place can't happen. No test for it.
- Suite `corner-display` (`test_corner_metric`) expects `cornerDelta` in front or back, and changes.
- Smoke: `choices` sets `gear` and `cornerDelta` as a panel's only metric, which becomes `Invalid`. `New-Stack`, `Get-Layout` and `Get-Choices` know only front and back. `corners` finds the corner strip in `.plot path`. `side` needs the path of Reference Side to stay in `.plot`. Run `choices` and `side` in the validation too.

**Runs on the Sim PC** take turns through the lock in `tests/sim-pc.sh`, so a run can wait a long time before it starts. Start each one in the background and wait for it to end; a foreground command is stopped after 10 minutes at most. Waiting isn't a failure. Never go around the lock, never stop another run, and leave `C:\Users\john\slide-guide-check` and `slide-guide-v2` alone. Use the PC only through `tests/sim-pc.sh`, and install nothing there. If a smoke run refuses to start because iRacing or an app is running, don't close it: report that as the reason for the failure. Another project's VR layer (`C:\Program Files\Slide Guide\vr-layer`) can be registered there. Leave it, but consider it if a VR case fails unexpectedly.

## Technical Approach

Today every panel of a stack is a row of the same height, and gear, corner delta and the drivers' strip take their height from inside it. After this phase a panel is a row plus the strips above and below it. The row keeps its height, so the curves get all of it, and the stack gets taller.

The geometry stops counting rows and works with two lengths instead: how far the window starts above the anchor row, and how high the whole stack is. Everything else (saved placement, zoom, VR) keeps the anchor rule: only the anchor row is saved, the rest is calculated.

Old layouts are converted **by the reader** (`readPanel()` / `readStacks()`), not by a separate step. That way panels in use, saved layouts and layout files all go through the same few lines, and reading twice changes nothing.

## Rules for every phase

- Work on branch `ideation/stack-widgets` in its worktree. Nothing is released until all three phases are done.
- Pure code goes in headers without `Overlay` or config, with unit tests written first (they must fail before the change).
- New source files go into `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Print the exact lines that the contract checks: `suite <name>: ok` and `ok: widgets <step>: ...`.
- Update `CLAUDE.md` and `README.md` in the phase that makes them wrong. Simple words, no marketing.
- Line numbers below are of `main` at 11ce40a. Look again before you edit.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Scrolling strips always belong to a panel; live widgets look the same everywhere** — rejected: A strip when attached and a value when floating, or strips or values everywhere. John's choice. A strip only makes sense lined up with curves
- **Strips are only outside the panel; old layouts are converted, corner delta above and gear below** — rejected: Inside and outside as a choice, or inside at the top or bottom. John's choice; one way to do it, and the curves get their height back
- **The stack gets taller by its strips and widgets** — rejected: Same height with lower graphs. John's choice
- **A stack is a list of panels and live widgets that share an abstraction** — rejected: Widgets as windows that stick to a panel's edge, only at a stack's outer edges. John's idea; then Undo, Export, zoom and VR work without code of their own
- **A floating live widget is a stack with one item** — rejected: Windows with their own sections in the config, as now. Follows from John's model and removes the second way to place things
- **Vertical only** — rejected: Sticking to the sides as well. John's choice; sides make the geometry much more complex
- **Placed in the window and the menu** — rejected: Snapping to an edge while dragging. John's choice
- **Live widgets belong to the layout** — rejected: One place for all layouts. John's choice. The current list and marker are copied into every saved layout
- **A live widget keeps its own size in a stack, centered; only the zoom applies there. It is resized while it floats** — rejected: Taking the panel's width, or a size setting for each. John chose its own size. Resizing while floating needs no new setting
- **Start after Reference Side is merged** — rejected: Stopping that project after phase 1. John's choice; he can use it sooner
- **Whether a live widget is on is whether it is in the layout; the switches in Settings go** — rejected: Keeping the switches next to the layout. Two switches for one thing would contradict each other. A removed widget comes back at its default place, or with Undo
- **The form of layout files goes up to 2** — rejected: Keeping 1. An older version would import the panels and leave out strips and widgets without a word
- **At most 4 stacks with panels, plus one for each floating live widget. Stacks with panels use VR slots 0 to 3; one with only live widgets uses the fixed slot of its first widget by slot number. Dropping a panel on a floating widget is refused while there are 4 stacks with panels. If a stack's last panel goes, its widgets stay** — rejected: One limit of 4 for all stacks. Critic (blocker): with 4 stacks, the list and both markers, the conversion would have lost widgets
- **No release until all phases are done. One conversion, from what is on main after Reference Side; layout form 2 means only the final form** — rejected: Releases between the phases, each with its own conversion. Critic: that would be three migrations through forms nobody needs
- **Reference Side stays as it is, inside the panel at the top, until phase 3** — rejected: Moving it outside as a strip in phase 1 first. Critic: that work would be thrown away in phase 3
- **The bell rings and flashes are logged once for the layout, whichever marker is in it** — rejected: Only the left marker rings, as now. Critic: with only the right marker, the bell would be silent
- **Clicks go through a corner marker only in a stack without panels** — rejected: Letting clicks through in every stack. Critic: this works per window, and panels need clicks for their menu
- **The new smoke case gets at most 20 s, with time saved by moving the list and marker steps out of the case corners** — rejected: Raising the limit of 300 s. Critic: a full run took up to 284 s, before Reference Side added a case
- **Corner time stays in the first release** — rejected: Leaving it for later, which would also save the ninth VR slot. John's choice; critic: it needed a reason of its own, which the problem now states

## Feedback Strategy

**Inner-loop command**: `bun test tests/panel-rules.test.js` for the rules (Mac, under a second); `tests/sim-pc.sh unit` for the geometry and the reader.

**Playground**: the unit tests; `ui/panel.html` opened in a browser, which shows sample state.

**Why this approach**: geometry, reader and rules are pure code. Only the drawing needs the real window.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `StackShape.h` | Pure: heights of strips and items, where each part of a stack is, and back from a window height to a row height |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Layout.h/.cpp` | `Panel::above` and `below`; reader, writer, `dropMetric()` with `StripAbove` and `StripBelow` |
| `Rows.h` | `isStrip( graph )`: `gear` and `cornerDelta` |
| `StackLayout.h` | `stackWindow()`, `stackRow()` and `stackVr()` take a `StackSpan` instead of `above` and `below` |
| `Overlay.h/.cpp` | `getStack()` returns a `StackSpan` for a row height; `configChanged()`, `placedByUser()`, `update()` |
| `OverlaySlipAngleFrontRear.h` | Drawing, mouse areas, box, menu |
| `PanelMessages.h/.cpp` | `at` = `stripAbove` / `stripBelow` in the command; `above` / `below` in the state |
| `main.cpp` | Only what the changed signatures need |
| `ui/panel.html` | Rules, drop areas, chips and preview of strips |
| `testdata/metric_drops.json`, `tests/panel-rules.test.js` | Cases for strips; the cases with `gear` or `cornerDelta` in front or back change |
| `tests/telemetry_tests.cpp`, `tests/telemetry-tests.vcxproj` | Suite `strip-place`; existing suites `gear-strip`, `layout`, `metrics`, `corner-size` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | New case `widgets`; expected window sizes in `gear`, `corners`, `drivers`, `stacks` |
| `CLAUDE.md`, `README.md` | Strips, geometry, how to add a strip |

## Implementation Details

### Model and reader

**Pattern to follow**: `readPanel()` in `Layout.cpp:73`

```cpp
struct Panel
{
    int                 id = 0;
    std::vector<Metric> front, back;     // curves only
    std::vector<Metric> above, below;    // strips only, top to bottom. No metric is twice in a panel.
};
static const size_t MAX_STRIPS = 5;      // on each side
```

- In JSON a panel gets `"above"` and `"below"`, in the same form as `"front"`. They are left out when empty, so layouts without strips keep their text.
- Reading `front` or `back`: a `cornerDelta` goes to `above`, a `gear` to `below`, front ones before back ones. A strip in `above` or `below` that isn't valid, isn't a strip or is there already is left out. So is a curve in them.
- **A panel that had only strips** has no curves left. Its strips go to the panel above it in the stack, as `below`; for the first panel, to the next one, as `above`. Duplicates are dropped. If it was first, `top++`, as in `removePanel()`. If the stack has no other panel, the panel stays and gets `{ "slip", "me" }`.
- `convertOldLayout()` goes through the same code.
- `layoutToJson()` after reading must give a text that reads to the same layout (`hasUnsaved()` depends on it).

**Feedback loop**:
- **Playground**: suite `strip-place`, next to the suite `gear-strip`
- **Experiment**: gear in front, gear in front and two behind, corner delta behind, a panel with only a gear as the first, middle, last and only one of a stack, each read twice
- **Check command**: `tests/sim-pc.sh unit`

### Rules for dropping

**Pattern to follow**: `dropMetric()` in `Layout.cpp:480` and its copy at `ui/panel.html:487`

| Drop | Result |
| --- | --- |
| Strip at `stripAbove` / `stripBelow` of a panel | `Done`: outermost on that side. From the other side or another panel it moves |
| The same strip is already on that side | `AlreadyHere` |
| The side has 5 strips | `Full` |
| Curve at `stripAbove` / `stripBelow` | `Invalid` |
| Strip at `front`, `back`, `above`, `below` or `new` | `Invalid`: it needs a panel to belong to |
| Removing a panel's last curve while it has strips | The panel goes, with its strips. `LastMetric` if it is the only one |

No new result is needed. `REFUSED` in the page gets a better text where a strip is dropped in the middle: "Gear goes above or below a panel".

### Geometry (`StackShape.h`, `StackLayout.h`)

```cpp
struct StackSpan { int before, height; };    // from the top of the window to the anchor row, and of the whole window

struct ItemShape { int above, body, below; };                            // pixels; body is the row
std::vector<ItemShape> stackShape( const Stack&, int rowH, int cornerSize, const std::vector<bool>& drivers );
StackSpan stackSpan( const std::vector<ItemShape>&, int top, int rowH );
int       rowHeightFor( int windowH, /* total height for a row height */ const std::function<int( int )>& total, int minHeight );

RowRect     stackWindow( RowRect row, StackSpan s );                     // { x, y - before, w, height }
VrPlacement stackVr( const VrPlacement& row, float rowPxW, float rowPxH, StackSpan s );
```

- Strip heights are whole pixels, by the rules of today from the row's inner height: `gearStripHeight( h, back )`, `cornerStripHeight( h, size )`. The first gear of a panel (from the top down) has the full height with digits, the others are thin ones. The drivers' strip has the full height and is always the lowest.
- The anchor is item number `-top`. Its **body** starts at `row.y`, so a strip added above it moves the items above, not the graph. If `-top` is outside the list, each missing item counts as one row, as today.
- `stackVr()`: height = row height in meters x `s.height / rowPxH`. The center moves up by `( before + rowPxH / 2 - s.height / 2 )` pixels, converted the same way. With equal rows this gives exactly today's numbers; keep today's test cases for that.
- **Two shapes**: the window's is calculated from the row as shown, VR's from the saved row (`m_savedRow`), so the zoom on screen never changes VR. `drawPanel()` gets its places from the shape in use, scaled to the image for VR. Nothing may calculate `i * rowH` any more: `windowRowHeight()`, `drawnRowHeight()`, `buttonRect()`, `buttonAt()`, `drawButtons()`, `onUpdate()`.
- Resizing: the height of a strip depends on the row's, with a limit, so the way back is a search. The total never falls when the row grows; bisect over whole pixels and take the largest row that fits.
- `freeSpot()` / `overlapsStack()` use the size 100% and no drivers. They only look for an empty place.

**Feedback loop**:
- **Playground**: suite `strip-place`
- **Experiment**: 1 to 5 panels, strips on none, one and all, `top` from -6 to 2, row heights 32, 120, 143, 144 and 400, corner size 100 and 300, zoom 25, 100 and 200, pitch and yaw. The anchor body must be in the same place for all of them, and window -> row -> window must give the same window
- **Check command**: `tests/sim-pc.sh unit`

### Drawing (`OverlaySlipAngleFrontRear.h`)

**Pattern to follow**: `drawPanel()` (685), `drawGearStrip()` (1026), `drawCornerStrip()` (1134), `drawDriverStrip()` (1118)

1. A strip is drawn outside the border, at the x of the area inside it and with the same `m_innerWidth`, so that `gearX()` lines up with the curves. Behind it is the panel's solid background, over the panel's whole width.
2. Curves, guides, incidents, title and readout get the whole inside. `belowCorners` and `stripsHeight()` go, except for what Reference Side still needs.
3. The tint for two different gears stays behind the curves: between the first gear strip and the second, wherever they are. `gearDifferencesOf()` no longer needs `back`.
4. The line at a change of the first gear fades **inside the panel**, from the edge where the strip is: up from the bottom, or down from the top.
5. The side box is as high as the whole item, strips included. Its order is that of the strips.
6. `drawIncidents()` ends at the panel's edge.
7. Traces keep their keys (`traceKey()`), so curves and strips survive a move from one side to the other. `onConfigChanged()` must look through all four lists. So must `hasGear()`, `hasDrivers()` and `canEnableWhileNotDriving()`: a teammate's gear alone also counts there.

### Page and menu

- Each panel gets two drop areas, above and below its frame, with `data-at="stripAbove"` and `"stripBelow"`. They show while a strip is dragged. The areas for curves show "no" then, by `showDropAreas()`.
- Chips of strips are in two small lanes above and below the plot, with the same remove button. `drawPlot()` draws the curves at the full height, and the strips in SVGs of their own above and below.
- `renderPanel()`'s key gets `above` and `below`.
- The panel's menu gets "Above the graph" and "Below the graph", each with the strips of all drivers, built with `dropEntry()` like the other choices.

### Smoke case `widgets`

Steps of this phase: `above`, `below`, `drivers`, `height`, and the first halves of `menu` and `convert`. Print the `ok:` line of a step only once, when all it promises is checked; `menu` and `convert` are finished in phase 2.

- `height`: read the window's height with and without strips. The body of the panel must be the same, and a pixel of a full-throttle curve must be at the same distance from the panel's edges.
- `convert`: `Set-Layout` with a gear in front and a corner delta behind.

## Testing Requirements

**Key test cases** (suite `strip-place`):
- Everything in the two experiments above
- A window resized by one pixel at a time never jumps back or loses the anchor row
- Strips at 25% zoom, where they are at their smallest height
- VR height for a row whose height is pinned (`vr_height` > 0) and one that follows the row

### Manual Testing

- [ ] Drag gear from below to above and back in the page, and see curves and gears line up on the monitor

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Geometry | The stack creeps with each save | Rounding between window and row | Panels wander off | Save only the anchor row; test window -> row -> window |
| Geometry | The stack jumps when the drivers' strip appears | The team optimum becomes the reference | Panels below move | Accepted: like the box today. The anchor row stays |
| Reader | An old layout loses a gear | A panel with only a gear | Data loss | Strips go to the neighbor; a test for each position |
| Reader | "Unsaved" changes after every start | Text differs after reading | Needless Undo steps | Read-write-read test |
| Drawing | Strip and curves are a pixel apart | Another width than `m_innerWidth` | Wrong comparison | Draw both with `gearX()` |
| Page | A drop jumps back | Only one `dropMetric()` changed | Confusing | Shared cases in `metric_drops.json` |
| VR | Image over 4096 pixels | 5 panels with strips | Less sharp | `prepareVrImage()` limits it already |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke widgets gear corners drivers stacks zoom vrstacks menu palette graphs metrics
```
