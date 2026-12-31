# Context Map: stack-widgets

**Phase**: 3 (Reference Side and corner time)
**Gates**: 5/5 ready
**Verdict**: GO

Explored at dbe0211, clean tree. Phases 1 (6eca862) and 2 (2cbc684) are done. By reading only: nothing was built or run on the Sim PC. On the Mac `bun test tests/panel-rules.test.js` passes before any change (124 pass). Line numbers are of dbe0211. The sections of phases 1 and 2 are kept at the end, shortened where the work is done; their full text is in git (`git show dbe0211:docs/ideation/stack-widgets/context-map.md`).

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names the files and the change in each, and its "Corrections" match the code. Files that its table leaves out and small open decisions are listed below |
| Pattern familiarity | ready | Read: `Layout.h/.cpp`, `StackShape.h`, `StackPart.h`, `CornerMarkerPart.h`, `SideDisplay.h`, `VrShared.h`, `Corners.h`, `OverlaySlipAngleFrontRear.h`, and the relevant parts of `GraphPart.h`, `CornerListPart.h`, `CornerDisplay.h`, `Layouts.cpp`, `VrPublisher.cpp`, `xr_layer/layer.cpp`, `main.cpp`, `ui/panel.html` |
| Dependency awareness | ready | All users of `referenceSide`, `sideSize`, `limitTopStrips`, the VR slots and mapping sizes, `WIDGETS` and `MIN_ROW_HEIGHT` were found by search |
| Edge case coverage | ready | See "Edge cases" and "Traps" |
| Test strategy | ready | Existing suites and cases to change are named below, with commands |

Gates of phase 2: 5/5 ready, GO. Gates of phase 1: 5/5 ready, GO.

## Key Patterns

- `CornerMarkerPart.h:123-243` - the best model for `CornerTimePart.h`: `configChanged()`, `sample()`, `draw()`; `digits()`/`eights()` measure the real ink, so that all numbers have one size.
- `CornerListPart.h:11-50` - a part with the panels' background (`panelBackground()`, rounded rectangle, `PANEL_RADIUS`), a note instead of content, and `sample()` that uses made-up data only if `edit && !localRowData( d )`.
- `StackPart.h:44-94` - `Canvas`, `PartRect` (`edge()` scales and rounds), `StackPart`. A part sets the transform itself and resets it to identity.
- `GraphPart.h:780-825` `drawSideStrip()` - moves to `ReferenceSidePart.h`. It uses `m_innerWidth`, `m_side` and `m_c`. `sideNote()` 379-389 and its log 469-476 move too. `m_side` is filled in `sample()` (`side_now()`, or `sampleSide( clock_sec() )` in Move & resize without driving).
- `Layout.h:26-41` `WidgetKind`/`WIDGETS` - a new widget is a row here. Menu (`OverlaySlipAngleFrontRear.h:297-301`), command check (`PanelMessages.cpp:278`) and limits follow from it. By hand: `vrSlotOf()`, `newPart()` (`OverlaySlipAngleFrontRear.h:415`), `floatingPlace()` (`Layout.cpp`), and `WIDGETS` in `ui/panel.html:590`.
- `Layout.cpp` - `readPanel` (~90), `insertItem`/`eraseItem` (~114-133), `settleStrips`, `fromAnchor`/`keepInPlace`, `settleRow`, `readWidget`, `readStacks`, `layoutFromJson`, `convertOldLayout`, `takeOut`, `addFirstPanel`, `placePanel`, `floatingPlace`, `splitPanel`, `placeWidget`.
- `main.cpp:259-297` `convertOldWidgets()` and `loadLayouts()` - the place and the pattern for the one-time size step: after `settleLayouts()`, in use and all saved layouts, then the setting, then one `g_cfg.save()` and one log line.
- `VrShared.h:77-141` - sizes, slots, `vrMappedSlots()`, `vrMap()`, `vrSlotOf()`.
- `CornerDisplay.h:35-79` - `cornerColor()`, `cornerTextColor()`, `cornerDeltaText()`; 217 `cornerListNote()`.
- `Corners.h` `CornerBoard` - `pass()` is -1 without one; `delta()` and `cornerOf()` take a pass number; `cornerOf()` counts from 0; `hasTimes()`.

## First: the open points of phase 2

1. **Panels jump** (`Layout.cpp`, `insertItem()`/`eraseItem()`). `follow` is false when the anchor row has no item, and then `top` changes by one row whatever the widget's height is. `eraseItem()` doesn't check for `anchor < 0` (top > 0), unlike `insertItem()`: with a widget in the stack, `follow` is then true, and only `at == 0` changes `top`. Callers: `addPanel`, `placePanel`, `placeWidget`, `takeOut`, and `settleStrips` while reading. The fix should make the neighbor the anchor and call `keepInPlace()`, which is defined after both functions and needs moving up.
   - `test_items_operations` (`tests/telemetry_tests.cpp:10683`) expects `layoutText` after adding and removing to be identical, but only for tops where an item is in the anchor row. It also expects `#1 top 1 [2]` after a move out. Keep stacks with panels only exactly as they are: `placePanel`, `removePanel` and the phase 1 tests (`test_strip_convert`, tops 1, 2 and -1) depend on `top` alone, and the saved placement must not drift.
   - `sameItemSpot()` allows 1 pixel and 0.0015 m; `keepInPlace()` rounds `row.y` to whole pixels.
2. **Slots when a stack changes its kind**: `syncStacks()` (`main.cpp:399-446`). `Wait-Slots` (`tests/smoke.ps1:4970`) checks it. `vrstacks` starts without iRacing in Move & resize, so a step there needs no driving.
3. If the menu click fails again: save the output and the app's log to `x64/` first, then report it.

## Dependencies

- **Metric `referenceSide`** - `Rows.h:117` (GRAPHS), 159 (comment), 332 (`validMetric`); `GraphPart.h:51,130-131,140-155,219-224,469-476,500,914,1187-1197`; `ui/panel.html:480,486,627,670-745`; `testdata/metric_drops.json:344,424-444`; `tests/telemetry_tests.cpp:670,10271-10276,10332-10333,10383`; `tests/smoke.ps1:3755` (case `choices`, with a loop from 9 to 0 over the ids), 4447-4522 (`side`).
- **Size setting** - `StackPart.h:226-237`, `GraphPart.h:51,1197`, `PanelMessages.h:21,32,118,155`, `PanelMessages.cpp:178-181,673`, `main.cpp:602,1085-1087`, `ui/panel.html:376-382,1662,1731,1761,1783,1836` and the arguments of `drawPlot`/`renderPanel` (1038-1041), `tests/telemetry_tests.cpp:475,520,10244-10268`. Only the reader stays, for the one-time step.
- **`limitTopStrips()`** - only `GraphPart.h:130` and `test_side_size()`. With it go `belowSide` and `sideH`; `graphH` becomes `h`.
- **VR slots** - `VrPublisher.cpp:10,18,51-60`, `xr_layer/layer.cpp:147,150,268-278,536-551,569` (all arrays use `VR_SHARED_SLOTS`, all loops `mappedSlots`, so they follow the number), `main.cpp:425,611-615`, tests 7296-7433, and **`tests/smoke.ps1:617-618`, where the reader stops at 8 slots: without a change slot 8 is never seen**.
- **`VR_SHARED_OLD_MAPPING_SIZE`** - `VrShared.h` (also a `static_assert` for the stacks' slots), tests 7376-7401. There are two older sizes now.
- **`MIN_ROW_HEIGHT`** as least size of widgets - `Layout.h:38-40`, `Layout.cpp` `readWidget` (width), `readStacks` (row width), `resizeWidgets`; `leastRowHeight()` uses `minH`, and `Overlay::m_leastRow` follows it.
- **`needRestart`** - `main.cpp:612`, `PanelMessages.cpp:599`, `ui/panel.html:1668`, which calls every widget but the list "marker".
- **`cornerNote()`** (`GraphPart.h`, just before `sideNote()`) is a private runtime function. `cornerTimeView()` must be pure, so the texts belong in `CornerDisplay.h` as a function of `hasReference` and the board, also used by the corner delta's title.
- `side_tick()` and `corners_tick()` run each frame whatever shows (`main.cpp:813-815`), so new parts need no switch.

### Files the spec's table leaves out

- `StackPart.h` (size setting), `OverlaySlipAngleFrontRear.h` (`newPart()`, includes), `SideDisplay.h` (named in the corrections)
- `iron.vcxproj:200-201` and `iron.vcxproj.filters:62-63` are where the parts are listed. The parts aren't in the tests' project, and pure code goes into headers that are there already
- `Layouts.h/.cpp`, if the size step is pure code there, next to `convertWidgets()`

## Conventions

- **Naming**: camelCase functions, UPPER_CASE constants, `m_` members; ids of widgets in camelCase, config keys in snake_case
- **Style**: `f( x )` with spaces in new files, `Layout.*`, pure headers; `f(x)` inside `GraphPart.h`
- **Imports**: `#pragma once`, plain includes; pure headers never include `Overlay.h`, `Config.h` or the runtime halves
- **Error handling**: operations return false and change nothing; readers leave out what is invalid and never throw; `HRCHECK` for DirectX
- **Types**: plain structs, ints for window pixels, floats for drawing
- **Testing**: `static void test_x()` with `CHECK`, blocks in `wmain()` that print `suite <name>: ok`. Smoke steps print `ok: <case> <step>: ...`; log lines read by tests keep their wording (`reference side: ...`)
- **Docs**: `CLAUDE.md` (lines about layout, live widgets, parts, reference side, slots, conversion, the size setting in the window's list) and `README.md` (57, 78-81, 156-181) become wrong in this phase

## Traps

1. **The reader must see the metric before `validMetric()` drops it.** Once `referenceSide` leaves `GRAPHS`, `getMetrics()` leaves it out silently, and a panel with nothing else is discarded by `readPanel()`. Detect it in the JSON first and remember which panel it was in.
2. **A panel with `referenceSide` and only strips**: decide what happens to the strips. "Nothing else" is only true without them; `settleStrips()` can hand them on if the panel stays until it runs. The existing expectation at test line 10333 (`referenceSide me` + `gear me`) changes.
3. **The same result on every read.** The settings are converted each time they are read until they are saved. The id must come from the whole layout (`newItem()`), so that `Layout.stacks` and the open saved layout stay equal (`hasUnsaved()`, `settleLayouts()`), and a second read must change nothing (`staysReadable`).
4. **`minH` for Reference Side.** Its converted height is `cornerStripHeight( insidePanel( 1, row.h ).h, 100 )`: 16 for a row of 120, and down to 4 for the lowest row. `MIN_ROW_HEIGHT` is 30, more than its default of 24. A `minH` above the converted height raises it, and in a stack without panels `row.h` as well. Choose it small and test a low row.
5. **The size step must happen once, also when nothing needs converting.** A missing setting counts as 150. A new user has none: if they add the widget and restart, it would grow by half. So `loadLayouts()` must set it to 100 always, in memory at least, so that it is written with the first save. If anything was converted, layouts and setting go into the same `g_cfg.save()`.
6. **`loadSettings` in smoke tests runs `loadLayouts()` again.** A test config that has the widget but no `reference_side_size` gets 150%. Set it to 100 in `widgets` and `layoutfile`, or expect the factor. The case `side` can leave it out on purpose: 16 becomes 24, as it checks today.
7. **The height of a widget that floats is also its stack's row height.** After multiplying `h`, call `settleRow()`, so that `row.h` and `vr.heightM` follow and its middle stays.
8. **Beside panels a widget is `min( zoom, rowW / w )` large** (`widgetShape()`). With the row's width it fits exactly.
9. **`floatingPlace()` treats everything that isn't a marker as the list** (`Layout.cpp`). Both new kinds need their own branch.
10. **Reference Side is drawn in the full width now**, not in the area inside the border: the middle moves from 2 + 198 to 200 for a width of 400.
11. **`[Win]::Side()` (`tests/smoke.ps1:360-376`) starts at line 2 and expects a border on both sides**, and looks for `0x1b1f26` at x = 12. It has to start at line 0 with the middle at `width / 2`. The window of the case becomes `600 276 400 144` with a widget of 24 above the row, while the saved row stays `600 300 400 120`.
12. **The notes are logged when they change.** `side` counts these lines. A part that is made again would log again, so log only while driving, as today.
13. **`New-Stack` recognizes widgets by `^(corner\w+) (\d+) (\d+)$`** (`tests/smoke.ps1:1853`): `cornerTime 200 56` works, `referenceSide 512 24` doesn't.
14. **Clicks**: `letsClicksThrough()` is true only for markers. Both new widgets have a background and take clicks.
15. **`vrMappedSlots()`** must give 9 for 12288 (not 12), 8 for 8192 and 4 for 4096. `vrMap()` goes from the largest size down.

## Edge cases

- `referenceSide` in front, behind, in two panels, in two stacks, alone in a panel (first, middle, last), alone in the layout, and in a layout that has the widget already
- A stack with 5 panels, one of them only with `referenceSide`; a sixth panel is still left out
- `top` 1 and `top` equal to minus the number of items, with a widget above and below each panel, and then without it
- Size setting: missing, 100, 150, 300, not a number, over the limits
- A layout file of form 1 or 2 with the metric, imported after the size step: it gets the height at 100%, because the file doesn't have the setting
- All five widgets floating beside 4 stacks with panels (9 stacks), in 20 saved layouts
- Mappings of 4096, 8192 and 12288 bytes; an older layer beside the new app
- Corner time: pass -1 (pit road, after leaving the car) with a good reference; a pass without its start; corner 10 and up; differences of 10 s and more, wider than `88 +8.88`; an Active Reset; a reference that changes during a pass
- A stack that shows only because a teammate drives: widgets have no data of the user
- Move & resize without driving, for both; the 30 Hz mode

## Gaps to decide (small, log them in the notes)

- **Places in VR**: the spec gives widths (0.4 m and 0.12 m) and the place on screen, but none in VR. Both should be clear of the first stack (`VrPlacement`: 0, -0.25, -0.6, pitch 20) and of the markers (x ±0.45, y 0): for example Reference Side above eye level and corner time between it and the stack, with pitch 0.
- **Corner time without a pass but with a good reference**: `cornerNote()` is empty then. Suggestion: only the dark gray background.
- **Order in `cornerTimeView()`**: the reason first (no reference, corners or times), then the number with or without a difference.
- **Reasons in Reference Side**: "position not known yet" must not replace the chevrons (correction #76). So only no reference and a lap without heading replace them; "finding the position" stays in the log and at most as a dim middle line, as `drawSideStrip()` does.
- **Background**: today the strip fills itself with `SIDE_BACKGROUND`, while the spec says "the solid background of the panels". The test helper looks for `0x1b1f26`. Suggestion: keep `SIDE_BACKGROUND`, solid.
- **Restart text**: "Restart iRacing to see the corner time in VR" is given; the texts for list and marker must stay (`corners`, 4419-4441). With 4096 bytes there can be up to four names, and "reference side" doesn't fit after "the corner".

## Tests that must change

- **Unit**: `test_side_size` (command, state and `limitTopStrips` go), `test_side_metric`, `test_strip_convert`, `test_vr_eight_slots` and `test_vr_mapping` (suite `vrslots-nine`; the size list needs all three), `test_items_kinds`/`_limits`/`_float` and `test_widget_convert`, where the expected numbers are `+ 3` for three widgets. The loops over `WIDGETS` now add five. The contract needs `strip-place`, `stack-items`, `widget-convert`, `widget-file` and `vrslots-nine`.
- **Table**: `testdata/metric_drops.json` has about ten cases with `referenceSide`. Both test programs demand that every `DropResult` still occurs.
- **Smoke `side`**: steps to keep are noheading, unknown, left, turn, right, dash, reset and team; `size` and `preview` go.
- **Smoke `widgets`**: of the steps that the contract reads, only `restart` is missing (above, below, drivers, height, between, float, contents, drag, menu, zoom, layouts, undo, convert, vr and bell exist). `contents` covers the list and the marker now and needs the two new ones. The pattern for an old mapping is `tests/smoke.ps1:4419-4429`: create it before `Start-App`, and dispose of it in `finally`.
- **Smoke `choices`** (3755-3762): without Reference Side, loop from 8. **`layoutfile`** (5552): it exports a list already; add one of the new widgets, and mind the count of 3 panels after Undo.

## Risks

- **Loss or doubling in the conversion** (traps 1 to 6) is the worst failure. Write its unit tests first, for the reader and for all saved layouts.
- **A fix of `insertItem()`/`eraseItem()` touches every stack.** Limit it to stacks where a widget is involved, and run `stacks`, `menu`, `palette` and `zoom` besides the cases in the spec.
- **Time limit**: 291 s of 360 s after phase 2 (`corners` 13 s, `side` 4 s, `widgets` 10 s, `vrstacks` 9 s). The limit is 360 s in `tests/sim-pc.sh:35`; don't change it and don't set `SMOKE_LIMIT` for the full run.
- **The hash of the full run** covers every file but `docs` and `*.md`. Any later change to code or tests needs another full run.
- **The layer has no test.** Its arrays follow `VR_SHARED_SLOTS`, but only a build and John's headset can check it. Don't install or register it.
- **Rules in two languages**: `Rows.h`/`Layout.cpp` and the page (`GRAPHS`, `ONLY_MINE`, `WIDGETS`, `LINES`) change together.
- **Decision log**: no entry is contradicted by the code. The entry about 300 s for a full smoke run is replaced by John's 360 s, which the spec says itself.

## Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke widgets side corners layoutfile vrstacks choices
tests/sim-pc.sh smoke stacks menu palette zoom layouts metrics      # after the change in insertItem() and eraseItem()
tests/sim-pc.sh smoke all       # in the background, saved under the hash as in the spec
```

---

# Phase 2 (Live widgets in stacks), kept

Explored at ec48b10, 5/5 gates ready, GO. Done in 2cbc684. Line numbers here are from before phase 2.

## Phase 2: Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names the files; a few more needed small changes |
| Pattern familiarity | ready | Layout, stack, zoom, VR and overlay code read |
| Dependency awareness | ready | Users of the overlay classes, layout operations and sections found by search |
| Edge case coverage | ready | Listed below |
| Test strategy | ready | `stack-items`, `widget-convert`, `widget-file`, and the smoke cases |

## Phase 2: Key Patterns

- `readStacks()` is shared by both readers and counts only graph panels for the limits; `settleStrips()` runs after it
- `dropMetric()` works on a copy; its twin is in `ui/panel.html` between the `Metric rules` comments
- `settleLayouts()` decides by `inUse.stacks.empty()`; `keepChange()` stores Undo steps; `fileText()` compares what a file would hold
- `stackShape()`, `stackSpan()` and `stackWindow()` are the only geometry, for the window, VR and drawing

## Phase 2: Dependencies

- The static readers of the marker's settings are in `CornerMarkers`, those of the stacks in `StackSettings`
- `Panel::front` is never empty for a panel, and always empty for a widget
- Only graph panels count for `MAX_STACKS` and `MAX_PANELS`: `canAddStack()` and `canAddPanel()`, and `panelCount()` in the page
- Old sections `CornerList`, `CornerMarker`, `CornerMarkerLeft` and `CornerMarkerRight`: read once by `oldWidgets()`

## Phase 2: Conventions

- **Commands**: a comment with an example in `PanelMessages.h`, a builder `...Json()` for the menu, and `isLayoutCommand()` in `main.cpp`
- **Settings**: `g_cfg.getValue()` when a missing key must not be written; `getBool()` and the like insert the default
- **Log lines are read by the smoke tests**: keep `corner list: ...`, `marker: ...`, `bell: ...`, `reference side: ...`, `VR slot n: ...` exactly
- **Suites**: a block in the tests' main function ends in `printf( "suite <name>: ok\n" )`

## Phase 2: Traps that still count

1. Convert after `settleLayouts()`, in use and all saved layouts in the same way, or panels can be lost
2. Then save it. `loadLayouts()` also runs for `loadSettings`
3. `settleStrips()` must skip widgets, and a stack with only widgets gets no slip angle
4. `convertOldLayout()` reads widgets before `read` is called
5. `placePanel()` takes the item out without the check for the only panel of all
6. The height of a stack depends on the row's height and width and on the zoom
7. Resizing a stack without panels always scales from the sizes before the drag (`m_shown`)
8. `WS_EX_LAYERED` is set only when a window is created, so another answer of `letsClicksThrough()` makes a new overlay
9. `syncStacks()` deletes all overlays that change kind or slot before it makes new ones, and resets `g_selected`
10. `"at":"new"` selects the last stack, so a new floating widget must be the last one
11. `movedFrom()` gives NAN when asked twice for the same time; each part keeps its own state
12. Floating widgets don't count for the free column in `addStack()`

## Phase 2: Edge cases

- The last panel goes: the row gets the widgets' size, stays centered, keeps its size in VR, and the zoom stops counting
- The anchor item of a stack without panels goes: another one takes over without a jump
- A widget twice in a file, unknown, without `w`/`h` or over the limits; an id used twice
- A layout with only widgets: `orStartLayout()` adds a panel; a file like that is refused
- Undo of a step that changed a stack's kind; layouts with other widgets; copies with equal ids
- Monitors off and only VR; an older mapping with four slots; the 30 Hz mode

## Phase 2: Decisions made

- A metric dropped on a widget is `Invalid`; stacks without panels offer no New panel
- With 4 stacks with panels, a stack's only panel can't move to a floating widget
- A widget's text has the size at 100% times the zoom
- `placeWidget` is the command; Off is `removePanel` with the widget's id
- A widget that leaves a stack keeps its size there, on screen and in VR
- No `showsWithoutDriving()` in the parts: the layout is asked, as before

## Phase 2: Tests and risks

- `corners` starts with the widgets floating and keeps the depth (bars, flashes, clicks, 4096 bytes); `widgets` has the steps for stacks. Keep 1 s between flashes
- The open points of its review are under "First" above

---

# Phase 1 (Strips outside the panels), kept

Explored at 96425cb, 5/5 gates ready, GO. Done in 6eca862. Line numbers here are from before phase 1.

## Phase 1: Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and the change in each |
| Pattern familiarity | ready | Layout, geometry, strips, overlay, the page's rules and the tests read |
| Dependency awareness | ready | All users of the geometry, `Panel::front/back` and the strip heights found by search |
| Edge case coverage | ready | Listed below |
| Test strategy | ready | `bun test`, `build`, `unit` with `strip-place`, and the smoke cases |

## Phase 1: Key Patterns

- `readPanel()` leaves out what is invalid; `promote()` if the front is empty
- `removePanel()`: `top++` if the first panel goes, also for one with only strips
- The page's copy of `dropMetric()` may not use anything outside the `Metric rules` comments, because the test evaluates only that part
- `stackVr()` returns the placement untouched if the span is exactly the row, so `heightM` stays 0 there
- `Overlay::configChanged()`: placement, `getStack()`, zooms, `zoomRow`, `stackWindow`, `getSideBox()`, `addBox`, `setWindowPosAndSize`, and last `onConfigChanged()`
- `gearStripHeight( innerRowH, back )`: 14% (4 to 20 px) or 5% (2 to 8 px). `cornerStripHeight( innerRowH, percent )`: the same at 100%. Both take the height inside the border (row - 4)

## Phase 1: Dependencies

- `stackWindow/stackRow/stackVr` - `Overlay.cpp`, `Layout.cpp`, `OverlaySlipAngleFrontRear.h`, tests
- `Overlay::prepareVrImage()` - `vrImageSize()` and `VrImageSettle::due()` in `TextSize.h`
- `layoutFromJson/layoutToJson` - `Layouts.cpp`, `LayoutFile.cpp`, `readLayout()/writeLayout()`
- `convertOldLayout()` - `main.cpp` `convertLayout()`, before any `readLayout()`
- `showsDrivers()` - the main loop calls `handleConfigChange()` when it changes
- Smoke helpers: `New-Stack`, `Get-Layout`, `Get-Choices`, `Set-Metric`
- Names of smoke cases: `smoke_cases` in `tests/sim-pc.sh`, the `ValidateSet` and the `switch` in `tests/smoke.ps1`, and `CLAUDE.md`

## Phase 1: Conventions

- As in the section for phase 3. Rules for metrics are in `testdata/metric_drops.json`, run by C++ and bun; both demand that every `DropResult` occurs
- New files are listed by hand in `iron.vcxproj`, `iron.vcxproj.filters` and `tests/telemetry-tests.vcxproj`

## Phase 1: Edge cases

- Strips-only panel: first, middle, last, only one, several in a row, and all panels of a stack
- `cornerDelta` in front and `gear` in back of the same panel; a strip that a neighbor already has; strips in the wrong list, twice, or in both lists
- `top` outside the list of panels (-1000 to 1000 is allowed), rows up to 16384 high: no int overflow
- Zoom 25%: rows of 8 px, 4 px inside, strips at their least height
- Window height between two possible totals: leftover pixels stay at the bottom
- Dragging a panel's only curve above or below its own panel: `AlreadyHere`
- `teamOptimum` starting or ending while the stack shows, also in Move & resize

## Phase 1: Traps

1. Include cycle: include `StackShape.h` in `Layout.cpp`, never in `Layout.h`
2. `getStack()` runs before `onConfigChanged()`, so members are still old. Read the layout and sizes from the config there
3. `dropEntry()` turns every unknown `at` into `DropAt::Remove`
4. "Above/below its own panel" is decided by curves only
5. Clamp the row's height before the shape is calculated, or shape and window differ at small zooms
6. `placedByUser()`: calculate the new row height first and then the span for it
7. `VrImageSettle` takes another number of parts as "at once": use the number of items and strips, never pixel heights
8. VR drawing: the image can be stretched for up to 500 ms. Scale the edges of the parts, rounded
9. Page CSS: `#panel-<id>` is used by drag code and many smoke selectors; keep that id on an element that contains `.plot` and `.lane`
10. Refusals in the page: `Invalid` isn't in `REFUSED`; it is handled in `refusal()` and `dropNote()`
11. The first gear from the top down has the role of the front one
12. `hasDrivers()` counts any reference metric, in all four lists
13. `addPanel()` and `addStack()` must not make a panel out of a strip

## Phase 1: Decisions made

- All panels of a stack have only strips: the first one stays, gets `slip me` and takes all strips
- Names of strips are in the title after the front curves
- Any gears may share a side; `metricsClash()` stays for curves

## Phase 1: Risks

- A mistake in `Overlay.cpp` breaks every overlay
- Same rules in two languages: change `Layout.cpp`, `ui/panel.html` and the table together
- The reader converts on each read; the text on disk changes with the next save
- Nothing may be released before all three phases are done

