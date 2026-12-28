# Context Map: panel-layers

**Phase**: 3 (extends the maps of phases 1 and 2, which are kept below)
**Gates**: 5/5 ready
**Verdict**: GO

Read-only scout of `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-metrics-palette` (branch `feat/metrics-palette`, HEAD `8c82ad6`, phases 1 and 2 committed). Nothing was built or run, and the Sim PC was not contacted. Line numbers in the phase 3 sections are from HEAD.

## Gates

| Gate | Phase 1 | Phase 2 | Phase 3 | Evidence for phase 3 |
| --- | --- | --- | --- | --- |
| Scope clarity | ready | ready | ready | Every file is named, and every remaining use of the bridge was found by search (list below). `Layout.h/.cpp` probably need no change. |
| Pattern familiarity | ready | ready | ready | Read `showMenu()` and its parts, `fillMenu()`, `dropMetric()`, `setMate()`, `metricName()`, the command builders, `Test-Menu` and its helpers. |
| Dependency awareness | ready | ready | ready | The bridge is used only by the menu, one `case` in `main.cpp`, the parser and the unit tests. The page no longer uses it. |
| Edge case coverage | ready | ready | ready | Concrete list below. |
| Test strategy | ready | ready | ready | `tests/sim-pc.sh smoke menu` as the inner loop, then the spec's validation commands. How long `menu` takes now is unknown; see Risks. |

# Phase 3

## Key Patterns

- `OverlaySlipAngleFrontRear.h:133-199` - the menu today.
  - `entry()` 134: a label and a command; an empty command is a disabled line.
  - `choice()` 143, `driverMenu()` 152, `graphMenu()` 166: go, together with their `PanelShow` use.
  - `showMenu()` 176-199: static, reads the layout itself, already has `canAdd`, `first`, `last` and `only`. "Add above" to "Remove" can stay as they are.
  - `referenceMenu()` 202: stays. It shows how to build children with a lambda, and sets its own `separatorBefore`.
- `ControlPanel.h:22` `MenuEntry` and `ControlPanel.cpp:456` `fillMenu()` - recursive, so three levels ("Add to foreground" > driver > graph) work without a change. It escapes `&`. `radio` counts only on an entry that is checked and has a command.
- `Layout.cpp:493` `dropMetric()` - returns a `DropResult`; `Done`, `WentToBack` and `Promoted` changed the layout. The screen size is used only for `NewStack`, so any numbers do for Front, Back and Remove. A successful try changes its argument: give it a fresh copy each time.
- `Layout.cpp:471` `setMate()` - refuses a person who is in the other slot. Trying it on a copy gives the disabled entries. The slot's own person returns true, so the checked entry can have a command.
- `PanelMessages.h:139-140` - `dropMetricJson( metric, from, at, panel )` and `setMateJson( slot, name )`, slot 0 or 1.

  | Choice | Command |
  | --- | --- |
  | Add | `dropMetricJson( m, 0, "front" or "back", id )` |
  | Move | `dropMetricJson( m, id, "back" or "front", id )` |
  | Remove | `dropMetricJson( m, id, "remove" )` |

- `Rows.h:215` `metricName( m, layout.mates )` - the title's function, so use it for the metric entries. Leave out `note` and `scale`. `GRAPHS` (`Rows.h:50`) is in menu order.
- `ui/panel.html:686-691` - the page's texts "Me", "Reference", "Teammate 1 (Austin)", "Teammate 2" and "Nobody yet". C++ has no function for the teammate label with its slot number yet.
- `main.cpp:403` - `peopleEntries( team_names(), layout, team_myName() )`, the people list for both teammate menus. The user's own name is labeled "X (relay)".
- `tests/smoke.ps1`
  - `Open-Menu` 1106 (needs rows 120 high), `Select-Path` 1112, `Get-MenuText` 1129, `[Win]::MenuItems` 313 (`*` = checked, `-` = disabled or a separator).
  - `New-Stack` 960 takes `'slip me + speed mate1 / slip reference'`; `Get-Layout` 990 and `Get-Mates` 1003 read it back.
  - `Send-Ignored` 1038 checks that a command is refused, logged and changes nothing.
  - `Test-Menu` 2187-2353.

## Dependencies

**What goes with the bridge**

| Where | What |
| --- | --- |
| `PanelMessages.h` | `PanelShow` 18, `SetPanel` in the enum 22, `show` 28, "SetPanel" in the comment 31, `DriverEntry` 44-45, the `setPanel` line 109, `setPanelJson()` 136, `driverEntries()` 154-155, `panelShow()` and `setPanelShow()` 157-161 |
| `PanelMessages.cpp` | `getShow()` 50, the `setPanel` branch 171-176, `setPanelJson()` 294, `driverEntries()` 364, `panelShow()` 373, `setPanelShow()` 380 |
| `main.cpp` | `case PanelCommand::SetPanel` 162-164, and `SetPanel` in `isLayoutCommand()` 192 |
| `OverlaySlipAngleFrontRear.h` | `choice()`, `driverMenu()`, `graphMenu()` |
| `Layout.h`, `Layout.cpp` | Nothing found that only the bridge used. |

**What stays**: `peopleEntries()`, `heardFromMate()` (menu and state), `PersonEntry`, `validDriverName()`, `addPanel` / `movePanel` / `placePanel` / `removePanel`, and `who == "mate"` in `convertOldLayout()` (`Layout.cpp:185`), which reads old settings. `rowSource()`'s `linedUp` parameter also stays: the user's own relayed data is live.

**Unit tests that must follow** (`tests/telemetry_tests.cpp`)

- `test_driver_entries()` 558: rewrite it for `peopleEntries()`. Keep the cases for names heard, only in a slot, the user's own and rejected ones.
- `test_panel_show()` 589 and its call at 3770: remove.
- `test_layout_commands()` 2770: the `shows` lambda 2773, and `setPanel` at 2777-2782, 2803, 2813, 2814.
- Rejected commands, around 391: add a formerly valid `setPanel` under "Of versions with one graph in each panel". `lineUp` is there already.

**Smoke cases**

- `menu`: the old texts "Driver", "Graph" and "My relayed data" are at about 2215, 2229-2236, 2241-2243, 2293, 2328, 2341.
- `choices` 2488-2489: `lineUp` is checked. The `setPanel` check uses an invalid graph; change it to a command that used to be valid, such as `graph: 'brake'`.
- `reference` 2569-2582 uses only the "Reference lap" submenu, which doesn't change.
- `Open-Menu` and `Select-Path` are shared with `reference`; the tray checks in `update` use `Get-Menus` and `MenuItems`.

## Conventions

As in phases 1 and 2. For this phase:

- **Menu code** uses the `f( x )` spacing, `static` functions and short comments that say why. Entries are finished trees; the window thread only queues the chosen string.
- **Below C++17**: no structured bindings, `std::optional` or `if` with an initializer.
- **Smoke**: write `Log 'suite menu-metrics: ok'` after the new steps, like `Log 'suite lineup-metrics: ok'` (2171). The contract greps for that exact line. Failing test first; `$script:flip` stays before the first real assertion.
- **Docs**: plain words and short sentences for drivers. Rewrite what is outdated instead of adding to it. The installer README is plain text of about 80 columns.

## Edge Cases

- A panel with 1 + 0: "Move to background" is `NeedsForeground`, so disabled. "Remove" takes the whole panel away, unless it is the only one (`LastMetric`, disabled).
- 1 + 1 or 1 + 2: moving the front one back, or removing it, promotes the first background metric (`Promoted`), so it is possible.
- 3 + 2: every "Add" choice for a new metric is disabled. A metric already in the panel's other row counts as a move in `dropMetric()`; the result can still be `Full`.
- `WentToBack` counts as impossible for "Add to foreground" and for "Move to foreground", although `dropMetric()` does it. With a clash and a full background the result is `Clash`.
- "Add to background" is allowed for a graph that is in front for the same or another driver, but not for the same metric twice. With the panel's only front metric it is refused.
- Inputs clashes with Throttle, Brake and Steering in front.
- Empty slots: "Slip Angle (Teammate 2)", "Teammate 2" and "Nobody yet" checked. Metrics for an empty slot can still be added.
- Names with `&`, quotes and other letters, and up to 128 bytes. The user's own name as a teammate shows as "X (relay)" in the list.
- No team key, or nobody heard from: the disabled lines "Team sharing isn't set up on this PC" and "No teammates heard from yet" go in both teammate menus. "Nobody yet" and people already in a slot are still listed.
- The panel disappears or the slots change while the menu is open: the command is ignored and logged, or applies to whoever is in the slot by then.
- The window is closed, or WebView2 is missing.

## Test Strategy

1. Change `Test-Menu` to the new texts and see it fail: `tests/sim-pc.sh smoke menu`.
2. Build the menu, run it again, and look for `suite menu-metrics: ok`.
3. Remove the bridge: `tests/sim-pc.sh build`, then `unit` (`suite metrics: ok` and `suite window-size: ok` must still be there).
4. `tests/sim-pc.sh smoke menu choices reference`, then `smoke all`.
5. `bun test tests/panel-rules.test.js` and `tests/sim-pc.sh installer`.

The Sim PC needs John's desktop session, with iRacing and the app closed.

## Risks

**Menu**

- **The spec contradicts itself on one text.** The tree shows "Slip Angle (Reference)" for a background metric; the bullet says "Slip Angle (Reference), background". Follow the bullet, which gives the reason.
- **Tell `WentToBack` apart.** `changeLayout()` accepts all three successful results. If the menu does the same, "Add to foreground" would silently put a metric behind.
- **A grayed driver isn't there by itself.** If all nine graphs are disabled, the driver entry still opens a submenu. That fits the spec; `fillMenu()` can't gray an entry with children.
- **Trying is cheap but not free**: 2 rows x 4 drivers x 9 graphs = 72 tries, each on copies of the layout, on the main thread. The existing check that packets and curves continue runs only after the menu is open, so it says nothing about opening it.

**Smoke test**

- **120 seconds** (`tests/sim-pc.ps1:202`), including two app starts. `menu` already opens more than 25 menus and has fixed waits. If it has to be split, `suite menu-metrics: ok` must still come from `smoke menu`; move the older steps (closing menus, new stacks) to the new case instead. A new case must be registered in `smoke_cases` (`tests/sim-pc.sh:9`), the `ValidateSet` (`tests/smoke.ps1:5`) and the `switch` near the end.
- **Disabled choices in submenus**: no helper reads a submenu without choosing something. `Select-Path` fails on a disabled label, because it only removes `*`. `Get-MenuText` sends Escape once, which closes only one level.
- **Exact texts**: `Select-Path` takes the first line with a label, so a panel's own metric must have a unique text in the setup.
- **Title widths**: test panels are 200 pixels wide, so check the settings (`Get-Layout`), not the title.

**Documents**

- **Conversion.** Both READMEs say panels from earlier versions "aren't carried over" (`README.md:78`, `installer/README.txt:77-78`). Phase 1 now converts panels from versions with stacks; teammates beyond the first two are left out.
- `README.md`: 50 (one graph for one driver), 53 (choosing in a panel's label), 55 (dragging), 57 (the menu's contents), 61-69 (graph names are now "Slip Angle", "G-Forces", "Lap Delta", "Yaw Rate"), 72 ("My relayed data"), 73 (switching Lined up off), 82 ("Reference lap" as the driver).
- `installer/README.txt`: 48, 52-57, 59-61, 64-69, 77-78, 81.
- `SLIP_ANGLE_FRONT_REAR.md`: 50-60. Values in the code: front fill 75% (`BALANCE_FILL_OPACITY`, 273); behind it only a 25% fill in `#f09a45` and `#6398ee`, whatever the settings say (`drawSlip()`, 649-680).
- `CLAUDE.md`: 33 (smoke cases: `palette` and `metrics` are missing, plus a new one if `menu` is split), 37, 89, 91, 92 (the page's editor), 123, 125, 126, 129, 130. New: `dropMetric()` with `testdata/metric_drops.json` and its copy on the page, `WindowSize.h` and the `windowSize` command, `bun test tests/panel-rules.test.js`.
- **Hits that are right**: "Slip angle" is a normal term in `SLIP_ANGLE_FRONT_REAR.md`, and "lined up" stays as an explanation. Only the choice goes.

**Branch**

- **`main` is still three commits ahead** (#35, #36, #37). They change `CLAUDE.md`, `SLIP_ANGLE_FRONT_REAR.md`, the overlay's green zone, `tests/smoke.ps1`, `tests/sim-pc.sh` and `tests/sim-pc.ps1`, and add `tests/check.sh`. Expect conflicts, also in the documents of this phase. Merging isn't part of it. Don't describe `tests/check.sh` or `green_zone_col` here: this branch doesn't have them.
- `context-map.md` and the implementation notes of phases 1 and 2 are untracked.

**Decision log**: no logged decision contradicts the code.

# Phase 2 (done, commit `8c82ad6`)

Kept from the earlier scout and shortened where the work is done. Line numbers in this part are from before phase 2.

## Outcome (from the implementation notes)

- Messages are in `#note` (`role="status"`), a line under the metrics in the palette.
- "No teammates heard from yet" is kept beside the list of people, on the Teammate tabs.
- Each teammate has a list of people of their own (`person1`, `person2`); only one is visible.
- Sample curves are shifted and scaled a bit for each driver; colors and opacities are the overlay's.
- Removing a metric announces only "X removed", also when another one moves up.
- Three panels no longer fit without scrolling; `move` checks that only the list scrolls.
- Only the side of the window that the user changed is saved. A window closed partly off the screen is moved back onto it.
- Settings are at most 720 pixels wide.
- `metrics` allows a few gray pixels in its check for wrapping, which failed by chance.
- `tests/sim-pc.ps1` needed no change.

## Key Patterns

- `Layout.cpp`, `dropMetric()` - the rules, copied to the marked part of `ui/panel.html`. Order for front/back: unknown panel is Invalid; already in that row, or anywhere in the target when it comes from another panel, is AlreadyHere; take from target and source; clash goes to back (WentToBack); back with an empty front promotes the first back metric (Promoted) or is NeedsForeground; row full is Clash after WentToBack, else Full; push. New stack and above/below check their limit first, then take from the source. Last: the source panel promotes (the result becomes Promoted only if it was Done) or is removed, or LastMetric.
- `testdata/metric_drops.json` - the cases for both: `name`, `before`, `mates`, `drop` (`graph`, `who`, `at`, optional `panel` and `from`), `result`, `after`.
- `mockup/metrics-palette.html` - look, texts and drag behavior.
- `ControlPanel.cpp` - window style, size, `wndProc`, `createWindow()`, `showWindow()`, `queueCommand()`.
- `WindowSize.h` - pure code for the size, like `StackLayout.h`.
- `PanelMessages.cpp` - one branch per command; `getIndex()` accepts only whole numbers from 0 to 100000.
- `main.cpp` - `windowSize` has its own branch: it saves without `handleConfigChange()`.

## Dependencies

- `ui/panel.html` is embedded by `app.rc`; its only other users are the smoke tests, by element ids: `stack-N`, `panel-N`, `addAbove-N`, `addBelow-N`, `addStack`, `up-N`, `down-N`, `remove-N`, `mine`, `move`, `moveHint`, `teammate`, `outdated`, `noMates`, `reference`, `editor`, `tabPanels`, `tabSettings` and the import and settings ids. Keep them.
- `state.people`, `state.mates`, `front` and `back` feed the page. The old `graph`, `who`, `name` and `drivers` are gone from the state.
- `panel_start()` has one caller in `main.cpp`, after the settings are loaded.

## Conventions

- **Page**: camelCase, element ids `kind-id`, `UPPER_CASE` constants, double quotes, 4 spaces. Elements are created once and updated only on a change. Never `innerHTML`; names only through `textContent`.
- **Focus**: a control in use isn't rewritten, and the focused element isn't moved.
- **Commands** go through `send()`. After an optimistic change the page returns to the app's state after 1000 ms.
- **CSP**: inline script and style only, nothing loaded.
- **Threads**: the window thread never touches `g_cfg`; the size goes through the command queue.

## Edge Cases

- Rules: all cases of the table; the source is the target; an unknown graph or driver; a panel that is gone.
- Drag: a panel is removed or a state arrives during it; blur, Escape, pointercancel; release outside the window; scrolling with the mouse still; a new metric dropped back on the palette.
- Full stack or layout: a drop is refused with its reason.
- Names: 32 characters in five chips, markup, quotes, an empty slot.
- Size: nothing saved, damaged numbers, larger than the screen, a screen smaller than the smallest size, 96 to 192 dpi, another monitor, minimized, closed and opened again, no WebView2.

## Risks that still apply

- **The marked rules on the page must match `Layout.cpp`.** Change both and the table together.
- **Real-mouse panel drags** must press on the plot, not on a chip or drop spot.
- **`at: "new"`** also turns Move & resize on, so smoke tests must switch it off afterwards.
- **The one-second reset** on the page also runs if another drag has started by then.

# Phase 1 (done, commit `0fe8c00`)

Kept from the earlier scout. Line numbers in this part are from before phase 1.

## Outcome (from the implementation notes)

- A panel's only metric dropped directly above or below itself: `AlreadyHere`; in a full stack `TooManyPanels`.
- A background metric dragged to a foreground where it clashes: `WentToBack`; with two there it becomes the last one.
- Above and Below are next to any given panel, not only at the ends of a stack.
- The conversion returns false if no old panel was valid.
- Bridge (goes in phase 3): `setPanel` is refused if the metric is already in the background; a third teammate replaces Teammate 1.
- Slip has no center line any more (`graphHasCenter("slip")` is false).

## Key Patterns

- `Layout.cpp` - pure operations return false and change nothing when impossible. `locate()` finds a panel; `newPanel()` gives ids; `addStack()` finds a free spot and VR column; `addPanel()` does `top--` for above; `removePanel()` does `top++` when the first panel goes, drops an empty stack and refuses the only panel.
- `layoutFromJson()` / `layoutToJson()`: skip bad entries, never throw, keep the first of duplicate ids; `putNumber()` leaves out non-finite numbers.
- `Rows.h` - `GRAPHS`, `graphLabel()`, `graphHasCenter()`, `graphNeedsExtra()`, `graphValues()`; not for slip. `smoothed()` and `gapAreas()` are used for background slip as they are.
- `PanelMessages.cpp`, `parsePanelCommand()`: one branch per command, writes `out` only on success. `getPanelId()` takes the key's name; `getIndex()` fits `slot`.
- `main.cpp` - `changeLayout()` and `isLayoutCommand()`. The poll loop saves, applies, and for `cmd.at == "new"` selects the last stack and turns Move & resize on.
- `OverlaySlipAngleFrontRear.h` - drawing, histories and `onConfigChanged()`. One transform and one clip per panel.
- `mockup/metrics-palette.html` - `clash()` and `drop()`, the reference for the rules.
- `tests/telemetry_tests.cpp` - `CHECK()`; suites compare `g_failures` before and after and print `suite x: ok`. Test data through `TESTDATA_DIR`. Layout helpers: `panelLayout()`, `oneStack()`, `layoutText()`, `reread()`, `layoutFromText()`.
- `tests/smoke.ps1` - `Test-Graphs` drives all graphs in four stacks and swings one channel at a time. `New-Stack`, `Get-LayoutJson`, `Set-Layout`, `Get-Layout`, `Get-Centers`.

## Dependencies

- `Rows.h` graph labels -> menu, panel titles, the page's own copy, smoke texts (case-sensitive `-ceq`).
- `layoutFromJson()` -> `readLayout()` and unit tests. `readLayout()` / `writeLayout()` -> `main.cpp` (`changeLayout`, `syncStacks`, `selectStack`, `selectNextStack`, `buildPanelState`, rename, new stack) and the overlay (`canEnableWhileNotDriving`, `showMenu`, `getStack`, `readPlacement`, `writePlacement`). `writeLayout()` writes `mates` as well.
- `orStartLayout()` -> `readLayout()`, unit tests.
- `splitPanel()` / `placePanel()` keep whole panels.
- `team_row()` -> only the overlay. It calls `rowSource()`, which keeps its `linedUp` parameter: the user's own name needs live data, and `test_row_source()` uses it.
- State JSON -> `ui/panel.html`.

## Conventions

- **Naming**: camelCase functions, PascalCase types, `m_` members, `g_` globals, `UPPER_CASE` constants, `team_` / `laps_` / `panel_` module prefixes. PowerShell: `Verb-Noun`, cases `Test-X`.
- **Imports**: quoted relative includes, `#pragma once`. `Rows.h`, `Layout.*` and `PanelMessages.*` must stay free of overlay, iRacing and window code, because the tests compile them.
- **Error handling**: pure code returns false or an enum and leaves its output alone; `HRCHECK()` for DirectX; ignored commands are logged through `loggedCommand()`.
- **Types**: plain structs with defaults, `std::string` as UTF-8, few abstractions. Built below C++17 except `Garage61File.cpp`: no structured bindings or `std::optional`.
- **Formatting**: `Layout`, `Rows`, `PanelMessages` and `main.cpp` use `f( x )` spacing; the drawing part of the overlay uses `f(x)`. Comments are short and say why.
- **Threads**: `g_cfg`, picojson, layout and team state only on the main thread.
- **Testing**: failing test first. Unit tests in one file, called from `wmain()`. Smoke assertions go through `Assert` / `Wait-Until`; `$script:flip = [bool]$ForceFail` before the first real assertion makes `SMOKE_FORCE_FAIL=1` work. Suite lines go through `Log`.
- **Simulated sessions**: every config used with `FakeSim` needs `$LapsSetting`, or laps go to John's real folder.

## Edge Cases

- Metrics: 0, 1, 3, 4 in front; 2 and 3 behind; repeated in one row or across rows; clashing in front; Inputs with each of its parts; `front` as a string; only `back` valid.
- Ids 0, repeated, missing; `mates` missing, not an array, wrong length, not strings, over 128 bytes, the same name twice.
- `Layout` that isn't an object, `[1]`, or empty `stacks`.
- Drops: unknown panel or `from`; `from` that doesn't have the metric; target is the source panel; the source is the last panel; back row full while the front one becomes empty.
- Conversion: own name first, last, alone, unknown; a third teammate at the top, in the middle, or as a stack's only panel; nothing left; run again on converted settings.
- Drawing: teammate leaves while behind; off track with a teammate only behind; empty slot; slot person changes; the reference lap changes; switching between lined up and live; sample data in Move & resize; panels 200 and 800 wide.
- Names: UTF-8, quotes, ampersands (menus escape them), 128 bytes.

## Risks that still apply

- **Two people only**: until the bridge goes, a third person chosen in the menu replaces slot 1 in every panel.
- **Conversion order**: old layouts are converted right after the settings are loaded, also in the `loadSettings` branch, before any `readLayout()`.
- **Test layouts** must use the new form everywhere except in the conversion step, or the conversion hides mistakes.
- **Rename of the user's own name** changes a teammate slot, and only empties it if the other slot has the new name.
- **Narrow panels in tests**: at 200 pixels about 20 characters of a title fit, so different titles can look nearly equal in pixel counts.
- **Color detectors** in `smoke.ps1` (`CountTrace`, `TopCenter`, `CountText`) depend on the overlay's colors and opacities.
- **Frame rate** with up to 100 metrics a frame: only John can measure it.
- **Line-up**: on pit road only the teammate is live; the reference lap stays at the user's spot by design.
- `handoff.md` is marked outdated; use only its measurements.
