# Context Map: stack-widgets

**Phase**: 1 (Strips outside the panels)
**Gates**: 5/5 ready
**Verdict**: GO

Explored at 96425cb. `origin/main` (as last fetched) is 1c672ad, already in this branch, and only docs were added since. The start condition (Reference Side #75 and incidents #74 on main, branch based on it) is met. No earlier map existed. Nothing was built or run on the Sim PC; only `bun test tests/panel-rules.test.js` was run on the Mac (85 pass before any change).

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and the change in each. Checked against the code: the "Corrections after Reference Side" are right. A few small decisions are open, see "Gaps to decide" |
| Pattern familiarity | ready | Read `Layout.h/.cpp`, `StackLayout.h`, `Gear.h`, `SideDisplay.h`, `TextSize.h`, `Zoom.h`, `Overlay.h/.cpp`, `OverlaySlipAngleFrontRear.h`, the page's rules, preview and drop code, and the matching tests |
| Dependency awareness | ready | All users of `stackWindow/stackRow/stackVr/getStack`, `Panel::front/back`, the strip heights and `vrImageSize/VrImageSettle` were found by search, see Dependencies |
| Edge case coverage | ready | Listed under "Edge cases" |
| Test strategy | ready | `bun test` (Mac), `tests/sim-pc.sh build`, `unit` with the new suite `strip-place`, and `smoke` with the cases of the spec plus `choices` and `side` |

## Key Patterns

- `Layout.cpp:73` `readPanel()` - reads `front`, then `back`; leaves out what is invalid; `promote()` if the front is empty; false = the panel is dropped at once.
- `Layout.cpp:87` `readStacks( v, read )` - shared by `layoutFromJson()` (138) and `convertOldLayout()` (173). It checks ids and `MAX_PANELS`, and sets `top` only **after** the panel loop (125). Giving strips to a neighbour needs the whole stack, so it is a step after the loop and after `top` was read.
- `Layout.cpp:442` `removePanel()` - `top++` if the first panel goes. The same rule applies when a panel with only strips goes.
- `Layout.cpp:480` `dropMetric()` - works on a copy `now`; `take()` and `has()` know only front and back; the part "The panel it left" (549) promotes or removes. Copy in the page: `ui/panel.html:495` (between the `Metric rules` comments, 465 to the end marker). The page's copy may not use anything outside these comments, because the test evaluates only that part.
- `StackLayout.h:55,62,89` - `stackWindow()`, `stackRow()`, `stackVr()`. `stackVr()` returns the placement untouched if above and below are both 0, so `heightM` stays 0 there. Keep that for a span that is exactly the row.
- `Overlay.cpp` `configChanged()` (283): placement -> `getStack()` -> zooms -> `zoomRow` -> `stackWindow` -> `getSideBox()` -> `addBox` -> `setWindowPosAndSize`, and **last** `onConfigChanged()`.
- `OverlaySlipAngleFrontRear.h` (lines now, not those of the spec): `canEnableWhileNotDriving` 190, `windowRowHeight/drawnRowHeight` 224, `buttonRect` 228, `buttonAt` 239, `dropEntry` 271, `metricMenu` 279, `addMenu` 288, `showMenu` 325, `getStack` 392, `hasGear` 405, `hasDrivers` 410, `cornerDeltaOf` 426, `stripsHeight` 436, `getSideBox` 444, `onConfigChanged` 506, `onSample` 626, `onUpdate` 662, `drawButtons` 685, `drawPanel` 711, `sampleMetric` 827, `drawIncidents` 981, `gearStrips` 1034, `gearDifferencesOf` 1053, `gearX` 1059, `drawGearStrip` 1076, `driversOf` 1148, `drawDriverStrip` 1168, `drawCornerStrip` 1184, `drawSideStrip` 1210, `gearTexts` 1267, `driverText` 1283, `drawSideBox` 1290, `drawTitle` 1429.
- `Gear.h:100` `gearStripHeight( innerRowH, back )`: 14% (4 to 20 px) or 5% (2 to 8 px). `CornerDisplay.h:87` `cornerStripHeight( innerRowH, percent )`: the same at 100%. Both take the height **inside** the border (`insidePanel()`, row - 4).
- `ui/panel.html`: `GRAPHS` 468, `dropMetric` 495, `drawPlot` 619, `showsPerson` 740, `createStack` about 853, `createPanel` 880, `renderLane` 932, `renderPanel` 952 (the key is on 955), `REFUSED` 1019, `dropNote` 1024, `drop` 1043, `areaTarget` 1138, `showDropAreas` 1144, sample state from 1695.
- Tests: `test_stack_vr` (telemetry_tests.cpp:1238), stack window tests 872-884, zoom 980 and 1015, box 1423-1455, `panelSpots()` 5775 (helper that assumes equal rows), `test_metric_drops` 6144, `test_corner_metric` 10081, main list of suites from 10436.

## Dependencies

- `StackLayout.h` `stackWindow/stackRow/stackVr` - used by `Overlay.cpp:299,397,573`, `Layout.cpp:314,334` (`overlapsStack`, `freeSpot`), `OverlaySlipAngleFrontRear.h:224`, and tests at 872-884, 980-1015, 1251, 1423-1455, 5741, 5781, 6017
- `Overlay::getStack()` - declared in `Overlay.h:108`, default in `Overlay.cpp:689`, overridden only by the slip overlay. `m_stackAbove/m_stackBelow` are used in `Overlay.cpp` 292-299, 397, 485, 573. `OverlayCornerList` and `OverlayCornerMarker` use the default and must keep working: height = the row, before = 0
- `Overlay::prepareVrImage()` (483) - `vrImageSize( w, h, rows )` and `VrImageSettle::due( ms, size, rows )` in `TextSize.h:30,45`; tests at 1040-1072
- `Panel::front/back` - `Layout.cpp`, `OverlaySlipAngleFrontRear.h` (all places in the list above), `PanelMessages.cpp:521` (state), and tests. `main.cpp`, `Layouts.cpp` and `LayoutFile.cpp` don't touch them
- `layoutFromJson/layoutToJson` - `Layouts.cpp` (`fileText()`, `hasUnsaved()`, `settleLayouts()`, reading saved layouts), `LayoutFile.cpp` (export, import), `readLayout()/writeLayout()`. All get the conversion for free if it is in `readStacks()`
- `convertOldLayout()` - `main.cpp` `convertLayout()`, before any `readLayout()`
- `DropAt` / `getDropAt()` - `PanelMessages.cpp:52`; the parser already demands a `panel` for everything but `new` and `remove`. `main.cpp:196` passes it on and needs no change
- `showsDrivers()` - `main.cpp:820` calls `handleConfigChange()` when it changes, so the height follows like the box does
- `CornerSize` command - `main.cpp:1072`; a setting command ends in `handleConfigChange()`, so the stack's height follows the slider
- Smoke helpers in `tests/smoke.ps1`: `New-Stack` 1847, `Get-Layout` 1877, `Get-Choices` 1943, `Set-Metric` 1963. Used by most cases
- Names of smoke cases: `smoke_cases` in `tests/sim-pc.sh`, and in `tests/smoke.ps1` both `ValidateSet` (5) and the `switch` (about 5750). `tests/check.sh` reads them from `sim-pc.sh cases`. `CLAUDE.md` lists them too

## Conventions

- **Naming**: pure headers with free functions in camelCase, constants in UPPER_CASE, members `m_`. Commands and JSON keys in camelCase, config keys in snake_case
- **Style**: pure headers and `Layout.cpp` use `f( x )` with spaces inside; `OverlaySlipAngleFrontRear.h` mixes that (upper half) with `f(x)` (drawing half). Follow the lines around the change
- **Imports**: plain `#include "X.h"`, `#pragma once`, no Overlay or config in pure code. `CornerDisplay.h` only includes `Corners.h` and `ReferenceLap.h` and is safe for tests
- **Error handling**: operations return false or a `DropResult` and change nothing; reading never throws and leaves out what is invalid; `HRCHECK` for DirectX
- **Types**: plain structs, `std::vector`, ints for window pixels, floats for drawing
- **Testing**: `static void test_x()` with `CHECK`, called in a block in `main()` that ends in `printf( "suite <name>: ok\n" )` if `g_failures` didn't grow. Rules for metrics in `testdata/metric_drops.json`, run by C++ and bun; both demand that **every** `DropResult` occurs
- **Project files**: list new files by hand in `iron.vcxproj` (near 221), `iron.vcxproj.filters` (near 86) and `tests/telemetry-tests.vcxproj` (near 127)
- **Docs**: `CLAUDE.md` (Metrics, Gear, Corner delta, Stacks, Panels, Anchor rule, Box, Who is quickest, list of smoke cases) and `README.md` (about 74-82, 113, 145-157) become wrong in this phase

## Edge cases

- Strips-only panel: first, middle, last, only one, several in a row, and **all panels of a stack** (that is stack 2 of smoke `gear`, line 2961)
- `cornerDelta` in front and `gear` in back of the same panel; a strip that a neighbour already has
- Strips in `above`/`below` in the wrong list (curve), twice, or in both lists
- `top` outside the list of panels (-1000 to 1000 is allowed), rows up to 16384 high: no int overflow (test at 5741)
- Zoom 25%: rows of 8 px, 4 px inside, strips at their least height, a thin strip of 2 px without text
- Window height between two possible totals: leftover pixels stay at the bottom, as today
- Dragging a panel's only curve above or below its own panel: today `AlreadyHere`
- `teamOptimum` starting or ending while the stack shows, also in Move & resize
- A teammate's gear as the only thing of theirs, while the user isn't driving

## Traps found in the code

1. **Include cycle**: `Layout.h` includes `StackLayout.h`, and `StackShape.h` needs `Stack`. So put `StackSpan` in `StackLayout.h`, let `StackShape.h` include `Layout.h`, and include it in `Layout.cpp`, never in `Layout.h`.
2. **Order in `configChanged()`**: `getStack()` runs before `onConfigChanged()`, so `m_panels`, `m_cornerSize` and the traces are still old. Read the layout and `readCornerSize()` from the config there, as `getSideBox()` does.
3. **`dropEntry()` (271)** turns every unknown `at` into `DropAt::Remove`. With `stripAbove` it would offer or do the wrong thing. Extend it first.
4. **`dropMetric()`**: "above/below its own panel" is `AlreadyHere` only if front *and* back are empty. Decide by curves only, or the panel would be replaced by a new one and lose its strips. Do the same in the page.
5. **`stackWindow()` clamps with `minHeight`**, and the new signature has none. Clamp the row before the shape is calculated, or shape and window differ at small zooms.
6. **`placedByUser()`**: `before` depends on the row's height, so calculate the new row height first and then the span for it. While dragging, the drawing must use the shape of that height too.
7. **`VrImageSettle` uses `rows` as "another structure, so at once"**. Use something that depends on the number of items and strips but not on pixel heights. Otherwise each step of a resize makes new shared textures in iRacing. `vrImageSize()` no longer has whole rows, but smoke `vrstacks` still expects 1000x500 and 500x250 for one panel.
8. **VR drawing**: the image can be stretched for up to 500 ms, and strip heights are whole pixels of the *saved* row. Scale the edges of the parts, rounded, instead of calculating strip heights again from the image.
9. **Page CSS**: `.panel` has `overflow: hidden` and the visible border, and `.zone` areas are half a panel each. Areas and lanes "above and below its frame" need a wrapper or have to be siblings. `#panel-<id>` is used by drag code and many smoke selectors, so keep that id on an element that contains `.plot` and `.lane`. `.panel button:focus-visible` relies on the clipping.
10. **Refusals in the page**: `Invalid` isn't in `REFUSED`; `showDropAreas()` shows "Not possible" and `dropNote()` the hint. The better text for a strip in the middle has to be handled in both.
11. **`gearDifferencesOf()` and `gearTexts()`** use `back` for the tint, opacity and size. Now the first gear from the top down takes the role of the front one.
12. **`hasDrivers()` counts any reference metric**, also a reference gear, so it must look through all four lists too.
13. `addPanel()` and `addStack()` accept any `validMetric()`. They must not make a panel out of a strip.

## Gaps to decide (small, the spec doesn't say)

- **All panels of a stack have only strips**: the spec covers "no other panel", not several. Suggestion: the first one stays, gets `slip me` and takes all strips; `top` stays.
- **Title**: strips keep their names there. Suggestion: after the front curves, before " / ", so `parts[0]` in `drawTitle()` always exists. `alone` (scale in the title) should then keep counting strips, as today.
- **A strip with the same graph for another driver** no longer clashes: any gears may share a side. `metricsClash()` stays for curves.

## Tests that must change

- `metric_drops.json`: the 10 cases from line 274 on (gear and cornerDelta). `Clash`, `Full` and `WentToBack` are also covered by curves, so no result gets lost. Add gear above, gear below, a curve refused as a strip (the contract greps for these with `"graph"` before `"at"` before `"result"` **on one line**; today `drop` and `result` are on one line, keep that), strip at `front/back/above/below/new`, `AlreadyHere`, and moving between sides
- Unit: `test_corner_metric`, `panelSpots()`, the window, zoom, box, `test_stack_vr` and text size tests. Comparisons of whole layouts (5646) should include `above` and `below`
- Smoke `gear`: almost all of it (strips at rows 98 and 114, box parts, stack 2 with gear-only panels, click at `120 - 17 - 19`, `#front-11` as the drop target, preview colours in `.plot path`)
- Smoke `drivers`: stack heights change when the box appears; click at `240 - 16 - 19`; gear at row 90
- Smoke `corners`: `$wide`, `$low` (a 30 px row with gear and corner delta only), "full throttle right below the strip", `CornerStrip`, `ThrottleBelow`, `Get-PreviewStrip` in `.plot path`; the window height follows the size slider, so handles stay but rects change
- Smoke `choices` 3744-3753: loop over all graphs as a panel's only metric; leave out the two strips or expect a refusal
- Smoke `side`: should pass unchanged if Reference Side stays at the top inside the panel and its path stays in `.plot`

## Risks

- **Time limit of the full smoke run**: 292 s of 300 s were used at 1c672ad, and `widgets` may take up to 20 s. The time is only won back in phase 2 (steps moved out of `corners`). The full run isn't part of this phase's validation, but keep the new steps short.
- **Shared base class**: a mistake in `Overlay.cpp` also breaks the corner list and marker. `corners` in the validation covers that.
- **Same rules in two languages**: change `Layout.cpp`, `ui/panel.html` and the table together.
- **Conversion without a save**: the reader converts on each read, and the text on disk changes only with the next save. `fileText()` compares after reading, so that is fine as long as reading twice gives the same text.
- **Layout files keep form 1 in this phase**; the change to 2 comes later. Nothing may be released in between.
- **Sim PC**: runs wait for the lock. Start them in the background, never go around it, and report it if iRacing or the app is running there.
- **Decision log**: no contradictions with the code were found.

## Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit        # look for "suite strip-place: ok"
tests/sim-pc.sh smoke widgets gear corners drivers stacks zoom vrstacks menu palette graphs metrics choices side
```
