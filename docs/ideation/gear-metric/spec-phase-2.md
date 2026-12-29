# Implementation Spec: Gear Metric - Phase 2: Gear strip, box and window

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

`gear` becomes a graph like the others, so the palette, the menu, layouts and all four drivers work through the existing code. Two things are new: how it is drawn, and a window that is wider than its panels.

The strip is drawn from a history of whole numbers. Each gear metric takes a band at the bottom of the panel, and the curves get the height that is left.

The box is outside the panels. The saved row stays what it is: the window is calculated as before, then widened by the box. On the way back, after a drag, the box is removed first. The same happens in VR. The box has a fixed width that changes only with the zoom, so removing it is exact.

Build it for gear only. The driver strip of the reference presets plan can generalize it later.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The number is in a box outside the panel** — rejected: a free column in the whole stack, or a box on top of the curves. John's choice; the curves keep their size, and the wider window is acceptable.
- **Each gear in a panel has its own strip and number** — rejected: several strips with one number, or one gear per panel. The gears can be compared directly.
- **A second gear in a panel goes to the background, with a thin strip without digits and a smaller number, both below the first one's; a panel holds at most three gears** — rejected: allow the same metric twice in the foreground. The existing rules stay as they are.
- **Digits only in the foreground gear's strip, where they fit** — rejected: digits in every strip, or in none. The digit says which gear it is, and for the gear behind John finds the colors enough.
- **The strip has its own space and the curves in that panel move up** — rejected: draw it over the curves. Slip angle, throttle and brake have their zero at the bottom.
- **A neutral shorter than half a second is drawn as the gear before it; laps and packets keep the real value** — rejected: draw every neutral. Each shift would leave a sliver in the strip and flicker in the box.
- **The box goes to the left of the panel if it doesn't fit on the screen on the right** — rejected: let it leave the screen, or move the stack. A stack at the right edge would never show its gear.
- **The box scales with zoom and never counts in the saved size** — rejected: a box of fixed size. Zoom calculates the saved row from the window's size.
- **One color, brighter for lower gears** — rejected: a color per gear (green and blue were too hard to tell apart), black and white (too distracting), quiet grays, digits without a fill, muted colors, steps, and only the differences. John chose it from mockups.
- **A thin line at each change of the foreground gear, which fades out about halfway up the panel** — rejected: a line of full height, no mark, a dark gap, a line in the strip only, a short tick, and arrows. John chose it from mockups.
- **Where the gears differ, the panel is tinted behind the curves: white where the background gear is lower, pink where it is higher; its number in the box gets the same color** — rejected: the reference strip only where it differs, a strip that changes color, a line between the strips, a tag with the digit, and only the box. John chose it from mockups.
- **The tint is white and pink, with 20% strength** — rejected: amber and pink, yellow and pink, white and purple, white and red, pink for both; 28%, 40% and 55%. John chose it from mockups.
- **Differences shorter than 0.3 seconds don't count** — rejected: show every difference. Shifting a moment earlier or later isn't another choice of gear.
- **No setting for the colors** (out of scope) — fixed colors with digits are enough.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for sections and geometry; `ui/panel.html` in a normal browser for the editor; `tests/sim-pc.sh smoke gear` for the overlay.

**Why this approach**: the rules that can go wrong quietly are pure code, and the page can be tried without a build.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Gear.h` | Pure code: sections, colors, texts, strip heights |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `gear` in `GRAPHS`; no center line |
| `StackLayout.h` | The window and VR panel with a box, and back |
| `Overlay.h`, `Overlay.cpp` | `getSideBox()`; both directions of the calculation; VR; the default background |
| `OverlaySlipAngleFrontRear.h` | Gear history, strips, box, and the panels' own width and left edge |
| `ui/panel.html` | `GRAPHS`, sample gears, the strip in the editor, the chip |
| `testdata/metric_drops.json` | Cases with gear |
| `tests/telemetry_tests.cpp` | Suite `gear-strip` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `gear` (`ValidateSet`, the switch, `smoke_cases`); gear in `FakeSim` and `FakeRelay`; width in `VrSlot` |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | `Gear.h` |
| `CLAUDE.md`, `README.md` | The metric, the box, the smoke case |

## Implementation Details

### Sections and colors (`Gear.h`)

**Pattern to follow**: `gapAreas()` in `Rows.h`

```cpp
struct GearSection { int from, to; int gear; };     // samples, both included
static const int SHORT_NEUTRAL = SAMPLES_PER_SECOND / 2;

// Oldest first, without the samples that have no known gear
std::vector<GearSection> gearSections( const std::vector<int>& gears );
unsigned    gearColor( int gear );      // 0xRRGGBB
std::string gearText( int gear );       // "R", "N", "1"...
float       gearStripHeight( float rowHeight, bool back );

struct GearDifference { int from, to; bool higher; };   // samples, both included; whether the background gear is the higher one
static const int SHORT_DIFFERENCE = 18;                 // samples, 0.3 s
std::vector<GearDifference> gearDifferences( const std::vector<int>& front, const std::vector<int>& back );
```

1. Join equal neighbors. A neutral section shorter than `SHORT_NEUTRAL` gets the gear of the section right before it, then join again. With nothing or an unknown gear before it, it stays neutral.
2. The box shows the gear of the last section if that reaches the newest sample, so strip and box always agree. A neutral that lasts turns into N after half a second, for its whole length.
3. Colors: one blue, brighter for lower gears: 1 `769ecb`, 2 `5586be`, 3 `3f6fa6`, 4 `325985`, 5 `264364`, 6 `192d43`, 7 `142334`, 8 `0f1b29`, higher ones like 8. N and R are gray `8a93a0`.
4. Strip height: 14% of the row, 4 to 20 pixels; in the background 5%, 2 to 8 pixels.

5. `gearDifferences()` compares what the strips show, so after rule 1. It counts only where both gears are known and at least 1. A stretch ends where the gears are equal, or where lower becomes higher. Stretches shorter than `SHORT_DIFFERENCE` are left out, except one at the oldest sample, which may have started earlier.
6. A panel compares its foreground gear with the first gear in its background, whoever they are for. A third gear isn't compared.

**Feedback loop**:

- **Playground**: a `test_gear_sections()` with short lists
- **Experiment**: 3-N-4 with 29 and 30 samples of N; N at the start and at the end; unknown in the middle; all the same; empty; gears 9 and 15; differences of 17 and 18 samples, at both ends, lower directly to higher, and beside N, R and unknown
- **Check command**: `tests/sim-pc.sh unit`

### The box in the geometry

**Pattern to follow**: `stackWindow()`, `stackRow()` and `stackVr()`

```cpp
struct SideBox { int width = 0; bool left = false; };   // width in pixels as shown

RowRect     addBox( RowRect window, SideBox box );
RowRect     removeBox( RowRect window, SideBox box );
bool        boxOnLeft( RowRect window, int width, int screenLeft, int screenRight );
VrPlacement addBoxVr( const VrPlacement& panel, float rowPxW, SideBox box );    // after stackVr()
```

1. `Overlay::getSideBox()` is 0 by default. A stack with gear in any panel, front or back, returns `zoomLength( 48, zoom )`. Like `getStack()`, it reads the config, because it is called before `onConfigChanged()`.
2. `configChanged()`: zoom, then `stackWindow()`, then choose the side, then `addBox()`. The screen is the monitor that holds most of the window without the box. On the left only if it doesn't fit on the right and does fit on the left.
3. `placedByUser()`: `removeBox()` before `stackRow()` and `unzoomRow()`. During a drag the side stays the same; `applySavedPos()` calls `configChanged()` afterwards, which may change it without moving the curves.
4. The smallest window width is the smallest row plus the box, so resizing can't make the row negative.
5. VR: the width grows by `box / rowPxW` of the panel's width, and the center moves by half of that along the panel's right direction, `(cos yaw, 0, -sin yaw)`, or the other way for a box on the left. This matches `placementOrientation()` in `xr_layer/layer.cpp`. `rowPxW` is the row's width as shown, because the picture has those pixels. The height is already set at that point; don't let it follow the wider picture.
6. The VR layer itself doesn't change: it shows whatever size is published.
7. A stack directly to the right can be covered by the box. That is accepted: the user moves it.

**Feedback loop**:

- **Playground**: `test_layout_geometry()`
- **Experiment**: zoom 25, 100 and 200; left and right; 1 and 5 rows; yaw and pitch of 0, 30 and -90 degrees. In VR, compare the positions of the four corners of the row before and after
- **Check command**: `tests/sim-pc.sh unit`

### Drawing

**Pattern to follow**: `slip` in `sampleMetric()` and `drawMetric()`

1. Replace `m_width` in all panel code by the panels' own width (`m_width` minus the box) and add their left edge to the transform in `drawPanel()`, to the lines between panels, and to `buttonRect()` and `buttonAt()`. Search for every `m_width`; one that is left shifts the curves.
2. `Trace` gets `std::vector<int> gears`, resized and restarted with the others. New samples repeat the newest gear: `addSamples()` would average.
3. `drawPanel()` adds up the strips' heights and passes the height that is left to `drawGuides()` and `drawMetric()`. Strips from the top down: front, then back in order, so the last one touches the bottom of the panel.
4. A section is a filled rectangle from its first sample's x to the next section's. In the foreground strip, a digit goes at the left end of a section, or at the panel's left edge for one that started earlier, if the strip is at least 9 pixels high and the section is wider than the digit plus 4 pixels. Digits are white. Background strips never have digits. Between two strips is a dark line, 1 pixel high. At each change of the foreground gear, a white line 1 pixel wide goes through the strip with opacity 0.6. Above the strip it goes on for 40% of the row's height, over the curves, and fades from opacity 0.45 to 0: a linear gradient brush, made once per panel height and not per line. Background gears have no lines. `mockup/gear.html` shows it.
5. The box: only beside panels with gear, on `COLOR_TEXT_BACKGROUND`, the front number white, the background ones white with opacity 0.55. The front one is about half the row's height, the background ones about a quarter, in the same order as the strips: the front one on top. Without a known gear it shows "-". The number of the compared background gear is fully white `ffffff` or pink `ff5fc4` while a difference reaches the newest sample, so 0.3 s after it starts.
6. The tint: for each difference a rectangle from the panel's top to the strips, white or pink with opacity 0.2. Draw it after `drawGuides()` and before the metrics, so the curves stay on top. VR blends in linear light, where the green zone could not be seen at 0.1, so check 0.2 in the headset.
7. The area beside panels without gear stays fully transparent. `Overlay::update()` fills the whole window with the background today: limit that to the panels, without the box. The frame and the resize corner of Move & resize still go around the whole window.
8. Reasons in the title: a teammate who is live but sends no gear gives "needs the new version"; a known position of the reference lap without gear gives "no gear in this lap".
9. The menu button moves up by the height of the panel's strips, for drawing and for clicks (`buttonRect()`), but never above the panel's top. `Open-Menu` in `smoke.ps1` clicks at its old place, which stays right for panels without gear.

**Feedback loop**:

- **Playground**: the app with a scratch config and `FakeSim`, through `Test-Gear`
- **Experiment**: rows of 30, 120 and 400 pixels; gear alone in a panel; three gears; box on each side
- **Check command**: `tests/sim-pc.sh smoke gear`

### The page

1. Add `["gear", "Gear"]` to `GRAPHS`, at the end as in `Rows.h`, and `gear` to `NO_CENTER`.
2. A sample gear that follows the sample speed, 2 to 6. `drawPlot()` draws its sections as rectangles at the bottom, with the same colors, and scales the curves into the height that is left. The editor doesn't show the box.
3. The chip shows the colors of gears 1, 3 and 5. The editor's plot also has the fading lines and the tint.
4. No change to the drop rules: gear clashes only with gear, which both copies already do. Add cases to `testdata/metric_drops.json`: gear beside slip in front, a second gear that goes to the back, and a refusal when the back is full.

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser
- **Experiment**: gear alone, with inputs, and twice in one panel
- **Check command**: `bun test tests/panel-rules.test.js`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Prints `suite gear-strip: ok` only if none of its checks failed |

**Key test cases**: the experiments above for sections and geometry, and:

- `removeBox( addBox() )` followed by `unzoomRow()` gives exactly the saved row at every zoom from 25 to 200
- A resize by 10 pixels with a box saves the same row as without one

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1`, `Test-Gear` | The metric in the real app |

`FakeSim` publishes `Gear`: by default 3, and in this case by position, with a 0.2 s neutral at each shift. `FakeRelay` sends another gear per driver. `VrSlot` also reads the width.

**Key scenarios**:

- Gear added once from the palette and once from a panel's menu; the editor's plot has the gear colors
- The strip has the expected colors in the expected order, without neutral's gray; the box has the newest one
- A gear change of the user has the fading line above the strip, and one of B doesn't
- Where B is in another gear, the panel is tinted in the right color and the number has it too; where both are in the same gear, it isn't, and B's shift 0.1 s later gives no tint
- A second gear, of B, has its own strip and number, both below the user's
- The menu button of a panel with gear is above the strips and opens the menu
- The reference lap shows its gear, and one from an `SGL1` file, written by the test to the laps folder, shows its reason
- A teammate without gear shows its reason
- Adding gear to one of two panels: the window grows by exactly the box, the left edge stays, the marked stretch is in the same screen columns in both panels, the other panel's curves are unchanged, and `Get-SavedRect` is unchanged
- The published VR width grows by the same share, and the center moves
- A stack at the right edge of the screen gets its box on the left
- Removing gear brings back the old window

A case may take 120 s in `tests/sim-pc.ps1`. If this one takes over 90 s, split it into `gear` and `gearbox`, and update the command in `contract-data.json`. The Sim PC may draw at only 32 frames/s over Remote Desktop, so no check may depend on the frame rate.

### Manual Testing

- [ ] John drives a few laps with slip angle, his own gear and the reference lap's gear in one panel, and can read the gear and tell the strip's gears apart, on the monitor and in VR
- [ ] The tint is visible in VR, white and pink, also on the green zone
- [ ] The curves don't move or change size in VR when gear is added or removed

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Geometry | The saved width grows with every resize | Box not removed before saving | Panels creep wider | The round-trip unit test and `Get-SavedRect` |
| Geometry | Window jumps when it is dropped | The box changes sides near an edge | Looks like a jump, but the curves stay | Accepted |
| VR | Curves get narrower | The wider picture in the old width | Wrong size in the headset | `VrSlot` width check |
| Drawing | Panels no longer line up | One `m_width` left in panel code | Curves at the wrong spot | The column check in `Test-Gear` |
| Strip | Too many tiny sections | 120 s shown in a narrow panel | Colors only, no digits | Digits only where they fit |
| Tint | Most of the panel is tinted | A teammate in a car with other gearing | It says little | Accepted; the user can remove the second gear |
| Box | Covers the next stack | Another stack directly beside it | Part of it is hidden | Accepted; README says to move it |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite gear-strip: ok'
tests/sim-pc.sh smoke gear
tests/sim-pc.sh smoke palette choices graphs stacks lineup reference import metrics menu move zoom layouts layoutfile vrstacks
grep -q '"gear"' testdata/metric_drops.json && bun test tests/panel-rules.test.js
```

## Rollout Considerations

- Ask Austin and Pauly to update; until then their gear is missing and the title says so.
- **Rollback plan**: publish a newer version without it. Older versions leave gear out of a layout and ignore it in packets.
