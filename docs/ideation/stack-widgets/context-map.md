# Context Map: stack-widgets

**Phase**: 2 (Live widgets in stacks)
**Gates**: 5/5 ready
**Verdict**: GO

Explored at ec48b10. `origin/main` as last fetched (2d38692) is already in this branch. Phase 1 is done (6eca862). Nothing was built or run on the Sim PC; only `bun test tests/panel-rules.test.js` ran on the Mac (112 pass before any change). The sections for phase 1 are kept at the end; their line numbers are from before phase 1.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names the files and the change in each. A few more files need small changes, and a few small decisions are open: see "Files the spec's table leaves out" and "Gaps to decide" |
| Pattern familiarity | ready | Read in full: `Layout.h/.cpp`, `Layouts.h/.cpp`, `LayoutFile.h/.cpp`, `StackShape.h`, `StackLayout.h`, `Zoom.h`, `TextSize.h`, `VrShared.h`, `Overlay.h/.cpp`, `OverlayCornerList.h`, `OverlayCornerMarker.h`, `main.cpp`. Read in part: `OverlaySlipAngleFrontRear.h` (to 920 and the members), `PanelMessages.*`, `ui/panel.html`, `CornerDisplay.h`, the smoke cases `corners`, `side`, `widgets` |
| Dependency awareness | ready | Users of the overlay classes, layout operations, `MIN_ROW_HEIGHT`, the two sections, the state's `overlays` and the page's `panelsOf()` were found by search, see Dependencies |
| Edge case coverage | ready | Listed under "Edge cases" and "Traps found in the code" |
| Test strategy | ready | `bun test`, `tests/sim-pc.sh build`, `unit` (suites `stack-items`, `widget-convert`, `widget-file`), and the smoke cases of the spec plus `side` and `drivers` |

Gates of phase 1: 5/5 ready, GO.

## Key Patterns

- `Layout.cpp:144` `readStacks()` - ids, limits and row limits for both readers. It stops at `MAX_STACKS` stacks (151) and `MAX_PANELS` entries (164), so both must count graph panels only. `read` (171) decides about each entry.
- `Layout.cpp:110` `settleStrips()` - runs after the reader and in `convertOldLayout()` (289).
- `Layout.cpp:417-530` - operations: `addStack`, `orStartLayout` (442), `addPanel`, `movePanel`, `placePanel` (474), `splitPanel` (504), `removePanel` (516, `top++` if the first item goes). All return false and change nothing when impossible.
- `Layout.cpp:554` `dropMetric()` - works on a copy; its twin is `ui/panel.html:502`, between the `Metric rules` comments (470 to 573), with `panelsOf()` and `withStacks()` (489-497).
- `Layouts.cpp:141` `settleLayouts()` - decides by `inUse.stacks.empty()`; `keepChange()` 233; `fileText()` 119 compares what a file would hold.
- `LayoutFile.cpp:8` `LAYOUT_FILE_VERSION`; 68-71 judges the number; 79 "This layout has no panels that can be shown" is the message for a file with only widgets.
- `StackShape.h:52` `stackShape()`, 73 `stackSpan()` (a missing anchor item counts as a row), 91 `stackWindow( const Stack& )` for finding a free spot.
- `Overlay.cpp:283` `configChanged()`, 351 `updateOnMonitors()`, 369 `update()`, 473 `drawOutline()`, 483 `prepareVrImage()`, 525 `setWindowPosAndSize()`, 564 `placedByUser()`.
- `OverlaySlipAngleFrontRear.h` - stays in the stack: config statics 65-188, `canEnableWhileNotDriving` 191, button and menu 206-415, `getStack` 421, `getPartCount` 433, `getSideBox` 473, placement 482-501, `onUpdate` 690, `drawButtons` 720. Goes to `GraphPart`: colors 504-533, `Trace` 580, `resizeHistory` 618, `movedFrom` 678, `drawPanel` 748, `insideShape` 849, `sideNote` 873, `sampleMetric` 886, and from 1011 to the end all drawing (`drawSideStrip` 1274, `drawTitle` 1491, `drawReadout` 1593). `onConfigChanged` 535 and `onSample` 653 are divided.
- `OverlayCornerList.h` - default place 37, `onSample` 57, `drawTable` 98, `logRows` 186. `OverlayCornerMarker.h` - settings 29-60, default place 71, `onSample` 99 (timer, number, log, bell), drawing 137-245.
- `main.cpp` - `changeLayout` 173, `isLayoutCommand` 211, `loadLayouts` 260, `syncStacks` 381, `selectable` 422, `handleConfigChange` 451, `buildPanelState` 561 (overlays 569-571, restart flags 592-593, marker settings 594-597), `new OverlayCorner...` 704-706, `openPanels` 769, ticks 804-810, `"new"` selects `stacks.back()` 938-942.
- `PanelMessages.cpp` - `getDropAt` 52, `toggle` 110-117, `placePanel` 262 (model for `placeWidget`), stacks in the state 514-533, `canAddStack` 646.
- `ui/panel.html` - `showsPerson` 770, `createStack` 883, `endPanel` 905, `createPanel` 920, `renderPanel` 995, `renderStacks` 1011, `renderPalette` 1029, `placed` 1117, `dropTarget` 1130, `startDrag`/`beginDrag` 1154-1168, `areaTarget` 1191, `showDropAreas` 1199, `endDrag` 1251, switches 412-413 and 1581-1584 and 1625-1626, sample state 1750.

## Dependencies

- `OverlayCornerList`, `OverlayCornerMarker` - used only by `main.cpp` (41-42, 570-571, 592-597, 704-706). The static readers of the marker (`readAtBrake`, `readFlashMs`, `readBell`, `readBellVolume`) must live on. Both headers are in `iron.vcxproj:198-199` and `iron.vcxproj.filters:60-61`, not in the tests' project. Comments name them: `CornerDisplay.h:3-5,110,270`, `Corners.h:41`.
- `Panel::front` - code that takes it as never empty: `splitPanel()` (`Layout.cpp:511`), `convertOldLayout()` (guarded), `drawTitle()`. A widget has none.
- `Stack::panels` - `StackShape.h`, `Layout.cpp`, `PanelMessages.cpp:518`, `OverlaySlipAngleFrontRear.h` (196, 233, 260, 355-358, 436, 458, 479, 553, 665, 696-706, 725), tests, smoke `New-Stack`/`Get-Layout`.
- `MIN_ROW_HEIGHT` - `Layout.cpp:180-181`, `Zoom.h:33,41,51`, `StackLayout.h:25`, `OverlaySlipAngleFrontRear.h:1654`; `minShownRow()` through `Overlay::minRowHeight()` (`Overlay.cpp:528-529,690,697`).
- `Overlay::getStack()` / `m_stack` - `Overlay.cpp:292,299,397,573,690`, `OverlaySlipAngleFrontRear.h:421,703`.
- `stacks.size() < MAX_STACKS` - also in the menu (`OverlaySlipAngleFrontRear.h:381`) and the state (`PanelMessages.cpp:646`); `panels.size() < MAX_PANELS` in 355 and 530. `only` in the menu (358) and in the page (`panelsOf(s).length === 1`, 1017) must count graph panels.
- `static_assert( MAX_STACKS <= VR_SHARED_STACK_SLOTS )` in `syncStacks()` stays true for stacks with panels.
- `SavedLayout`/`Layouts` - `main.cpp` and `PanelMessages.cpp`; files and Undo get widgets for free once `layoutToJson()` and the reader know them.
- Sections `CornerList`, `CornerMarker`, `CornerMarkerLeft`, `CornerMarkerRight` - keys `enabled`, `window_pos_x/y`, `window_size_x/y`, `vr_pos_x/y/z`, `vr_yaw`, `vr_pitch`, `vr_width`, `vr_height` (`Overlay.cpp:599-617`). Any may be missing: then the default place counts.
- The layer (`xr_layer/`) needs no change in this phase.

### Files the spec's table leaves out

- `Zoom.h` (minimum height by kind), `CornerDisplay.h`, `Gear.h`, `Corners.h` (comments; two of them are open review points of phase 1)
- `testdata/metric_drops.json` and `tests/panel-rules.test.js`, if the table gets cases with widgets. Its test calculates `canAdd` as `panels.length < 5` and `canAddStack` as `after.length < 4` (lines 31-32), and `withStrips` gives every panel `above` and `below`
- Unit tests that change: `toggle` for `CornerList`/`CornerMarker` is accepted at 318 and 10135 and must now be refused; `"slide_guide_layout":2` counts as newer at 7216, now 3 does; 7184 expects number 1 in an exported file

## Conventions

As in phase 1 (below). In addition:

- **Commands**: comment with an example in `PanelMessages.h:144-199`, a builder `...Json()` for the menu, and `isLayoutCommand()` in `main.cpp`, so that `keepLayout()`, save and `handleConfigChange()` follow
- **Settings**: read with `g_cfg.getValue()` when a missing key must not be written; `getBool()` and the like insert the default
- **Log lines are read by the smoke tests**: keep `corner list: ...`, `marker: ...`, `bell: ...`, `reference side: ...`, `VR slot n: ...` exactly
- **Suites**: a block in `main()` of the tests ends in `printf( "suite <name>: ok\n" )` (see 10652)

## Traps found in the code

1. **Conversion before `settleLayouts()` can lose panels.** `settleLayouts()` asks whether `inUse.stacks` is empty (`Layouts.cpp:143-151`). If a widget was added to a layout in use without panels, it is no longer empty and overwrites the open saved layout. Convert after `settleLayouts()`, both `inUse` and all saved ones, in the same way: ids come from the largest one, so both copies stay equal. Test: usable saved layout, no `Layout.stacks`, list on.
2. **Then it has to be saved.** `loadLayouts()` deliberately saves nothing and doesn't write a start layout (275). After a conversion write the layout, the saved ones and both switches, then `g_cfg.save()`. It also runs for `loadSettings` (`main.cpp:972-976`).
3. **`settleStrips()` would delete widgets**: they have no curve. The neighbor that gets strips must be the nearest graph panel, and a stack with only widgets must not get a slip angle.
4. **`convertOldLayout()`** reads entries without `front`/`back` as old panels (239-244) and would drop a widget. Read widgets before `read` is called.
5. **`placePanel()` ignores the result of `removePanel()`** (495, "possible, because there is another stack"). With the new rule the only graph panel of the layout can't be removed, so moving it to a floating widget would insert it twice. Take it out without that check. Test it: one stack with one panel, and a floating list.
6. **`splitPanel()`** uses `panel.front[0]`: undefined for a widget. It also refuses a stack's only item, which is right for a widget that floats already.
7. **The height of a stack now depends on more than the row's height.** A widget that is wider than the panels is drawn smaller, so its height depends on the row's width; and its size follows the zoom, not the row's height, because a drag must not change it. `m_stack` is a function of `rowH` only, is made in `configChanged()`, and serves the window (with zoom), VR (`m_savedRow.h`, without zoom, 397) and drawing (703). Give it width and zoom too, and use the current width while a drag resizes the window.
8. **`rowHeightFor()`** needs a total that grows with the row's height. In a stack without panels the items scale with it; in one with panels widgets are a constant part. Both work, but `over` starts at the window's height, and the least height must be the one of the kind.
9. **Resizing a stack without panels** comes as many `WM_SIZE` messages. Scale `w` and `h` from the sizes at `configChanged()` (as `m_placedRow` does for the row), not from the last step, or rounding adds up. `writePlacement()` writes only `row` and `vr` today.
10. **`WS_EX_LAYERED` is set only when the window is created** (`Overlay.cpp:145-149`), and `updateOnMonitors()` adds `WS_EX_TRANSPARENT` only while `isClickThrough()`, but never removes it when that changes. Handle both. The simplest is to make the overlay new when the answer changes, as for a change of slot.
11. **`syncStacks()` must delete all overlays that change their kind or slot before it makes new ones**, also across stacks. Reset `g_selected` when it is deleted (391).
12. **Include cycle**: list and marker include `OverlaySlipAngleFrontRear.h` for `readOpacity()`/`readBorder()`, and that header will include the parts. Put the readers that parts need in a small header of their own and keep the class's static functions as wrappers, because their names must stay.
13. **`"at":"new"`** selects `stacks.back()` (`main.cpp:940`), so a new floating widget must be the last stack.
14. **Log once**: `sideNote()` is logged per stack today through `m_sideNote`, and the case `side` counts these lines. With one part for each panel only one may log. The list logs per overlay, and there is one list, so that is fine.
15. **`movedFrom()`** remembers the last position and returns NAN when asked twice for the same time. Call it once per stack and update and pass the result on, or keep the state in each part.
16. **The page breaks on items without `front`**: `dropMetric()` copies `[...p.front]` (504), and `showsPerson()` (771), `renderPanel()`, `dropNote()` and `panelsOf()` read them. `placed()` takes new stack ids from all stacks and must also handle a widget from the palette, which has no id yet.
17. **`endPanel()`** (905) gives the first or last item of a stack to "New panel above/below" and to metric drops there. If that is a widget, `dropMetric()` answers `Invalid`. See "Gaps to decide".
18. **`only`, `canAdd` and `canAddStack` are calculated in four places**: `Layout.cpp`, `PanelMessages.cpp`, the menu and the page. Use one helper in C++ that counts graph panels and one in the page.
19. **`addStack()`** looks for a free column in VR by all stacks (427-435), so floating widgets now take columns too. Existing tests expect exact places for layouts without widgets.

## Edge cases

- Stack without panels after its last panel goes: `row` gets the widget's size, but it has to stay centered in `x`, its size in VR stays in meters, and the zoom stops counting
- The anchor item of a stack without panels goes: `top` then points to no item, and `row.h` is "the height of the anchor item". `settleRow()` has to take another item as anchor and move `row.y` and the place in VR by exactly the distance
- Four stacks with panels plus list and both markers floating, in use and in all of 20 saved layouts
- A widget is there twice in a file, unknown, without `w`/`h`, or with limits exceeded; an id used by a panel and a widget
- Saved layout or file with only widgets: `orStartLayout()` adds a panel for the one in use; the file is refused. `layoutsFromJson()` checks only for empty stacks, so decide it the same way there, or the panels in use and the open layout differ after each start
- Sections with only `enabled`, without any place; list on and marker off, and the other way round; a widget that is in the layout already
- Two widgets in one floating stack, one leaves: the slot changes from 4 to 5, for example
- Undo of a step that changed a stack's kind; opening a layout with other widgets; duplicate layouts with equal ids
- Move & resize without driving: sample rows, and marker with corner 1 on the left
- A stack with panels that shows while only teammates drive (`canEnableWhileNotDriving`): its widgets then have no driving data
- Monitors off and only VR; an older mapping with four slots; 30 Hz mode
- Marker timer: starts over when no marker shows, on pit road and when not driving; only the right marker in the layout; both in different stacks, one of them with panels

## Gaps to decide (small)

- **Metric dropped above or below a widget**: the spec says `Invalid` for a widget's id, and `TooManyStacks` for "dropping a panel on a stack with only widgets". The second can only be `placePanel()` (which returns false), or the page's text. Suggestion: `dropMetric()` stays `Invalid`; `endPanel()` takes the outermost graph panel, and stacks without panels have no New panel areas.
- **Limit when a stack's only panel moves to a floating widget** while there are 4 stacks with panels: the number stays 4 afterwards. The spec's text refuses it. Follow it, the same in C++ and in the page, and log the decision.
- **Text size of the list inside a stack with panels**: `drawTable()` uses `m_textPx` for its least size. The spec says only the zoom applies to a widget. Suggestion: give parts the size at 100% times the zoom, not the text setting.
- **The command**: suggestion `{"cmd":"placeWidget","widget":"cornerList","at":"above","next":4}`, `"below"` or `"new"`, like `placePanel`. "Off" in the menu is `removePanel` with the widget's id.
- **Restart message**: the element `listNote` and its text are read by `corners` (4426-4442). Keep the wording for list and marker.

## Tests that must change

- Smoke `corners` (4144-4446): it uses the switches `cornerList` and `cornerMarker`, `state.overlays`, the sections in config.json, and default places. Move to `widgets`: showing and hiding, list contents and bars, moving and resizing, bell, click-through, sample. Keep in `corners`: rules, strips, flashes, numbers and the old mapping of 4096 bytes (4422), unless moved for `vr`. The step `restart` belongs to phase 3
- Keep 1 s between flashes (4352-4354)
- `New-Stack` (1840) and `Get-Layout` (1873) need a way to write a widget; other cases must not change
- Smoke `widgets` (4527): its last parts already check the first halves of the menu and the conversion with other texts. Print `ok: widgets menu:` and `ok: widgets convert:` only now
- `settings`, `toggles`, `layouts`, `layoutfile`: check for the removed switches and for the number 1 in files
- From the review of phase 1: a strip with `zoom_screen` 25 or 200 must not change height and position of the VR slot; one geometry for each panel or height in `insideShape()` (849)

## Risks

- **Time limit of the full smoke run**: 291 s of 300 s after phase 1. Steps have to move, not be added. Don't raise the limit.
- **The split touches most of a 1700-line header with no unit tests.** Do it as its own commit without a visible change and run `graphs gear corners metrics lineup side drivers` on it before going on.
- **Data loss in the conversion** is the worst failure: see traps 1 to 5. Write the unit tests for them first.
- **Same rules in two languages**: `Layout.cpp`, the page and the menu.
- **`Overlay` keeps code that only list and marker used** (default places, placement by section). Remove what is left without a user, but not in the commit that splits the class.
- **Sim PC**: runs wait for the lock. Start them in the background, never go around it.
- **Decision log**: no contradictions with the code were found.

## Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit        # suites stack-items, widget-convert, widget-file: ok
tests/sim-pc.sh smoke graphs gear corners metrics lineup side drivers      # after the split
tests/sim-pc.sh smoke widgets corners stacks graphs gear metrics lineup menu palette move zoom vrstacks layouts layoutfile settings toggles side drivers
```

---

# Phase 1 (Strips outside the panels), kept

Explored at 96425cb, 5/5 gates ready, GO. Line numbers here are from before phase 1.

## Phase 1: Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and the change in each. The "Corrections after Reference Side" are right |
| Pattern familiarity | ready | Read `Layout.h/.cpp`, `StackLayout.h`, `Gear.h`, `SideDisplay.h`, `TextSize.h`, `Zoom.h`, `Overlay.h/.cpp`, `OverlaySlipAngleFrontRear.h`, the page's rules, preview and drop code, and the matching tests |
| Dependency awareness | ready | All users of `stackWindow/stackRow/stackVr/getStack`, `Panel::front/back`, the strip heights and `vrImageSize/VrImageSettle` were found by search |
| Edge case coverage | ready | Listed below |
| Test strategy | ready | `bun test`, `build`, `unit` with `strip-place`, `smoke` with the cases of the spec plus `choices` and `side` |

## Phase 1: Key Patterns

- `readPanel()` reads `front`, then `back`; leaves out what is invalid; `promote()` if the front is empty.
- `readStacks( v, read )` is shared by `layoutFromJson()` and `convertOldLayout()`. It sets `top` only after the panel loop.
- `removePanel()`: `top++` if the first panel goes, also for one with only strips.
- `dropMetric()` works on a copy `now`. The page's copy may not use anything outside the `Metric rules` comments, because the test evaluates only that part.
- `stackVr()` returns the placement untouched if the span is exactly the row, so `heightM` stays 0 there.
- `Overlay::configChanged()`: placement, `getStack()`, zooms, `zoomRow`, `stackWindow`, `getSideBox()`, `addBox`, `setWindowPosAndSize`, and last `onConfigChanged()`.
- `gearStripHeight( innerRowH, back )`: 14% (4 to 20 px) or 5% (2 to 8 px). `cornerStripHeight( innerRowH, percent )`: the same at 100%. Both take the height inside the border (`insidePanel()`, row - 4).

## Phase 1: Dependencies

- `stackWindow/stackRow/stackVr` - `Overlay.cpp`, `Layout.cpp` (`overlapsStack`, `freeSpot`), `OverlaySlipAngleFrontRear.h`, tests
- `Overlay::getStack()` - overridden only by the slip overlay; list and marker use the default
- `Overlay::prepareVrImage()` - `vrImageSize()` and `VrImageSettle::due()` in `TextSize.h`
- `Panel::front/back` - `Layout.cpp`, `OverlaySlipAngleFrontRear.h`, `PanelMessages.cpp` (state), tests. `main.cpp`, `Layouts.cpp` and `LayoutFile.cpp` don't touch them
- `layoutFromJson/layoutToJson` - `Layouts.cpp`, `LayoutFile.cpp`, `readLayout()/writeLayout()`
- `convertOldLayout()` - `main.cpp` `convertLayout()`, before any `readLayout()`
- `DropAt` / `getDropAt()` - `PanelMessages.cpp`; `main.cpp` passes it on
- `showsDrivers()` - the main loop calls `handleConfigChange()` when it changes
- `CornerSize` command - ends in `handleConfigChange()`, so the stack's height follows the slider
- Smoke helpers: `New-Stack`, `Get-Layout`, `Get-Choices`, `Set-Metric`
- Names of smoke cases: `smoke_cases` in `tests/sim-pc.sh`, and in `tests/smoke.ps1` the `ValidateSet` and the `switch`; `CLAUDE.md` lists them too

## Phase 1: Conventions

- **Naming**: pure headers with free functions in camelCase, constants in UPPER_CASE, members `m_`. Commands and JSON keys in camelCase, config keys in snake_case
- **Style**: pure headers and `Layout.cpp` use `f( x )` with spaces inside; `OverlaySlipAngleFrontRear.h` mixes that (upper half) with `f(x)` (drawing half). Follow the lines around the change
- **Imports**: plain `#include "X.h"`, `#pragma once`, no Overlay or config in pure code
- **Error handling**: operations return false or a `DropResult` and change nothing; reading never throws and leaves out what is invalid; `HRCHECK` for DirectX
- **Types**: plain structs, `std::vector`, ints for window pixels, floats for drawing
- **Testing**: `static void test_x()` with `CHECK`, called in a block in `main()` that prints `suite <name>: ok` if `g_failures` didn't grow. Rules for metrics in `testdata/metric_drops.json`, run by C++ and bun; both demand that every `DropResult` occurs
- **Project files**: list new files by hand in `iron.vcxproj`, `iron.vcxproj.filters` and `tests/telemetry-tests.vcxproj`
- **Docs**: `CLAUDE.md` and `README.md` change in the phase that makes them wrong

## Phase 1: Edge cases

- Strips-only panel: first, middle, last, only one, several in a row, and all panels of a stack
- `cornerDelta` in front and `gear` in back of the same panel; a strip that a neighbor already has
- Strips in the wrong list, twice, or in both lists
- `top` outside the list of panels (-1000 to 1000 is allowed), rows up to 16384 high: no int overflow
- Zoom 25%: rows of 8 px, 4 px inside, strips at their least height
- Window height between two possible totals: leftover pixels stay at the bottom
- Dragging a panel's only curve above or below its own panel: `AlreadyHere`
- `teamOptimum` starting or ending while the stack shows, also in Move & resize
- A teammate's gear as the only thing of theirs, while the user isn't driving

## Phase 1: Traps

1. Include cycle: `Layout.h` includes `StackLayout.h`, and `StackShape.h` includes `Layout.h`. Include `StackShape.h` in `Layout.cpp`, never in `Layout.h`.
2. `getStack()` runs before `onConfigChanged()`, so members are still old. Read the layout and sizes from the config there.
3. `dropEntry()` turns every unknown `at` into `DropAt::Remove`.
4. `dropMetric()`: "above/below its own panel" is decided by curves only.
5. Clamp the row's height before the shape is calculated, or shape and window differ at small zooms.
6. `placedByUser()`: calculate the new row height first and then the span for it.
7. `VrImageSettle` takes another number of parts as "at once": use the number of items and strips, never pixel heights.
8. VR drawing: the image can be stretched for up to 500 ms. Scale the edges of the parts, rounded.
9. Page CSS: `#panel-<id>` is used by drag code and many smoke selectors; keep that id on an element that contains `.plot` and `.lane`.
10. Refusals in the page: `Invalid` isn't in `REFUSED`; handled in `refusal()` and `dropNote()`.
11. The first gear from the top down has the role of the front one.
12. `hasDrivers()` counts any reference metric, in all four lists.
13. `addPanel()` and `addStack()` must not make a panel out of a strip.

## Phase 1: Decisions made

- All panels of a stack have only strips: the first one stays, gets `slip me` and takes all strips
- Names of strips are in the title after the front curves
- Any gears may share a side; `metricsClash()` stays for curves

## Phase 1: Risks

- Time limit of the full smoke run (292 s of 300 s at 1c672ad)
- A mistake in `Overlay.cpp` also breaks list and marker; `corners` covers that
- Same rules in two languages: change `Layout.cpp`, `ui/panel.html` and the table together
- The reader converts strips on each read; the text on disk changes with the next save
- Layout files keep form 1 in phase 1; nothing may be released in between
- Decision log: no contradictions with the code were found
