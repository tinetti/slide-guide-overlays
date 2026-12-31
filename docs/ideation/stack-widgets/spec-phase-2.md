# Implementation Spec: Stack Widgets - Phase 2: Live widgets in stacks

**Contract**: ./contract.md
**Estimated Effort**: XL

## Technical Approach

A stack becomes a list of items. An item is a graph panel or a live widget, and both extend one base class for drawing. The corner list and the two corner markers stop being overlays of their own and become items. A floating widget is a stack with that one item, so moving, Undo, layouts, files and VR need no code of their own for widgets.

First change the model and its operations, all pure. Then split the drawing in `OverlaySlipAngleFrontRear.h` into the stack (window, placement, VR, box, mouse) and its parts. Do that split as a commit of its own that changes nothing visible, and run the existing smoke cases before going on. Then move the list and marker over.

The class `OverlaySlipAngleFrontRear`, its section in the config and its static functions for settings keep their names, because old settings depend on the section.

## Corrections after Reference Side (checked at 1c672ad)

These win over the rest of this spec.

- The minimum height of a widget depends on its kind, because Reference Side is 24 high in phase 3. `MIN_ROW_HEIGHT` stays for panels. It is also used in `Layout.cpp`, `StackLayout.h`, `Zoom.h` and `Overlay.cpp`.
- `GraphPart` also takes `drawSideStrip()`, `m_side`, `m_sideNote` and `sideNote()`. Check the split with the cases `side` and `drivers` too, also in the validation.
- The step "marker between corners" of the case `corners` failed at times. Phase 1 fixed the test: it goes on with 1 s between flashes, because with 2 s two flashes were at exactly the same place. Keep that when the marker's steps move.
- From the review of phase 1, still to do: (1) a smoke check that with a strip and `zoom_screen` at 25 or 200 the VR slot's height and position don't change; (2) `insideShape()` holds one geometry for each target, and panels of one stack can differ by a pixel in VR, so it makes a new one in each frame: keep one for each panel or height; (3) the comments at the top of `CornerDisplay.h` and `Gear.h` still say that the strip is inside the panel.

**The smoke limit** of 300 s is John's decision. Don't raise it, don't set `SMOKE_LIMIT` for a full run, and don't remove checks from other cases to save time, except where this spec moves them. Phase 1 took 291 s. If a full run is over the limit, say so in the summary with the time of each case. That is not a pass.

**Runs on the Sim PC** take turns through the lock in `tests/sim-pc.sh`, so a run can wait a long time before it starts. Start each one in the background and wait for it to end; a foreground command is stopped after 10 minutes at most. Waiting isn't a failure. Never go around the lock, never stop another run, and leave `C:\Users\john\slide-guide-check` and `slide-guide-v2` alone. Use the PC only through `tests/sim-pc.sh`, and install nothing there. If a smoke run refuses to start because iRacing or an app is running, don't close it: report that as the reason for the failure. Another project's VR layer (`C:\Program Files\Slide Guide\vr-layer`) can be registered there. Leave it, but consider it if a VR case fails unexpectedly.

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

**Inner-loop command**: `tests/sim-pc.sh unit`; `bun test tests/panel-rules.test.js` for the page's rules.

**Playground**: the unit tests; `ui/panel.html` in a browser; the smoke case `widgets`.

**Why this approach**: the risky parts (operations, limits, conversion) are pure code.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `StackPart.h` | Base class for what a stack shows, and what it draws with |
| `GraphPart.h` | A graph panel: histories, curves, strips, title. Moved out of `OverlaySlipAngleFrontRear.h` |
| `CornerListPart.h` | The corner list, from `OverlayCornerList.h` |
| `CornerMarkerPart.h` | One side of the corner marker, from `OverlayCornerMarker.h` |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Layout.h/.cpp` | Items, widgets, limits, `placeWidget()`, reader and writer |
| `Layouts.h/.cpp` | Conversion of the old sections into all layouts (pure part) |
| `LayoutFile.cpp` | Writes number 2, reads 1 and 2 |
| `StackShape.h`, `StackLayout.h` | Items with a height of their own |
| `VrShared.h` | `vrSlotOf( widget )`; no change to the mapping yet |
| `Overlay.h/.cpp` | Resize of a stack without panels; `isClickThrough()` asked again after a change |
| `OverlaySlipAngleFrontRear.h` | Only the stack; owns the parts |
| `PanelMessages.h/.cpp` | Command `placeWidget`; widgets in the state; toggles `CornerList` and `CornerMarker` go |
| `main.cpp` | `syncStacks()`, `selectable()`, `handleConfigChange()`, `loadLayouts()`, restart message, bell; the three `new OverlayCorner...` go |
| `ui/panel.html` | Palette of live widgets, their rows in stacks, no switches for list and marker in Settings |
| `tests/*`, `iron.vcxproj*`, `CLAUDE.md`, `README.md` | As in the rules |

### Deleted Files

| File Path | Reason |
| --- | --- |
| `OverlayCornerList.h`, `OverlayCornerMarker.h` | Now `CornerListPart.h` and `CornerMarkerPart.h` |

## Implementation Details

### Model

```cpp
struct Panel            // an item of a stack
{
    int         id = 0;                  // unique in the layout, for panels and widgets together
    std::string widget;                  // empty = a graph panel, else an id from WIDGETS
    int         w = 0, h = 0;            // of a widget, in pixels at 100%
    std::vector<Metric> front, back, above, below;    // of a graph panel
    bool isWidget() const { return !widget.empty(); }
};

struct WidgetKind { const char* id; const char* name; int w, h; float vrWidth; };
// "cornerList" 320 x 260, "cornerMarkerLeft" and "cornerMarkerRight" 220 x 220. In phase 3 "referenceSide" and "cornerTime".

bool placeWidget( Layout& l, const std::string& widget, DropAt at, int next, const FloatPlaces& places );
```

- In JSON a widget is an entry of `"panels"`: `{"id":7,"widget":"cornerList","w":320,"h":260}`. Older versions skip it, because it has no metrics. Unknown widgets and a second one of the same kind are left out; `w` and `h` are limited to `MIN_ROW_HEIGHT` to 16384.
- `placeWidget()` adds a widget, or moves the one that is there, to above or below an item, or (`NewStack`) into a stack of its own. Removing is `removePanel()`.
- `movePanel()`, `placePanel()`, `splitPanel()` and `removePanel()` take any item's id. `splitPanel()` of a widget is floating it.
- `dropMetric()` treats a widget's id as no panel: `Invalid`. Above, below and their strips are only for graph panels.

**Limits**

| What | Limit |
| --- | --- |
| Stacks with a graph panel | 4 (`MAX_STACKS`) |
| Stacks with only widgets | No limit of their own: each kind of widget is there once |
| Graph panels in a stack | 5 (`MAX_PANELS`); widgets don't count |
| Graph panels in a layout | At least 1, whatever widgets there are |

Dropping a panel on a stack with only widgets makes it one with panels, so it is refused with `TooManyStacks` when there are 4 already. If a stack's last panel goes, its widgets stay as a stack without panels. `orStartLayout()` adds the slip angle panel when there is no **panel**, not when there is no stack.

### Sizes and places

- In a stack with panels, `row.w` is the width of the panels and `row.h` their height, as before. A widget keeps its `w` and `h`, times the zoom, centered. If it is wider than the panels, it is drawn smaller, in its own shape, until it fits.
- In a stack without panels, the zoom, text size and `show_text` don't apply, as for list and marker today. `row.w` is the width of the widest widget and `row.h` the height of the anchor item. `settleRow()` makes that so after every operation.
- Resizing a stack without panels scales the `w` and `h` of all its items by the same factors as the window. With one widget that is simply its size. In a stack with panels, a drag never changes a widget's size.
- VR: pixels become meters with the row's own ratio (`vr.widthM / row.w`, and `vr.heightM / row.h` when it is pinned). A widget that leaves a stack with panels keeps its size in meters.
- Where a floating widget appears first: the default places of today (`getDefaultPlacement()` of list and marker). When it leaves a stack: the same default place. Undo brings the old one back.

### Parts

```cpp
struct Canvas       // for one drawing, for the window or for VR
{
    ID2D1RenderTarget* target; ID2D1Factory2* d2d; IDWriteFactory* dwrite; ID2D1SolidColorBrush* brush;
    float textPx;       // as m_textPx
    bool vr, edit;      // edit: Move & resize
};

class StackPart
{
public:
    virtual ~StackPart() {}
    virtual void configChanged( const Panel& item, const Layout& layout ) = 0;
    virtual void sample( const StackClock& clock, bool edit ) = 0;            // once in each update
    virtual void draw( const Canvas& c, const PartRect& r ) = 0;              // only draws
    virtual void deviceLost() {}
    virtual bool showsWithoutDriving( const Layout& ) const { return false; }
};
```

- The stack keeps its parts by item id, so a part keeps its histories when it moves in its stack.
- `StackClock` has the number of new samples (`m_newSamples`), which is per stack, so that all curves of a stack stay in step.
- The opacity is one layer around everything the stack draws, as now. Parts don't apply it again.
- `drawOutline()` moves from `Overlay` to a function that takes a `Canvas`.
- A widget reads its data from what is global already: `corners_board()`, `laps_reference()`, `localRowData()`. It must not need anything from the graph parts.

**Feedback loop**:
- **Playground**: the smoke cases `graphs`, `gear` and `corners` on the commit that only splits the class
- **Experiment**: the same screens before and after the split
- **Check command**: `tests/sim-pc.sh smoke graphs gear corners metrics lineup`

### Overlays, slots and the mouse

- `syncStacks()`: a stack with panels gets the lowest free slot of 0 to 3 and keeps it. One without panels gets the fixed slot of its widget with the lowest slot number. If a stack changes from one kind to the other, or that widget leaves, its overlay is deleted and made again, which hides the old slot first.
- `selectable()`: all stacks in the order of the layout. Nothing else is left.
- Enabling: a stack without panels shows while driving and in Move & resize, one with panels as before. `Hide panels` and the switches for monitors and VR apply to all.
- `isClickThrough()`: only for a stack without panels whose items are all corner markers. It can change while the window exists, so `updateOnMonitors()` must also take the style away again.
- The restart message names every floating widget whose slot isn't there (`VrPublisher::hasSlot()`), not only list and marker.

### Bell and log

The timer for flashes that rings and logs belongs to the app, not to a marker: one `MarkerTimer` in the main loop, run after `corners_tick()` whenever at least one marker is in the layout and is showing. Both markers draw from its result. Today's rules stay: nothing rings while markers are hidden, and the log lines keep their text.

### Conversion

A one-time step in `loadLayouts()`, after the reader and before anything is saved, with its logic as a pure function in `Layouts.cpp`:

1. If `CornerList.enabled` is `true`, add a floating `cornerList` with the section's place, size and VR placement to the panels in use and to **every** saved layout that has none. The same with `CornerMarker.enabled` for both markers, with the places of `CornerMarkerLeft` and `CornerMarkerRight`.
2. Set both switches to `false` and save. After that the sections are never read again, so the step can't run twice.
3. Log one line: `layout: converted the corner list and marker`.

A widget that was off isn't added, and its old place is forgotten.

### Layout files

`LAYOUT_FILE_VERSION` becomes 2, and 1 is still read. The reader of phase 1 converts strips. `centerStacks()` already moves whole stacks. A file with only widgets has no panel and is refused with the existing message.

### Page and menu

- The palette gets a row "Live widgets" with a chip for each. One that is in the layout is marked. It is dragged like a panel: to a line between items, or to "New stack", where the text is "Floating". Reuse `dropTarget()` with the drag's own id of 0 for a new one.
- In a stack a widget is a lower row with its name, up, down and remove. No plot, no lanes.
- `placed()` and `withStacks()` get the limits above: `canAddStack` counts only stacks with panels, and a stack without panels takes a panel only if `canAddStack`.
- The panel's menu gets "Live widgets", with for each: "Above this panel", "Below this panel", "Floating" and "Off". What is true now is checked.
- `placeWidget` with `"at":"new"` turns Move & resize on, like the others.
- Settings loses the two switches. The rules for corners, flashes and bell stay.

### Smoke case `widgets`

Steps of this phase: `between`, `float`, `contents` (list and markers), `drag`, `menu`, `zoom`, `layouts`, `undo`, `convert`, `vr`, `bell`. Take the matching steps for list and marker out of `corners`, so the total doesn't grow. The rest of `corners` places them with `Set-Layout`.

## Testing Requirements

| Suite | Coverage |
| --- | --- |
| `stack-items` | Every operation with panels and widgets mixed; the limits; places and sizes; a widget wider than the panels; resize; reading and writing; `vrSlotOf()` |
| `widget-convert` | Off and on, all combinations of list and marker; 20 saved layouts; 4 stacks with list and both markers; settings that already have the widget; running it twice |
| `widget-file` | Export and import with widgets and strips; a file of form 1 with strips inside panels; form 3 refused; only widgets refused |

### Manual Testing

- [ ] In the headset: float the corner list, stick it between two panels, and float it again
- [ ] With clicks in iRacing below a floating marker

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Conversion | Widgets are missing | 4 stacks, list and both markers | Data loss | Separate limits; a test |
| Conversion | Runs again after the user removed the list | The switch stays `true` | The list comes back | The switch is set to `false` in the same save |
| Split | Curves start again | Parts made new on each change | History lost | Parts are kept by id; `metrics` and `stacks` check it |
| Slots | Two stacks in one slot | A stack changes its kind | Flicker in VR | Delete first, then make; test in `vrstacks` |
| Marker | Takes clicks while floating | Style not set again | iRacing can't be clicked there | `corners` checks click-through |
| Bell | Rings twice, or not at all | Two markers, or only the right one | Distracting | One timer; step `bell` |
| Undo | A drag becomes many steps | `keepLayout()` in the window procedure | Undo is useless | Only from the main loop, as now |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke widgets corners stacks graphs gear metrics lineup menu palette move zoom vrstacks layouts layoutfile settings toggles
```
