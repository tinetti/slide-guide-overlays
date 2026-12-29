# Context Map: gear-metric

**Phase**: 2 (extends the map of phase 1, kept below)
**Gates**: 5/5 ready
**Verdict**: GO

Line numbers in the phase 2 part are from commit `f25e048` on `feat/gear-metric`, where phase 1 is done. Nothing was built or run by the scout, and whether the Sim PC is reachable was not checked.

**Read first: the spec's file table leaves out `LayoutShare.cpp`, which must change.** See "Not in the spec's table".

## Gates

| Gate | Phase 1 | Phase 2 | Evidence for phase 2 |
| --- | --- | --- | --- |
| Scope clarity | ready | ready | Every file in the spec was located and its edit points are listed below. One missing file was found (`LayoutShare.cpp`), and its change is concrete: four new codes. |
| Pattern familiarity | ready | ready | Read: `gapAreas()` (`Rows.h:211`), `stackWindow/stackRow/stackVr` (`StackLayout.h:33-66`), `zoomRow/unzoomRow` (`Zoom.h:37-61`), `sampleMetric/drawMetric` (`OverlaySlipAngleFrontRear.h:553,683`), `drawPlot()` (`ui/panel.html:495`), `mockup/gear.html`. |
| Dependency awareness | ready | ready | All users of `GRAPHS`, `m_width`, the stack geometry and the metric codes were found with `rg` (see Dependencies). |
| Edge case coverage | ready | ready | Concrete list below, including existing tests that a tenth graph breaks. |
| Test strategy | ready | ready | `tests/sim-pc.sh unit` with a grep for `suite gear-strip: ok`, `smoke gear`, the regression list in the spec plus `share`, and `bun test tests/panel-rules.test.js` on the Mac. |

## Not in the spec's table

- **`LayoutShare.cpp:9-23` (`CODES`)**: each graph needs one character for each of the four drivers. All of `A-Z` and `0-9` are taken, so use new ones, for example lowercase `a` to `d` for gear of me, reference, mate1 and mate2. Never `,` or `/`, which are separators, and never change an existing one. Without this, `codesOf()` silently leaves gear out of a shared layout.
- **`tests/telemetry_tests.cpp:3981` (`test_sharing_codes`)** checks a code for every graph and driver, and compares the whole table as text in `GRAPHS` order. Each driver's part gets a gear entry after `yaw`.
- A teammate with an older version drops codes it doesn't know (`metricsOf()`, `readStack()`), so sharing with them still works without gear. The size of the largest layout stays the same: one character per metric.
- Run `tests/sim-pc.sh smoke share` too. The spec's regression list doesn't have it.
- **`CLAUDE.md`** is in the spec's table, but phase 1 left it alone because an agent message can't authorize editing it. Proposed text for phase 1 is in `implementation-notes-phase-1.html`. The same applies here: record the proposed text for the user instead of assuming permission.

## Edit points

### Pure code
- `Gear.h` (new): needs `GEAR_UNKNOWN`, `validGear()` and `SAMPLES_PER_SECOND` from `Rows.h`. Keep it free of iRacing, overlay and config.
- `Rows.h:54-65` `GRAPHS`: `{ "gear", "Gear" }` at the end. `:83` `graphHasCenter()`: add gear. `:96` `graphValues()` already gives `NAN` and 1 line for it. Don't add gear to `graphNeedsExtra()` (`:77`): gear isn't covered by `extra`.
- `StackLayout.h`: `SideBox`, `addBox`, `removeBox`, `boxOnLeft`, `addBoxVr`.

### `Overlay.h` / `Overlay.cpp`
- Declare `getSideBox()` beside `getStack()` (`Overlay.h:92`), default at `Overlay.cpp:578`. Store the box as shown, like `m_stackAbove`.
- `configChanged()` 268-308: after `stackWindow()` at 282, choose the side, then `addBox()`. Panels are read later in `onConfigChanged()` (307), so `getSideBox()` must read the config itself.
- `placedByUser()` 450-465: `removeBox()` on the rectangle that goes into `stackRow()` at 458.
- `setWindowPosAndSize()` 413-417: the smallest width becomes `minRowHeight()` plus the box. The most is 16384 for the whole window.
- `update()` 342-358: the background only behind the panels. The frame and corner at 363-384 stay around the window.
- `update()` 393-396: `heightM` is already filled in from the saved row before `stackVr()`, as the spec needs. Wrap the result in `addBoxVr()` with `rowPxW = m_width - box`.

### `OverlaySlipAngleFrontRear.h`
- Every `m_width`: 150 (`buttonRect`, only the height is used), 463 (only the height), 484 (lines between panels), 532 (clip), 661 (`drawGuides`), 763 (`drawTitle`), 791 (`sampleX`). `OverlayDebug.cpp:110` has no box and stays.
- `buttonRect()` 148-153, used by `buttonAt()` 156 and `drawButtons()` 492: left edge, and up by the strips.
- `Trace` 403-414: `gears`. `resizeHistory()` 434-455 pads with `GEAR_UNKNOWN`; it returns early on the size of `frontSlip`, so `gears` must always have the same size. `restartHistory()` 642 then works by itself.
- `sampleMetric()` 603-631: notes and adding samples. `drawPanel()` 518-549: transform at 531, order at 535-540. `drawMetric()` 683: gear must not fall through to `lineColors()`, whose last branch is the yaw rate color.
- `getSideBox()` goes beside `getStack()` 309-318. If the stack is gone, keep the last box, as `getStack()` keeps its values.

### Page and data
- `ui/panel.html:370` `GRAPHS` (inside the marked rules that the bun test runs), `:479` `LINES`, `:490` `NO_CENTER`, `:495-544` `drawPlot()`, `:637` chip colors from `LINES[graph]`.
- `LINES.gear` is used by both `createChip()` and `draw()`: `draw()` looks up `SAMPLE[values]` for each line, so gear needs its own path there.
- `drawPlot()`'s height is 64 and `points()` closes over it: the curves need the lower height as a parameter. The zero line at 540 too.
- `testdata/metric_drops.json`: the three cases of the spec. Used by `test_metric_drops()` and the bun test.
- `iron.vcxproj:205`, `iron.vcxproj.filters:70`, `tests/telemetry-tests.vcxproj:112`: `Gear.h` beside `Rows.h`.

### Smoke tests
- `tests/smoke.ps1:5` `ValidateSet`, the `switch ($Case)` near the end, and `smoke_cases` at `tests/sim-pc.sh:10`. `tests/sim-pc.ps1` has no list of cases, but the limit of 120 s is at 212. `tests/check.sh` takes the names from `sim-pc.sh cases`.
- `FakeSim` 494-640: `Gear` is an int, type 2. The row length in the header is 60 (line 552) and `DisplayUnits` is at 56, so gear at 60 needs a length of 64. `Set()` writes floats: write an int, as `SetMetric()` does.
- `FakeRelay` 645-824: a gear per `Driver`, written into `inputs` at 811. Keep it optional, because the case needs a teammate without gear.
- `VrSlot` 364-395 **already reads `Width` and `Height`**, and `Test-Zoom` uses them. Nothing to add there.
- `Lap` 432-443: the place for a gear by position.
- An `SGL1` file (format in `ReferenceLap.cpp:98-150`): `SGL1`, bins (int), time, three geometry floats, three texts with a length byte, one flag byte per bin, nine floats per bin. For `FakeSim` it is `smoke_track__smokecar_gt3.saved.lap` (or `.best.lap`) in `$Laps`. Track and car inside the file must match, and it must be there before the app loads the track.

### Docs
- `README.md`: the graph table at 64-73, line 79 (what older versions lack), and line 105, which says that no graph shows the gear yet and is wrong after this phase.

## Existing tests that a tenth graph breaks

- `test_graph_values()` (`telemetry_tests.cpp:646-657`): goes over all graphs and expects values between 0 and 1. Skip gear, as it skips slip.
- `test_sharing_codes()`: see above.
- `smoke.ps1:2404` (`Test-Menu`): the list of graphs in the menu needs `|Gear`.
- `smoke.ps1:2689-2692` (`Test-Choices`): `$ids`, `$labels` and the loop `8..0`.
- `Test-Graphs` has its own list (`$GraphHalves`, 1984) and doesn't need gear.
- The new suite counts only failures between its start and end (pattern at `telemetry_tests.cpp:4971-4978`), so put its checks in functions of their own that run inside the block.

## Key Patterns (phase 2)

- `Rows.h` `gapAreas()` - pure code over sample indexes, returns a vector, drawn elsewhere.
- `StackLayout.h` - pairs of functions that undo each other, on `RowRect` in pixels as shown.
- `Zoom.h` `unzoomRow()` - keeps a saved value exactly if what shows didn't change. The box must therefore be removed exactly.
- `test_stack_vr()` (`telemetry_tests.cpp:1065`) - turns points as the VR layer does; extend this for the corners of the row.
- `test_zoom_row()` / `test_zoom_stack()` (846, 894) - loops over zooms, places and rows for the round trip.
- `Test-LineUp`, `Test-Reference` and `Get-Centers` (`smoke.ps1:2308`) - the marked stretch, for the check of screen columns. `Test-Zoom` - saved rectangles and VR sizes.

## Dependencies (phase 2)

- `GRAPHS` - used by `graphLabel()` and so by `validMetric()` (layouts, files and commands accept gear by themselves), `addMenu()` (`OverlaySlipAngleFrontRear.h:211`), and the tests at 647, 2705, 3456 and 3991. The page has its own copy.
- `stackWindow()` / `stackRow()` / `stackVr()` - used by `Overlay.cpp`, `OverlaySlipAngleFrontRear.h`, `Zoom.h` (through `RowRect`) and the tests. Leave their signatures alone and add functions.
- `metricsClash()` / `dropMetric()` - no change: the same graph already clashes, and `MAX_BACK` is 2, so there are at most three gears.
- `xr_layer/layer.cpp:501-530` - turns by yaw about +y, then by -pitch about +x, so the panel's right direction is `(cos yaw, 0, -sin yaw)`, as the spec says. No change there.
- `nudgeVr()` works on saved values and isn't touched by the box.

## Edge cases (phase 2)

- **Very low rows**: at 25% zoom a row can be 8 pixels high. The smallest strips of three gears are 4 + 2 + 2 = 8, so nothing is left for the curves. Limit it, so no height gets zero or negative (`h - thickness` in `createValuePath()`).
- **Digits wider than the box**: half of a 400 pixel row is a 200 pixel font, but the box is 48 wide (12 at 25% zoom). Limit the font by the width too, also for `10` to `15`.
- **Three numbers in the box**: a half and two quarters fill the whole row, without gaps. Scale them down together. The mockup shows only two.
- **Reasons in the title**: `rowSource()` gives `LiveOldVersion` for a teammate without positions, and `sourceNote()` then already says "live, needs the new version". Don't add the reason twice. Not for `NotHereYet`, whose data is empty.
- **Reference lap**: `known` with an unknown gear gives "no gear in this lap"; without data at the spot there is no such note.
- **Pause or slow drawing**: several samples can be due at once, or none. New ones repeat the newest gear, and the count is limited to the size of the history.
- **Box on the left**: the window's x is the row's x minus the box, both when placing and after a drag. The resize corner is still at the bottom right.
- **Move & resize without data**: `sampleRowData()` gives all drivers the same gear at the same time, so there is no tint. That is expected.
- **Monitor choice**: use the window without the box. The process isn't DPI aware, so monitor rectangles and `GetSystemMetrics()` are in the same coordinates.
- Sections and differences at both ends, unknown in between, and 17/18 and 29/30 samples: as listed in the spec.

## Decision log check (phase 2)

- No logged decision was contradicted by the code. The zero of slip angle, throttle and brake is at the bottom, PR #39's zoom calculates the saved row from the window, and the drop rules send a second gear to the background.
- The line above the strip: the decision says "about halfway", the spec 40% of the row, the mockup 50 of 120 pixels. These agree; use 40%.

## Risks (phase 2)

- **Gradient brush**: the render target is recreated at every resize, and the D3D device at every `enable()`. A cached brush must be dropped in `onDisable()` at least, and rebuilt when the height changes.
- **One `m_width` left over** shifts the curves. The seven places are listed above.
- **The area beside panels without gear** is transparent, but still belongs to the window: it takes clicks, and can be used to drag in Move & resize.
- **Time of the smoke case**: a lap of the simulator is 8 s and a reference lap needs a whole one, so many scenarios together can pass 90 s. The spec says how to split. If it is split, `smoke_cases`, `ValidateSet` and `contract-data.json` change too.
- **Pixel tests**: `[Win]::Row()` and the column checks take the window's width. With a box, use the wider width and cut the box off before comparing curves.
- **No compiler on the Mac**: C++ is only checked on the Sim PC. Page and drop rules can be tried locally.
- **Only John can check** readability on track, and the tint and unchanged curves in the headset.

---

# Phase 1 (done, commit `f25e048`)

**Gates**: 5/5 ready
**Verdict**: GO

Line numbers in this part are from commit `d9cd82a`, before phase 1 was built, so they have moved. The spec's precondition (PR #39, `ce30694`) was met.

## Gates (phase 1)

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 9 files, and each change maps to a function that was read. `iracing.h/.cpp`, `relay/`, the project files and `tests/smoke.ps1` need no change. |
| Pattern familiarity | ready | `delta` was traced through every layer: `Rows.h:21`, `LapTrace.h:107`, `ReferenceLap.cpp:137-139,212`, `TeamTelemetry.cpp:83,300,806`, `IbtFile.cpp:112,151`. |
| Dependency awareness | ready | All users of `RowData`, `LapTrace` and the lap format were found with `rg`. |
| Edge case coverage | ready | Concrete list, including existing tests that broke or stopped testing what they claim. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` with a grep for `suite gear-data: ok`, and `smoke reference import lineup`. |

## What phase 1 left for phase 2

- `Rows.h:15-21`: `GEAR_UNKNOWN` (-128), `validGear()` (-1 to 15, whole numbers) and `RowData::gear`, which `extra` doesn't cover.
- `LapTrace.h:102`: positions between two samples have the first one's gear.
- `ReferenceLap.cpp`: writes `SGL2` (one signed byte per bin at the end) and reads `SGL1` too, with unknown gears.
- `TeamTelemetry.cpp:85,303,537,812`: `inputs.gear` in packets, sample gears 2 to 5 that change every 1.5 s, and the live value.
- `.ibt` and Garage 61 imports have gear, or unknown if the file has none.
- Decisions in `implementation-notes-phase-1.html`: `CLAUDE.md` was not edited and needs the user; a bad gear byte makes a lap file damaged, also in an empty bin; an empty `Gear` cell rejects a Garage 61 file. Real `.ibt` gears are unchecked, because there was no such file on the Sim PC.

## Key Patterns (phase 1)

- `TeamTelemetry.cpp` (`delta`): an optional value inside `inputs`, written only when known and read after `extra` is decided, so a bad one changes neither the packet nor `extra`.
- `IbtFile.cpp` (`LapDeltaToBestLap`): `{ "Name", false }` makes a variable optional; the caller must check `offset >= 0`.
- `ReferenceLap.cpp`: build the whole file in a string, write to `.tmp`, then rename. Parse into a local `Lap` and move it out only on success.
- `Garage61File.cpp`: enum `COLUMNS` with a parallel name array; a missing column gives `at[i] == width`.
- `tests/telemetry_tests.cpp`: `const int before = g_failures; ...; if( g_failures == before ) printf( "suite x: ok\n" );`

## Dependencies (phase 1)

- `Rows.h` `RowData` - consumed by `LapTrace.h`, `ReferenceLap.*`, `TeamTelemetry.*`, `IbtFile.cpp`, `Garage61File.cpp`, `OverlaySlipAngleFrontRear.h` and the tests. Everything uses default construction and named fields.
- `LapTrace::between()` - only used by `LapTrace::add()`, which feeds `LapRecorder`, `Peer::trace` (through `peerAccept()`) and `garage61ReadLap()`.
- `lapWrite()` / `lapRead()` - used by `LapStore` and `lapSaveTo()` in `ReferenceLap.cpp`, and by the tests. `tests/smoke.ps1` reads the lap time at byte 8 of a saved lap, so the header must keep its layout.
- `encodePacket()` / `decodePacket()` - used by `sendPacket()`, the receive loop and the tests. The relay's `Header` (`relay/src/lib.rs`) only reads header fields and doesn't mention `inputs`.
- `localRowData()` - used by `laps_tick()`, `sendPacket()` and the overlay.
- `sampleRowData()` - used by the overlay and the tests (`test_graph_values`, `testLap`).

## Conventions (both phases)

- **Naming**: camelCase functions, UPPER_CASE constants, `m_` members, `g_` globals; test functions `test_snake_case`; smoke functions `Test-Name`, `Get-Name`, `Wait-Name`.
- **Imports**: plain relative `#include "X.h"`; pure headers take no iRacing, config or overlay dependency. `Rows.h`, `LapTrace.h`, `StackLayout.h`, `Zoom.h` and the new `Gear.h` must stay that way.
- **Error handling**: bool returns with `out` untouched on failure; no exceptions; `HRCHECK` for DirectX.
- **Types**: plain structs with default member values. Spaces inside parentheses in most files; the drawing part of the overlay header uses none.
- **Language level**: only `Garage61File.cpp` is C++17; the rest uses the compiler default. New files must be added to the `.vcxproj` files by hand.
- **Comments**: short, and say why.
- **Testing**: one executable with `CHECK`, no framework. Tests only build on Windows, through `tests/sim-pc.sh`, which syncs the working tree. Every FakeSim config needs `$LapsSetting`; end a case with teammates with `Assert-Relay`.

## Edge cases (phase 1)

- A missing `.ibt` or live variable reads as 0, which is neutral: check `offset >= 0` and `ir_Gear.isValid()` first.
- `-128` is outside `validGear()`, so the lap file parser accepts it separately.
- An `SGL1` header with an `SGL2` length, and the reverse, are rejected by the size check.
- `inputs` malformed but gear valid: `extra` is false and gear may still be set. Phase 2 must not infer one from the other.
- Not driving: `inputs` isn't sent, so no gear either.

## Decision log check (phase 1)

- "Start building after PR #39 is merged": satisfied, it is in this branch.
- "Lap files with gear use SGL2": no other `SGL2` was found in the code of this branch. The presets plan isn't in this branch.
- No logged decision was contradicted by the code.

## Risks (phase 1, still valid)

- **Garage 61 empty cells**: an empty `Gear` cell rejects the whole file, where the column was ignored before. Mention it in the PR.
- **Downgrade**: an older app ignores `SGL2` files and records a new best over them. Accepted in the spec; mention it in the PR.
- **Sim PC**: runs from other worktrees wait for each other. Allow for long timeouts.
- **Real lap files**: never copy or commit another driver's `.ibt` or `.csv`.
