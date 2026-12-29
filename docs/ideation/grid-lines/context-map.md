# Context Map: grid-lines

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Nothing was built or run; this is from reading code. Pixel numbers are calculated for a row of 120 with `line_thickness` 2. Paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-grid-lines/`. `OSAFR` = `OverlaySlipAngleFrontRear.h`.

## Gates

| Gate | Status | Evidence |
|---|---|---|
| Scope clarity | ready | The spec names 10 files and the change in each; all edit sites are located below. The start condition is met: gear (5bb26f4) and text size (94613bd) are merged |
| Pattern familiarity | ready | Read `graphScale()`, `stackRow()`, all of `OSAFR`, `Overlay.cpp` draw/update, `drawPlot()`, the affected smoke cases, and mockup option 11 |
| Dependency awareness | ready | Consumers found by search, listed below |
| Edge case coverage | ready | Concrete list under Risks |
| Test strategy | ready | `tests/sim-pc.sh unit`, `smoke graphs palette`, `smoke all`, `bun test tests/panel-rules.test.js`, plus the spec's two greps |

## Key Patterns

- `Rows.h:90` `graphScale()`: pure inline functions, `static const` tables, short comments. `GUIDE_LINES` belongs in the Graphs section. `graphHasCenter()` is at `Rows.h:84`.
- `StackLayout.h:41` `stackRow()`: returns a `RowRect{x,y,w,h}`. `Overlay.h` includes this header, so `PANEL_RADIUS` is visible in `Overlay.cpp`.
- `OSAFR:857` `fadeBrush()` and `:454` `onDisable()`: how a cached D2D resource is kept, and reset when the device goes.
- `OSAFR:995` `textStyle()`: caches per `m_drawVr`, because the window and VR images alternate.
- `Overlay.cpp:409-454` `draw()`: background fill, `onUpdate()`, then the Move & resize frame. `corner_radius` is read at `:413`.
- `ui/panel.html:528` `drawPlot()`: `add(d, attributes)` builds each path, and `class` works as an attribute. The viewBox is `0 0 512 64`. Replace `:576-577` with the lines (already before the gear tint) and remove `NO_CENTER` (`:506`).

## Dependencies

- `graphHasCenter()`: used by `OSAFR:741` and **two** unit test lines, `tests/telemetry_tests.cpp:1260` and `:3764`. Both lines also check other things, so remove only that part.
- `hasCustomBackground()` (`Overlay.h:99`, protected, non-const): no override exists today. `OverlayDebug` keeps the base background, so it also gets the radius of 8.
- `rowWidth()`:
  - Must become the inner width: `drawGuides` 739, `gearX` 797, `drawGearStrip` 852, `drawTitle` 1042, `sampleX` 1063 (curves and gap areas), `drawReadoutLine` 1259.
  - **Must stay the outer width**: `drawGearBox` 873 and `Overlay.cpp:421`.
- `drawPanel()` 587-622: `h` feeds `gearStrips`, `stripsHeight`, `graphH`, `drawTitle` and `drawReadout`, which all need the inner height. `drawGearBox(…, h)` at 620 needs the outer height and the outer origin.
- `buttonRect()` 169: used by `buttonAt()` 183 (clicks) and `drawButtons()` 568. It also calls `stripsHeight(rowH)`, which must use the same inner height as `drawPanel()`.
- `slipToY()` 1110: only `drawGuides()` uses it, so it is orphaned afterwards. `normalizedSlip()` stays.
- Remove: `COLOR_CENTERLINE` and `COLOR_TARGET_ZONE` (392-393), and the line between rows (551-553).
- `insidePanel` / `GUIDE_LINES`: new names, no conflicts.

## Conventions

- **Naming**: camelCase functions, UPPER_CASE constants, `m_` members. `Rows.h`, `StackLayout.h` and `Overlay.cpp` use `f( x )`; the drawing part of `OSAFR` uses `f(x)`.
- **Comments**: short and plain, giving the reason.
- **Error handling**: `HRCHECK()` for D2D creation, which ends the app on failure.
- **Tests**: `static void test_*()` with `CHECK()`, called from `main` (calls start near `telemetry_tests.cpp:5206`). Put `insidePanel()` beside `test_stack_window()` (`:826`), using `sameRect()`.
- **Smoke**: pixel helpers are C# statics in `[Win]` (`smoke.ps1:104-345`); checks use `Assert`, `Wait-Until`.
- No new files, so `iron.vcxproj` stays as it is.

## Reference geometry (row of 120, width 400)

- Inner area: x 2..397, y 2..117 (116 high).
- Centers of the lines without gear (90/75/50/25/10%): y = 14.4, 31.5, 60, 88.5, 105.6.
- **Rounding is ambiguous in the spec.** `roundf(y)` gives tops 14, 32, 60, 89, 106. The mockup uses `round(y - 0.5)`, which gives 14, 31, 60 (59.5 rounds up), 88, 105. Pick one, and let the smoke helper leave out ±1 row.
- Strips with inner height: front 16, back 6 (now 17 and 6). With both: front y 96..111, back y 112..117 (112 is the dark separator). With only a front gear: y 102..117.
- Lines with both strips: about y 12, 26, 49, 72, 86. The tint row 42 and the gear-change row 95 are free.

## Risks

**Drawing**
1. **Cached clip geometry**: `Overlay::enable(false)` resets `m_d2dFactory`. Reset the geometry in `onDisable()` too, or it belongs to an old factory. Keep one for the window and one for VR; a single one would be rebuilt twice per frame.
2. **Early return**: `onUpdate()` returns at 540 when `m_panels` is empty. With a custom background, clear before that, or the old picture stays.
3. **Clip scope**: `PopLayer()` must come before `drawGearBox()`, which lies outside the panel. The inner radius is 6 (8 - 2).
4. **Low rows** (7 px at 25% zoom): the inner height is 3 and `graphH` is at least `thickness + 1`, so lines and strips overlap. That is harmless if nothing gets a negative size.
5. **GPU**: up to 5 layers x 4 stacks x 2 images per frame. Compare the VR layer's log, as the spec says.
6. **VR size**: "2 px = 0.8 mm" doesn't hold for images capped at 4096 px (panels over about 1.6 m), or in the half second before a resize settles.

**Smoke checks the spec's table misses**
7. **`TopCenter` (`smoke.ps1:145`) loses its edge guard.** It rejects a cut-off stretch with `first < 3 || last > width - 4`. It scans y 0..3, where the round corner now hides roughly x < 4 and x > 395, so a cut-off stretch is never rejected and gives a wrong center. This affects `lineup`, `reference` and `gear`. Widen the guard to about 8 columns; cropping alone doesn't fix it. "slip behind" will show only in row 3.
8. **`graphs`: the default slip curve covers the 10% line.** `FakeSim` starts with VelocityY 1, YawRate 0.1 and steering 0.2, which is about 0.8 degrees in front, or 10% of the graph. No column is free of it. Set these to 0 before measuring the slip panel. Speed (40 m/s, about 45%, y 66) is clear of the lines.
9. **Checks that would pass for nothing**: the side borders add about 96 "text" pixels to `CountText(…, 8, 32)`. So "has a name" (`:2014`), "a long name is shown" (`:2083`) and the speed label (`:2215`), all `-gt 50`, pass without text. Crop the border there too. Checks that compare two counts (`Get-Label`, `Get-LargeText`, `:2226`) are unaffected.
10. **`gear` constants**: use `$front` = 98 and `$back` = 113 to 115 (now 99 and 117). At 117 the round corner hides about 4 columns at each end, close to the 5 that make `Tint` report wrong columns. After cropping to 396 wide, also change the `-lt 398` filter (`:2341`), the last-column reads (`:2350`, `:2361`) and the widths of 400. `Wait-Title`'s start column 15 stays right if cropped.
11. **`metrics` brightness below 80** (`:2478`): leave out all line rows, not only the middle one. The 25% line under the slip area reaches about 109.

**Checks that should still work**: menu clicks at (19, 101), (9, 211) and (19, 84) stay inside a button moved by 2 px. `Get-Marked` reads x = 4, inside the 6 px orange outline.

**Other**
12. The `graphs` config has only the older `target_zone_col`. Add `green_zone_col` and `show_target_zones: true`, or the test for old settings proves nothing. `show_target_zones: false` in `metrics` (`:2419`) becomes meaningless.
13. Text to change:
    - `SLIP_ANGLE_FRONT_REAR.md:58-61, 123-130, 137`, including the "Gray line at the bottom".
    - `CLAUDE.md:142` (guides), and its Box bullet, which tells panel code to use `rowWidth()`.
    - `README.md` never mentions the band, so it only needs an addition near its graph table (`:64`).
14. `insidePanel(1, 1)`: the spec fixes the size (at least 1 x 1), not the position. Decide on x and y and test them.

**Decision log**: nothing in the code contradicts a logged reason.

**Test runs**: `sim-pc.sh` runs wait for each other, and smoke cases refuse to start while iRacing or the app is running on the Sim PC. The spec asks for a run of the affected cases before the change: at least `graphs metrics gear stacks lineup reference palette`.
