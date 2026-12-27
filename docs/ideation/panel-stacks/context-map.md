# Context Map: panel-stacks

**Phase**: 3
**Gates**: 5/5 ready
**Verdict**: GO

Extends the phase 1 and 2 maps, which are kept at the end. Scouted at commit `442928f`, branch `feat/panel-stacks`, clean tree. All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-panel-stacks`. Nothing was built or run. The Sim PC answered over SSH with an active session for john (Remote Desktop), and neither iRacing nor the app running.

## Gates

| Gate | Phase 1 | Phase 2 | Phase 3 | Evidence (phase 3) |
| --- | --- | --- | --- | --- |
| Scope clarity | ready | ready | ready | The spec names 7 modified files and no new ones, with the exact menu tree. The one code gap (`onButton()` gets no coordinates) has a solution inside the named files, see Risk 1. |
| Pattern familiarity | ready | ready | ready | Read the removed menu code and smoke helpers on `main`, the current overlay, `ControlPanel.cpp` menu code, `Layout.*`, `PanelMessages.*`, `main.cpp`, the current smoke cases and the three docs. |
| Dependency awareness | ready | ready | ready | Only the overlay calls the menu API. All builders, parsing and command handling already exist (see Dependencies). |
| Edge case coverage | not-ready | ready | ready | Concrete list below. |
| Test strategy | ready | ready | ready | `tests/sim-pc.sh build`, `unit`, `smoke menu`, `lineup`, `reference`, `stacks`, `choices`, then `installer`. The old helpers to restore are located below. |

## Key Patterns

### Code to bring back: `git show main:OverlaySlipAngleFrontRear.h`

- `isButton()`, `onButton()` - lines 64-122 on `main`. `buttonRect()` about 135-143, `choice()` 144-152, `drawButton()` about 351-362; `drawButton()` is called last in `onUpdate()`, before `EndDraw()`.
- Old button: `{ 5, bottom - 28, 33, bottom }` with `bottom = row.y + row.h - 5`; three lines at `top + 8 + 6 * i`, x from `left + 6` to `right - 6`, 2 px thick, white with alpha 0.35, or 0.9 while hovered.
- `m_buttonPressed = !panel_closedMenuWithClick()` on mouse down. Replace the bool by the pressed panel id, 0 = none.
- The old `onButton()` put the note as a disabled entry at the end of the driver list when `!team_isSetUp() || !heard`: "No teammates heard from yet" / "Team sharing isn't set up on this PC".

### Current overlay, `OverlaySlipAngleFrontRear.h`

- `referenceMenu()` 80-109: kept, already sets `separatorBefore`. Use as is.
- `readLayout()` 58-61, `onConfigChanged()` 223-248, `onUpdate()` 299-330, members 745-748 (`m_panels`, `m_traces`, `m_textFormat`, `m_scrollSpeed`).
- Rows: `rowH = stackRow( { 0, 0, m_width, m_height }, 0, rows - 1 ).h`, row i starts at `i * rowH`. Button positions and hit test must use the same `m_panels` and `rowH`.
- Everything needed is already included: `ControlPanel.h`, `PanelMessages.h`, `Layout.h`, `TeamTelemetry.h`.

### Building the menu

- `findPanel( layout, id, &stack )` gives the panel and its stack. First: `stack->panels.front().id == id`; last: `.back()`. Limits: `stack->panels.size() >= MAX_PANELS`, `layout.stacks.size() >= MAX_STACKS`.
- Drivers: `driverEntries( team_names(), shownPlaces( layout ), team_myName() )`; heard: `heardFromMate( names, myName )`. Same calls as `main.cpp:326-330`.
- Driver choice: `setPanelJson( id, { show.graph, d.who, d.name } )`, checked when who and name match. Graph choice: `setPanelJson( id, { g.id, show.who, show.name } )`, checked when the id matches. Both `radio`. `GRAPHS` is in menu order.
- `lineUpPanelJson( id, !show.linedUp )`, only if `canLineUp( show, myName )`; `addPanelJson( "above" | "below", id )`, `addPanelJson( "new" )`, `movePanelJson( id, up )`, `removePanelJson( id )`.
- Label for the user's echoed data is "My relayed data" (from `driverEntries()`), which is what the spec calls "me via relay". Keep it: the page and tests use it.
- Separators are `separatorBefore` on "Add above", "Reference lap" and "Remove".
- `fillMenu()` (`ControlPanel.cpp:398-432`): an entry without command and children is grayed, `&` is escaped, a radio mark needs `checked && radio`.

### Smoke code to bring back: `git show main:tests/smoke.ps1`

- `Get-Menus` 1262, `Open-Menu` 1265-1270 (clicks x 19, 19 px above the row's bottom, rows 120 high), `Select-Path` 1273-1286 (sets `$script:items` to the last menu's lines), `Test-Menu` 1288-1393, the menu steps in `lineup` 1228-1230 and `reference` 1558-1574.
- The C# helpers are still in the current file: `ClickIn` 225, `Escape` 238, `PostHotkey` 250, `MenuItems` 258, `ClickMenuItem` 271, `FakeWindow` 285.
- `MenuItems()` appends `*` when checked and `-` when disabled; a separator reads as `-`. `Select-Path` trims only `*`, so a disabled entry isn't found and the step fails: check disabled entries through `MenuItems()`, for example `Add above-`.
- Expected top level for the middle of three panels showing Bert: `Driver|Graph|Lined up*|-|Add above|Add below|Move up|Move down|New panel somewhere else|-|Reference lap|-|Remove`.
- Layout helpers from phase 2: `New-Stack`, `Set-Layout`, `Get-Layout`, `Get-Stack`, `Get-SavedRect`, `Wait-Rects`, `Get-Overlay $p $rect`, `Get-MovingRows $hwnd $rows`, `Click-Control`, `Set-Choice`, `Switch-Move` (685-781).
- Current places to change: `Test-Menu` 1407 (skipped); `lineup` 1375 (`Click-Control 'linedUp-21'`, then 1383); `reference` `Use-Lap` 1561-1562 and its uses, posted from the page until now.

### Docs

- `CLAUDE.md`: line 23 (unit test list: `Layout.h`), 32 and 35 (smoke cases still say `places`; now `stacks`), 80 and 82 (window, `place` command), 112-118 (Places, Lined up, Carry-over, Row rule, Reference lap, Menu button), 131 (one publisher: the first stack), 249 (the VR keys act on the first stack). Function names there are stale too: `drawPlace()` is now `drawPanel()`, `savePlace()` and `placeCommandJson()` are gone. "Four places in `main.cpp`" on 206 is unrelated.
- `README.md`: "More graphs around it" 40-62, "The reference lap" ("driver of a place", "several places"), "Installing & Running" ("graphs around your own"), Configuration, and the VR table, which says position and size are under `OverlaySlipAngleFrontRear`.
- `installer/README.txt`: intro, THE WINDOW ("Graphs"), MORE GRAPHS, REFERENCE LAP ("driver of a place"), HOTKEYS and VR. ASCII only.
- Current window texts to quote: "Show panels", heading "Panels", "Add a panel" (first), "New panel somewhere else" (later), "Lined up", and the empty hint "Nothing is on screen yet. Add your first panel.".

## Dependencies

- `Overlay::isButton()` / `onButton()` - called only by `windowProc` (`Overlay.cpp:12-16` and the `WM_NCHITTEST` branch); implemented by no one today. `OverlayDebug` doesn't override them.
- `panel_showStackMenu()`, `panel_closedMenuWithClick()`, `MenuEntry`, `referenceMenu()` - no caller today. `ControlPanel.cpp` needs no change.
- Commands from the menu go through `queueCommand()` -> `panel_poll()` -> `parsePanelCommand()` -> `changeLayout()` (`main.cpp`), then save, `handleConfigChange()`, and `setUiEdit( true )` for `at == "new"`. Impossible ones are logged as "Ignored an invalid window command". No `main.cpp` change is needed.
- `syncStacks()` deletes overlays from the main loop, never inside a window procedure, so removing a stack from its own menu is safe.
- JSON builders - consumed so far only by the unit tests; covered there.
- `Open-Menu` and `Select-Path` will be used by `menu`, `lineup` and `reference`.
- `tests/sim-pc.ps1` `Invoke-Smoke`: the limit is `AddSeconds(120)`, and the error text repeats "120 s". Change both if `menu` gets a longer one.
- No project file changes.
- Phase 4 changes the VR parts of README.md and installer/README.txt again; write only that VR shows the first stack.

## Conventions

As in phases 1 and 2, plus:

- **Overlay header style**: upper half with spaces inside parentheses, drawing half without. `isButton`, `onButton`, menu builders belong to the upper half, `drawButton` to the lower.
- **Threading**: build the tree on the main thread, show it only through `panel_showStackMenu()`.
- **Smoke**: real mouse only from `[Win]::ClickIn` and `ClickMenuItem`; `Wait-Until` for anything asynchronous; `$script:flip` once per case; ASCII only.

## Edge Cases

- Press on one panel's button and release on another; release outside; press while a menu is open, on the same or another panel's button.
- The pressed panel is gone or has moved at mouse up: look it up by id, and open nothing if it is gone or its row isn't under the mouse any more.
- The panel is removed or changed in the window while its menu is open: ignored and logged when it is gone.
- One panel alone: both Move up and Move down disabled. 5 panels: both adds disabled. 4 stacks: New panel disabled. All at once.
- Removing the last panel of a stack, and the last panel of all, from the menu.
- New panel from the menu turns Move & resize on; also when it is already on.
- Me and Reference lap: no Lined up. The user's relayed data: no Lined up, driver marked.
- A saved driver never heard from is still listed and marked. Names with `&`, quotes and non-ASCII characters.
- 30 px rows: the button's top is 3 px into the row above; give the row under the mouse priority or clamp the top. Narrow windows: the resize corner (25 px) wins in `WM_NCHITTEST`.
- Move & resize: a middle panel's button must open its menu and not start a drag.
- Without WebView2; exit hotkey while a menu is open; Slide Guide window closed.

## Risks

1. **`onButton( bool down )` has no coordinates.** With one button that was enough; now the overlay must know which button was pressed and released. Smallest solution inside the spec's files: in `onButton()`, take `GetMessagePos()` with `ScreenToClient( m_hwnd, ... )` and find the panel with the helper that `isButton()` uses. Changing the signature to `onButton( x, y, down )` is cleaner, but also touches `Overlay.cpp`, which the spec doesn't list; if chosen, record the deviation.
2. **A press can stay remembered.** `windowProc` calls `onButton( false )` only when the release is on a button. A release elsewhere leaves the id set until the next press on a button. That was so before; clear the id on every release that arrives, and on each press overwrite it.
3. **Stale values in the snapshot.** A Driver choice carries the graph from when the menu opened, and a Graph choice the driver. A change made in the window meanwhile is overwritten. The spec accepts a snapshot. A reused id (removing the newest panel, then adding one) could also make an old menu act on the new panel; very unlikely.
4. **The button is now in every captured row.** `stacks` asserts that a slip panel has no gray pixels in y 34-110 (`smoke.ps1:1230`), and the button is there (y 87-115 in a 120 px row). `CountText` counts r > 90; white at alpha 0.35 on black gives about 89, so it only just passes, and fails while hovered or on a lighter background. If it fails, leave out the button's columns (x 5-33) in that check rather than changing the button. Header checks (y 8-32) and `TopCenter()` (y 0-3) aren't affected.
5. **Hover changes pixels.** `Get-MovingRows` expects no change in steady rows. After real clicks, the mouse may rest on a button; it only matters if the mouse moves between two captures.
6. **The menu can cover what a test clicks next.** It opens at the mouse, down and to the right, and is much taller than before (13 lines). If it doesn't fit on the screen, Windows places it upward, over the button. For "clicking the button again closes the menu" the old test clicked x 9, near the edge the menu doesn't cover. For "another panel's button", use a panel above the open menu. Keep test stacks high enough on the screen; the Remote Desktop resolution wasn't checked.
7. **Overlapping topmost windows.** `ClickIn` clicks whatever is on top. A new stack from the menu goes to a free spot, but its default size is 800x200: check that later clicks aren't under it, or move it first with `[Win]::Place`.
8. **120 s limit.** `menu` has nine actions, limits, two or three app starts, a 3 s open-menu check and the run without WebView2; each real click costs 150 ms plus waits. Measure first, and raise the limit for `menu` only, as the spec says.
9. **Remote Desktop at about 32 frames/s.** Phase 2 measured this. Keep thresholds based on packets (at least 40 in 3 s was the old one) and on captures, not on frame counts.
10. **`PostHotkey` needs an overlay window.** Take it while one is visible.
11. **Slip panels with the header now show the angle texts lower** (box at about y 33-83). In rows under about 115 px the button overlaps it. Cosmetic; accept, as the spec does for low rows.
12. **README VR table.** Position, size and tilt are now in each entry of `Layout.stacks` (`vr_pos_x`, `vr_pos_y`, `vr_pos_z`, `vr_yaw`, `vr_pitch`, `vr_width`, `vr_height`), while `vr_enabled` stays under `OverlaySlipAngleFrontRear`. The spec doesn't mention the table, but leaving it would be wrong.
13. **README claims to remove.** "Teammates stacked in an earlier version are carried over" (both files) is no longer true, and "your own slip graph keeps its place" must become the anchor rule: adding at the top or bottom, or next to a panel, keeps the clicked panel in place; adding in the middle moves the panels on one side by a row.
14. **Shared test machine.** Real mouse clicks interfere with anyone using the desktop.

Decision log: no logged decision's reason is contradicted by the code. "Phase 2 tests use the window; menu steps return in phase 3" matches the code: `menu` is skipped, and `reference` posts `useLap` from the page.

---

# Phase 2 (kept from the earlier map)

**Gates**: 5/5 ready. **Verdict**: GO. Scouted at commit `74191f5`. Line numbers in this part are from before phase 2 was implemented. What was done differently is in `implementation-notes-phase-2.html`: vsync fallback not used, about 32 frames/s over Remote Desktop, `Overlay::releaseVr()` added, `menu` skipped, page height reduced.

## Phase 2: Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 13 modified files and no new ones, with the change for each. All were read; line numbers are below. Small gaps have a suggested choice under Risks. |
| Pattern familiarity | ready | Read `OverlaySlipAngleFrontRear.h`, `Overlay.h/.cpp`, `main.cpp`, `Layout.h/.cpp`, `StackLayout.h`, `PanelMessages.h/.cpp`, `Rows.h`, `ui/panel.html` and `tests/smoke.ps1`. |
| Dependency awareness | ready | Consumers of everything removed or changed were found with `rg` (see Dependencies). |
| Edge case coverage | ready | Concrete list below. The phase 1 contradiction about middle panels was settled in `implementation-notes-phase-1.html`: the literal `top` rules apply. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `smoke <case>`, `installer`, and the contract's `git grep`. |

## Phase 2: Key Patterns

### Phase 1 API to build on

- `Layout.h` - `Panel{id,show}`, `Stack{id,row,vr,top,panels,above(),below()}`, `Layout{stacks}`, `layoutFromJson/ToJson`, `findStack/findPanel`, `addStack/addPanel/setPanel/setLinedUp/movePanel/removePanel`. Operations return false and change nothing when impossible. `MAX_STACKS` 4, `MAX_PANELS` 5.
  - `setPanel()` already applies `keepsLinedUp()`. `setLinedUp()` accepts any mate, including the user's own name, so `main.cpp` must also check `canLineUp()`.
  - Ids are "largest + 1", so removing the newest panel or stack and adding another **reuses its id**.
- `Config.h` - `getValue()` (null when missing, inserts nothing) and `setValue()` (creates or repairs the section). `setInt/setFloat/setBool` throw unless the section already exists as an object; the getters create it.
- `PanelMessages.cpp:150-180` - the panel commands are already parsed. `cmd.at` is "new", "above" or "below"; `cmd.on` means "up" for `MovePanel`; `cmd.row` is the `Place`.
- JSON builders `addPanelJson`, `setPanelJson`, `lineUpPanelJson`, `movePanelJson`, `removePanelJson` exist and phase 3 needs them.

### `Overlay.cpp`

- `configChanged()` 266-317: returns early while disabled; reads placement 279-282; `getStack()` + `stackWindow()` 283-285; VR 288-314.
- `saveWindowPosAndSize()` 406-415. `nudgeVr()` 417-468 reads the config, not `m_vrPlacement`, because that is only loaded while the overlay is enabled.
- `windowProc` 38-106: `WM_MOVING` / `WM_SIZE` save only when `isUiEditEnabled()`. `SetWindowPos` inside `configChanged()` sends `WM_SIZE` synchronously, so a save can happen in the middle of `configChanged()`.
- `enable( true )` 129-227 creates the window at a default size; `configChanged()` then places it.

### `OverlaySlipAngleFrontRear.h`

- To remove: `isButton`, `onButton` 65-121, `readPlaces` 124-130, `buttonRect` 135-142, `choice` 144-152, `drawButton` 360-371, `m_trace`, `m_places`, `m_placeTraces`, `m_buttonPressed` 813-818. `getDefaultSize()` 242-245 loses its purpose.
- To keep: `referenceMenu()` 155-184 (an unused in-class static member gives no warning).
- `getStack()` 186-189, `canShowInVr()` 247-250, `canEnableWhileNotDriving()` 57-63: must read the config, because they are called before `onConfigChanged()` or while disabled.
- `onConfigChanged()` 252-270: compare with `Place ==`, reset with `Trace()`, then `resizeHistory( t, n )`.
- `onUpdate()` 321-357: draws from the members set in `onConfigChanged()`, not from the config. Keep that: a frame can be drawn during a resize. Gets the user's data once and passes it to each `drawPlace()`.
- `drawPlace()` 384-450 already does everything a panel needs, including the "Me - Slip angle" header. The empty-label case in `drawRow()` (560, 745) becomes unused.
- `DEFAULT/MIN/MAX_SCROLL_SPEED` (274-276) are used by `main.cpp`, including a `static_assert`.

### `main.cpp`

- `savePlace` 135-148, `carryOverStack` 151-170 and its call 303, `handleConfigChange` 176-193 (**vector by value today**), `buildPanelState` 268-292, creation 339-344, `setUiEdit` 362-395, rename 425-444, commands 493-570, hotkeys 586-632, deletion 641-643.
- `handleConfigChange()` callers: 371, 390, 422, 441, 482, 568, 626. All are in the main loop or the lambda it calls.
- The first call comes from the first status change (422), so stacks don't need creating before the loop.
- `ir_tick()` waits up to 16 ms (`iracing.cpp:379`), so an empty layout doesn't make the loop spin.

### `ui/panel.html`

- `inUse()` 321, `setValue()` 325, `sendOnChange()` 356 (re-renders after 1 s), `setText()` 189, `setOptions()` 217 with the `dataset.options` key check 265, blur handlers 390-392 (**attached once at load; new controls need them on creation**).
- `statusDetail()` 199-204 uses `s.places`. Sample state 403-424.
- Keep `id="mine"` and `data-overlay` on the switch: `toggles`, `move` and `import` use them.

## Phase 2: Dependencies

- `Overlay.h` virtuals - consumed by `OverlaySlipAngleFrontRear.h` and `OverlayDebug.h` (Debug builds only). `isButton()` / `onButton()` stay in the base class for phase 3.
- `Rows.h` `PLACE_IDS` - `main.cpp`, `OverlaySlipAngleFrontRear.h`, `PanelMessages.cpp:46,326`, `telemetry_tests.cpp:458,476,1110`. `countRows()` - the overlay, tests 544-550. `carryOver()` - `main.cpp:155`, tests 554-582.
- `Rows.h` `placeFromConfig`, `keepsLinedUp`, `canLineUp`, `validDriverName` - also used by `Layout.cpp` and `PanelMessages.cpp`. Keep.
- `PanelState::places` - `main.cpp:284`, `PanelMessages.cpp:323`, tests 434-461 and 1135-1142, `panel.html`.
- `driverEntries()` - `main.cpp:287`, the overlay's removed menu, tests 499-519.
- `placeCommandJson`, `lineUpCommandJson`, `PanelCommand::SetPlace`, `PanelCommand::place` - the overlay's removed menu, `main.cpp:499,556-564`, tests 471-497, 1110-1113, 2331, 2334.
- `PanelMessages.h` - included by `main.cpp`, the overlay, `LapImport` and the tests. **`ControlPanel.cpp` doesn't include it**, so `PanelMessages.h` may include `Layout.h` without clashing with the `struct Panel` at `ControlPanel.cpp:40`. This relaxes phase 1 risk 5; still never include `Layout.h` from `ControlPanel.h`.
- Config section `OverlaySlipAngleFrontRear` - also read by `TeamTelemetry.cpp:661`, `ReferenceLap.cpp:407`, `main.cpp:490` (geometry). Unchanged.
- `panel_showStackMenu()`, `panel_closedMenuWithClick()`, `MenuEntry` - without a caller in this phase; keep for phase 3.
- No project file changes: `Layout.*` is already in both `.vcxproj` files.

### Phase 2: Contract grep `Place_|StackedTeammates` in `*.cpp`, `*.h`, `ui/`

All hits at that time: `OverlaySlipAngleFrontRear.h:128`; `Rows.h:155` (a comment); `main.cpp:137,153,159,166,499,561,563`; `tests/telemetry_tests.cpp:901-903`.

### Phase 2: Tests

`tests/telemetry_tests.cpp`:
- 434-461: `places` in the state; line 467 expects exactly 14 top-level keys. Replacing `places` by `stacks` and `canAddStack` makes 15.
- 471-497 `test_place_command`: remove; add a check that the old `place` command, and `lineUp` with `place`, are rejected.
- 499-520 `test_driver_entries`: use a list of `Place`. 522-552: keep the `placeFromConfig` part, remove `countRows`. 554-582 `test_carry_over`: remove.
- 1110-1113, 1131-1142: `lineUp` and `linedUp` in the state.
- 2331, 2334: `c.place`. 2397-2407: `suite places`; `test_graph_values`, `test_packet_rows` and `test_largest_packet` stay.

`tests/smoke.ps1`:
- `$Places4` 21, `Set-Places` 963, `Get-Places` 976, `Wait-Rect` 984 (assumes exactly one overlay), `Get-MovingRows` 989 (uses `[0]`), `Get-Choices` 1396, `Get-LinedUp` 1401, `Get-Drivers` 1405 (`driver-below2`), and the `ValidateSet` at line 5.
- `Test-Toggles` 674, `Test-Status` 712 (needs a layout for `Get-Drivers`; the lists lose their leading `Off|`), `Test-Window` 748 (expects one overlay in Move & resize at 767 and 771), `Test-Move` 921, `Test-Places` 997, `Test-Graphs` 1120, `Test-LineUp` 1195 (menu step 1228), `Test-Menu` 1288, `Test-Choices` 1413, `Test-Reference` 1504 (menu steps 1558-1574).
- `settings`, `import` and `vrlayer` need no layout.
- `TopCenter()` reads only y 0-3, above the header at y 5-33, so the new header on the user's slip panel doesn't disturb `lineup` and `reference`.

`tests/sim-pc.sh` lists the cases three times (lines 3, 7, 15); `tests/sim-pc.ps1:5` once.

## Phase 2: Conventions

As in phase 1, plus:

- **Overlay header style**: the drawing half of `OverlaySlipAngleFrontRear.h` has no spaces inside parentheses; the upper half does. Match the surrounding part.
- **Threading**: only the main thread touches `g_cfg`, the layout, overlays and picojson.
- **Invalid commands**: `printf( "Ignored an invalid window command: %.200s\n", ... )`; smoke tests search the log for that text.
- **Page**: names through `textContent` only; "change", not "input"; no external resources (CSP).
- **Smoke**: `Wait-Until` for anything asynchronous, `$script:flip` once per case, PowerShell 5.1, ASCII only (odd characters through `[char]`), `$LapsSetting` in every config used with `FakeSim`.
- **Docs**: README, installer README and CLAUDE.md belong to phase 3.

## Phase 2: Edge Cases

- Layout: empty; first stack removed while others remain; stack or panel id reused; the same panel id moving to another stack between two states (sent at most every 250 ms).
- Commands: unknown panel, fifth stack, sixth panel, first up, last down, `lineUp` for the user or the reference lap, several commands in one frame.
- `at:"new"` while Move & resize is already on (`setUiEdit( true )` returns early), and while the "Show panels" switch is off (the new panel stays invisible).
- Config: `Layout` of the wrong type, `stacks` missing, a broken file during Move & resize, stack order changed by hand.
- Geometry: negative `above()` or `below()`; panels added while Move & resize is on (window resizes and saves itself); height not divisible by the number of rows.
- Visibility: off track, stacks with a mate stay and the others hide; the switch and hotkey act on all stacks; an overlay disabled and enabled again during Move & resize.
- Rename of the user: panels in every stack change, and `linedUp` is reset by `setPanel()`.
- Debug build: `OverlayDebug` is in the same vector and isn't a stack.

## Phase 2: Risks

1. **Writing placement must be read-modify-write.** `saveWindowPosAndSize()` knows only the row. If it writes a placement built from `m_vrPlacement`, stacks other than the first get default VR values, because `m_vrPlacement` is loaded only when `canShowInVr()`. Start from `readPlacement()` and replace only the row; in `nudgeVr()` only the VR part.
2. **A stack that is no longer first keeps its publisher.** `configChanged()` deletes `m_vr` only inside `if( canShowInVr() )` (288-314). Normal operations never reorder stacks, but an edited file can. Also delete `m_vr` when `canShowInVr()` is false, and do that before another stack creates one: two publishers on one mapping break the picture.
3. **`OverlayDebug` in the vector.** `syncStacks()` must skip or keep apart what isn't a stack. `getName()` is now the same for all stacks, so it can't identify them.
4. **Base `readPlacement()` and defaults.** The getters insert missing keys. Reading VR keys unconditionally would add `vr_*` to `OverlayDebug`'s section; keep that behind `canShowInVr()`.
5. **Order for new instances.** `enable`, `configChanged()`, then `enableUiEdit( true )`, or a new window saves the wrong position. `enableUiEdit()` also calls `update()`.
6. **Page width.** The window's client area is 560 px and `main` has 24 px padding, so 512 px remain. Two 144 px selects, "Lined up", three icon buttons and gaps come to about 510 px, with no space for a scrollbar or row label. Narrow or wrap the controls. A manual check in a narrow window is part of the spec.
7. **Page height.** The client area is 884 px high (`ControlPanel.cpp:35`). `Test-Move` asserts that the page fits without scrolling (line 931) and will now have two stacks. Four stacks of five can't fit, so scrolling must work. If two stacks don't fit, make the layout compact or limit the assertion to a small layout, and report it. `ControlPanel.cpp` isn't in the spec's file list.
8. **The toggle hotkey in smoke.** `PostHotkey()` finds the main thread through an overlay window, and none exists while the overlays are hidden. "Real toggle hotkey" suggests `keybd_event`; otherwise remember the thread id while a window exists. `Hotkey::SlipAngleFR` is id 1.
9. **120 s limit per smoke case** (`sim-pc.ps1`, `Invoke-Smoke`). `stacks` does more than `places`, with restarts. Keep waits short; raise the limit only if needed, and say so.
10. **PowerShell 5.1 arrays.** Single-element arrays unroll in a pipeline. Build `stacks` and `panels` with `@( )` and check the JSON for one stack with one panel. `ConvertTo-Json` needs `-Depth 32`.
11. **Four windows, four `Present( 1, 0 )`.** The packet rate must be measured in `stacks`; the spec gives the fallback (sync interval 0 for all but the first enabled overlay).
12. **VR in this phase follows only the first stack.** Off track, if the first stack has no mate, nothing shows in VR even when a later stack is visible on the desktop. Accepted by the spec until phase 4.
13. **Wording.** `STATUS` in `panel.html` says "Your overlay is showing" on track even with an empty layout. The spec only adds the "Nothing is on screen yet" line; adjust the status text or accept it. `status` and `stacks` check exact texts.
14. **Middle panels.** Adding or removing in the middle of a stack moves the panels on one side by one row (phase 1 decision). Smoke checks for "stays put" should use the first or last position, as the spec's `stacks` case does.
15. **Shared test machine.** Smoke cases use John's desktop and refuse to start while iRacing or the app is running.

Decision log: no logged decision's reason is contradicted by the code.

---

# Phase 1 (kept from the earlier map)

**Gates**: 4/5 ready. **Verdict**: GO. Scouted at commit `4db782a`. Line numbers in this part are from before phase 1 was implemented.

## Phase 1: Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 2 new files and 9 modified ones, with signatures, the JSON format and the exact `stackVr()` condition to change; all modified files exist and were checked. |
| Pattern familiarity | ready | Read `Rows.h`, `StackLayout.h`, `PanelMessages.h/.cpp`, `Config.h/.cpp` and the matching tests in `tests/telemetry_tests.cpp`. |
| Dependency awareness | ready | Consumers of `stackVr`, `PanelCommand`, `parsePanelCommand` and `Config` were found with `rg` (see Dependencies); the changes are additive. |
| Edge case coverage | not-ready | A concrete list exists (below), but the spec's rule "every panel that stays keeps its rectangle, for each operation and position" can't hold when inserting into or removing from the middle of a stack (see Risk 1). |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` and `smoke places`; the Sim PC answered over SSH with an active desktop session and neither iRacing nor the app running at scouting time. |

## Phase 1: Key Patterns

- `Rows.h` - pure header-only code, no iRacing/overlay/config dependency.
  - `Place` = `graph`, `who`, `name`, `linedUp` (default true). `operator==` **ignores `linedUp`**, so round-trip tests must compare it separately.
  - `placeFromConfig( map<string,string> )` returns `Place()` (empty `graph` = off) for anything invalid. For `me` and `reference` it drops `name` and leaves `linedUp` true.
  - `keepsLinedUp( before, after )`: same `who` and `name`. `validDriverName()`: 1 to 128 bytes.
- `StackLayout.h` - `RowRect {x,y,w,h}`, `MIN_ROW_HEIGHT = 30`, `stackWindow()`, `stackRow()`, `stackVr()`.
  - The early return to change is `if( above + below == 0 ) return p;` in `stackVr()`. It becomes `above == 0 && below == 0`. (Done in phase 1.)
  - `stackWindow()` and `stackRow()` already work with a negative side, as long as `above + 1 + below >= 1` (the panel count, so never 0 for a valid stack).
- `VrPublisher.h:9-18` - `VrPlacement` defaults: posX 0, posY -0.25, posZ **-0.6**, yaw 0, pitch 20, widthM **0.3**, heightM 0 (follow the window's aspect). The spec's JSON sample shows other values (-0.8, 0.4); it is a sample, not the defaults.
- `Overlay.cpp:288-297` - how placement is read today, including `max( 0.02f, vr_width )`. `Overlay.cpp:417-460` - nudge clamps: yaw/pitch +-90.
- `PanelMessages.cpp` - `getStr`, `getBool`, `getFloat`, `getIndex`, `getPlaceId`, then an `if/else if` chain on `cmd` in `parsePanelCommand()`. It fills a local `PanelCommand c` and assigns `out = c` only on success; a test checks that `out` is untouched on failure.
  - `getIndex()` accepts whole numbers 0 to 100000 and rejects strings and fractions. For `panel`, use it and also require > 0.
  - Builders (`placeCommandJson`, `lineUpCommandJson`, `useLapCommandJson`) fill a `picojson::object` and `serialize()` it.
  - `PanelMessages.h` documents every accepted command in the comment above `parsePanelCommand()`; add the new ones there.
- `Config.cpp:187-253` - `getStringMap()` is the pattern for `getValue()` (find, check `is<picojson::object>()`, insert nothing). `setString()` is the pattern for `setValue()`: `getOrInsertValue( component, key ) = v`, which also replaces a section that isn't an object.

## Phase 1: Dependencies

- `StackLayout.h` `stackVr()` - consumed by `Overlay.cpp:372` (publish) and `tests/telemetry_tests.cpp:829`. Today both sides are always >= 0, so the new condition gives the same result for existing callers.
- `StackLayout.h` `stackWindow()` / `stackRow()` - consumed by `Overlay.cpp:284,371,408,442`, `OverlaySlipAngleFrontRear.h:139,327` and the tests. No change needed.
- `PanelMessages.h` `PanelCommand` / `parsePanelCommand()` - consumed by `main.cpp:495-570` and the tests.
  - `main.cpp:498-499`: a `lineUp` with `panel` has an empty `place`, so `canLineUp()` is false and the command is ignored and logged. Correct for this phase.
  - `main.cpp:536-568`: the new command types would reach the final `else`, match no `case`, then save and reload the config. Nothing sends them in phase 1, so this is harmless and `main.cpp` need not change.
- `Config.h` - included by the app and tests; two added public methods affect no caller.
- `Layout.h/.cpp` - new; used only by the tests until phase 2.
- `iron.vcxproj` (ClCompile 154-171, ClInclude 172-196), `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` (ClCompile and ClInclude groups, `..\` prefix) - files are listed by hand. The test project already compiles `Config.cpp` and `PanelMessages.cpp`.

## Phase 1: Conventions

- **Naming**: PascalCase files and types, camelCase functions, `UPPER_CASE` constants, `m_` members.
- **Style**: `#pragma once`; spaces inside parentheses; braces on their own line; 4 spaces; short comments that explain why. LF line endings. `iron.vcxproj.filters` starts with a BOM: keep it.
- **Imports**: quoted includes from the repo root; tests use `../`.
- **Error handling**: pure code returns false, or an empty/default value, and doesn't log; the caller logs. Check `is<>()` before every `get<>()`, because a mismatch throws.
- **Types**: plain structs with default members. `PICOJSON_USE_RVALUE_REFERENCE=0` and `NOMINMAX` are set in both projects.
- **Testing**: one console exe, `static void test_*()` functions with `CHECK(cond)`, called from `wmain()`. A suite saves `g_failures` before its tests and prints `suite <name>: ok` only if it is unchanged. The text must be exactly `suite layout: ok`.
- **Config in tests**: in memory only; never call `g_cfg.save()` or `load()`.
- **VR geometry test to reuse**: `test_stack_vr()` turns a row's center by -pitch about x, then yaw about y; `sameRect()` is just above it.

## Phase 1: Edge Cases

- Reading: `stacks` null or not an array; entries, `panels` or numbers of the wrong type; unknown graph; mate without a name; duplicate or non-positive ids; fractional or huge ids; no valid panels; a 5th stack; a 6th panel.
- Numbers: clamp as `double` before casting to `int`, because casting an out-of-range double is undefined. `x`, `y`, and upper limits for `w`/`h` have no clamp in the spec; choose sane ones, since `stackWindow()` multiplies `h` by the row count and `top`.
- Ids: "largest + 1" overflows at `INT_MAX`, and the parser rejects ids above 100000. Skip larger ids when reading.
- Operations: unknown id, 5 panels, 4 stacks, first panel up, last panel down, last panel removed (removes its stack). Each impossible one leaves the layout unchanged.
- Geometry: the anchor row without a panel; all panels above or all below it; `top` of 1 with 1 panel (`above = -1`, `below = 1`, sum 0: the old early return fails here).
- `addStack()`: 4 stacks on 1920x1080, a screen smaller than 800x200, stacks partly off screen, and the fallback spot kept on screen.
- `lineUp` with both `place` and `panel`: not specified; decide on one and test it. (Decided: rejected. Since phase 2, `place` is ignored like any unknown key.)

## Phase 1: Risks

1. **Spec contradiction about panels that stay.** The spec and contract goal 4 say adding or removing never moves the panels that stay, "for each operation and position". Rows are contiguous, so that is impossible in the middle of a stack. Following the literal `top` rules gives:
   - Add above panel P: P and everything below it stay; panels above P move up one row.
   - Add below P: P and everything above it stay; panels below P move down one row.
   - Remove the first or last panel: all others stay. Remove a middle one: panels above it stay, those below move up one row.

   Implemented and tested that way; the deviation is in `implementation-notes-phase-1.html`.
2. **Two-decimal numbers.** `picojson.h:504` writes fractions with 2 decimals by default. Tests that go through JSON text must use values with at most 2 decimals, or a tolerance. Passing a `picojson::value` through `g_cfg` in memory doesn't round, so test serialized text too.
3. **Non-finite numbers.** `picojson::value( double )` throws `std::overflow_error` for NaN and infinity (`picojson.h:249-264`), and parsing `1e999` throws too. `layoutToJson()` must not pass on a non-finite float.
4. **`posX` comparison in `addStack()`.** `1.1 x widthM` isn't exact in float and changes slightly after a save and reload. Compare with a small tolerance.
5. **Name clash.** `ControlPanel.cpp:40` has its own `struct Panel` in an anonymous namespace. It includes neither `Layout.h` nor `PanelMessages.h`. Keep `Layout.h` out of `ControlPanel.h`. (Updated in phase 2: including it from `PanelMessages.h` is fine.)
6. **Dropped data.** Unknown keys and skipped entries are lost on the next save. The spec accepts this.
7. **Shared test machine.** Smoke cases need John's logged-in desktop and use it; they refuse to start while iRacing or the app is running. No local compiler exists on the Mac, so each check is a round trip over SSH.
