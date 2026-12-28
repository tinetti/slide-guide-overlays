# Implementation Spec: Panel Layers - Phase 2, Window: palette, teammates and size

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

`mockup/metrics-palette.html` is the design John approved: build its left side into `ui/panel.html`. Open it in a browser before starting. Its colors, sizes, texts and drop behavior are the reference; its structure isn't, because it rebuilds everything with `innerHTML`, which the page must not do (names come from the network, and controls must keep the focus).

The page sends `dropMetric` and `setMate` from phase 1. It shows a drop at once, with a pure function of its own that follows the same table of cases as `Layout.cpp`.

The window becomes 960 x 1000, resizable, and remembers its size.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **1 to 3 foreground and 0 to 2 background metrics** — rejected: Exactly two layers of one graph each (the plan of 2026-12-27); 2 and 1; no limit. John's choice on 2026-12-28; a limit keeps the frame rate goal testable
- **Driver tabs above the palette** — rejected: A driver list on each metric, or a grid of all drivers and graphs. John's choice; stays small
- **Own color per metric, and the same graph for two drivers not together in front** — rejected: Allowing everything in other shades, or refusing pairs that look alike. John's choice
- **Teammate slots, set in one place** — rejected: A person per metric, as panels have today. John's choice; every panel follows when another teammate drives
- **Foreground row on the top half, background row on the bottom half** — rejected: One row with the word behind between them. John's choice after trying both
- **No Lined up choice** — rejected: A checkbox per panel or metric. John agreed; metrics that aren't lined up can't be compared
- **A resizable window that remembers its size** — rejected: A fixed size. John agreed; 960 x 1000 nearly fills a 1080p screen
- **The menu on each panel is part of the MVP** — rejected: Only dragging in the window. It is the only way without WebView2
- **Back slip as a fill only, 25%, slightly washed out** — rejected: Lines in the back, yellow and pink, gray lines, or a gray area. John's choice from mockups with his own laps
- **Front slip fill at 75%** — rejected: 0 to 50%, or the back drawn above the fill. John's choice (F6); his lap stands out more
- **The 75% fill applies to every slip panel** — rejected: Only panels with a back layer. The graph doesn't change when a back layer is switched on or off
- **A teammate in the background keeps the panel visible off track, as one in the foreground does** — rejected: Only the foreground decides. Otherwise a watched teammate disappears
- **The line-up check has its own result line and a case that must be apart** — rejected: Only the exit code of the existing lineup case. Critic blocker: that case passes today without a background or reference lap, and its proof used the Lined up switch, which goes
- **One smoke all run instead of a criterion per existing case** — rejected: Eleven separate runs. One build, and several cases change with the page anyway
- **The phases aren't released one by one** — rejected: Keeping the old controls complete until the new ones exist. The old lists would be rewritten twice

## Feedback Strategy

**Inner-loop command**: `bun test tests/panel-rules.test.js`

**Playground**: `ui/panel.html` in a normal browser, which shows sample state; then `tests/sim-pc.sh smoke palette`.

**Why this approach**: rules and layout can be tried on the Mac in seconds; only the real mouse and window need the Sim PC.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `WindowSize.h` | Pure function for the window's size |
| `tests/panel-rules.test.js` | Runs the page's drop function on `testdata/metric_drops.json` |

### Modified Files

| File Path | Changes |
| --- | --- |
| `ui/panel.html` | Palette, teammate lists, two rows per panel, borders, drop areas, colors, sample state |
| `ControlPanel.h`, `ControlPanel.cpp` | Size, resizing, remembering |
| `PanelMessages.h`, `PanelMessages.cpp` | Command `windowSize`; the page's part of the bridge goes (`graph`, `who`, `name` and `drivers` in the state) |
| `main.cpp` | Passes the saved size to `panel_start()` and saves new ones |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | `WindowSize.h` |
| `tests/telemetry_tests.cpp` | Suite `window-size`, the new command and state |
| `tests/smoke.ps1`, `tests/sim-pc.sh`, `tests/sim-pc.ps1` | Case `palette`; helpers and cases that read the old lists |

## Implementation Details

### Rules on the page

```js
// ---- Metric rules ----  (tests/panel-rules.test.js runs what is between these two lines)
// { state, result } after dropping a metric, as dropMetric() in Layout.cpp. No DOM.
function dropMetric(state, metric, from, at, panel) {}
// ---- End of metric rules ----
```

- The result names are those of the table. The texts for them are the ones in the try-out.
- `MAX_FRONT`, `MAX_BACK` and the limits it already has are inside the marked part.

**Feedback loop**:

- **Playground**: `tests/panel-rules.test.js` takes the marked part out of `ui/panel.html` and runs every case of the table
- **Experiment**: change one rule on the page and see its case fail
- **Check command**: `bun test tests/panel-rules.test.js`

### Palette and panels

**Pattern to follow**: `createPanel()`, `arrange()` and `startDrag()` in `ui/panel.html`

**Key decisions**:

- Order in the Panels tab: the existing status lines and Hide panels, the palette, the list (the only part that scrolls), "New panel somewhere else", the reference lap with both import buttons.
- Driver tabs: Me, Reference, Teammate 1, Teammate 2, with the person in parentheses. On a teammate tab the list of people (`state.people` and "Nobody yet") is at the right end of the line; someone who is in the other slot is disabled.
- A chip on a panel says "Slip Angle" or "Slip Angle (Austin)", with an × button. In the palette it doesn't repeat the driver.
- Whole panels are still dragged as today, from anywhere in a panel but its chips, buttons and drop spots, and moved with the arrows. The pointerdown of a chip must not start a panel drag.
- A metric drag uses pointer events with a fixed-position copy of the chip that ignores the pointer, and `elementFromPoint()` for the target. A whole half of a panel is the target, not only the dashed spot. The spots say what will happen or why not.
- Escape, blur and pointercancel cancel. The list scrolls near its edges, also with the mouse still. Nothing is rendered during a drag, as today.
- After a drop the page's own state shows at once, and the app's state is back after a second if it refused.
- Clicking a New panel area still sends `addPanel`.
- Plots: `LINES` in the colors of phase 1, background as in the try-out, drawn again only when the panel's metrics change. The slip sample becomes absolute with a fill, as in the overlay.
- Names only through `textContent`.
- The Lined up help text goes. Settings stays usable at the new size.

**Feedback loop**:

- **Playground**: the page in a browser with the sample state extended to several metrics, an empty slot and a long name
- **Experiment**: 560, 960 and 1400 pixels wide; 600 and 1000 high; five metrics with 32-character names; 4 stacks of 5 panels
- **Check command**: `bun test tests/panel-rules.test.js && tests/sim-pc.sh smoke palette`

### The window's size

```cpp
// WindowSize.h. All client sizes at 96 dpi. 0 = nothing saved.
struct WindowSize { int w, h; };
static const WindowSize PANEL_DEFAULT_SIZE = { 960, 1000 }, PANEL_MIN_SIZE = { 560, 600 };
// workW, workH: room for the client area on that screen, in its pixels
inline WindowSize panelClientSize( WindowSize saved, int workW, int workH, int dpi );   // in pixels
```

- `WS_THICKFRAME` in `STYLE`, without a maximize button. `WM_GETMINMAXINFO` gives the smallest size.
- `WM_EXITSIZEMOVE`, only if the size changed: queue `{"cmd":"windowSize","w":960,"h":1000}` at 96 dpi. The main thread saves `General.window_w` and `window_h` without `handleConfigChange()`. The window thread keeps its own copy, for `WM_DPICHANGED` and showing the window again.
- `panel_start( int savedW, int savedH )`.
- The command accepts whole numbers from 100 to 10000.

**Feedback loop**:

- **Playground**: `test_window_size()`, printing `suite window-size: ok`
- **Experiment**: nothing saved, larger than the screen, smaller than the smallest, 96, 144 and 192 dpi, a screen smaller than the smallest size
- **Check command**: `tests/sim-pc.sh unit`

## Testing Requirements

### Smoke Tests

| Case | Coverage |
| --- | --- |
| `palette` (new) | Criterion 5: palette to front, back, above, below and new; between rows and panels; back to the palette; a refused drop; Escape; scrolling; what the page announced; saved after a restart. Real mouse, so `[Win]` needs separate press, move and release |
| `choices` | Teammate lists instead of the old ones; prints `suite choices-teammates: ok` |
| `window` | Resizing with the mouse, closing and restarting; prints `suite window-size: ok` |
| `status`, `stacks`, `menu`, `move`, `settings` | `Get-Choices` and `Get-Drivers` read the chips and the teammate list; the page's size |

- The Sim PC's screen may be too low for 1000 pixels: compare with what fits, not with a fixed number.
- Each case must finish within 120 seconds.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Rules | Page and app disagree | A rule changed in one place | A drop jumps back after a second | One table for both |
| Drag | Stuck drag | The window loses focus, or the panel goes during a drag | The page doesn't update | Cancel on blur; ignore a panel that is gone |
| Drag | Wrong target | The copy of the chip under the pointer | Nothing can be dropped | `pointer-events: none` |
| Names | Markup from the network | A teammate's name with tags | Code in the page | `textContent` only |
| Size | Window outside the screen | A saved size from a larger screen | Can't reach the edge | Cut to the work area at each show |
| Size | Settings from the wrong thread | Saving in `wndProc` | A race | Only through the command queue |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke palette choices window status stacks menu move settings import
```
