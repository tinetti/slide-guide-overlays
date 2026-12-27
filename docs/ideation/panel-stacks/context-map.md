# Context Map: panel-stacks

**Phase**: 1
**Gates**: 4/5 ready
**Verdict**: GO

Fresh map: no earlier context map existed. Scouted at commit `4db782a`, branch `feat/panel-stacks`. All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-panel-stacks`. Nothing was built or run during scouting.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names 2 new files and 9 modified ones, with signatures, the JSON format and the exact `stackVr()` condition to change; all modified files exist and were checked. |
| Pattern familiarity | ready | Read `Rows.h`, `StackLayout.h`, `PanelMessages.h/.cpp`, `Config.h/.cpp` and the matching tests in `tests/telemetry_tests.cpp`. |
| Dependency awareness | ready | Consumers of `stackVr`, `PanelCommand`, `parsePanelCommand` and `Config` were found with `rg` (see Dependencies); the changes are additive. |
| Edge case coverage | not-ready | A concrete list exists (below), but the spec's rule "every panel that stays keeps its rectangle, for each operation and position" can't hold when inserting into or removing from the middle of a stack (see Risk 1). |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` and `smoke places`; the Sim PC answered over SSH with an active desktop session and neither iRacing nor the app running at scouting time. |

## Key Patterns

- `Rows.h` - pure header-only code, no iRacing/overlay/config dependency.
  - `Place` = `graph`, `who`, `name`, `linedUp` (default true). `operator==` **ignores `linedUp`**, so round-trip tests must compare it separately.
  - `placeFromConfig( map<string,string> )` returns `Place()` (empty `graph` = off) for anything invalid. For `me` and `reference` it drops `name` and leaves `linedUp` true.
  - `keepsLinedUp( before, after )`: same `who` and `name`. `validDriverName()`: 1 to 128 bytes.
- `StackLayout.h` - `RowRect {x,y,w,h}`, `MIN_ROW_HEIGHT = 30`, `stackWindow()`, `stackRow()`, `stackVr()`.
  - The early return to change is `if( above + below == 0 ) return p;` in `stackVr()`. It becomes `above == 0 && below == 0`.
  - `stackWindow()` and `stackRow()` already work with a negative side, as long as `above + 1 + below >= 1` (the panel count, so never 0 for a valid stack).
- `VrPublisher.h:9-18` - `VrPlacement` defaults: posX 0, posY -0.25, posZ **-0.6**, yaw 0, pitch 20, widthM **0.3**, heightM 0 (follow the window's aspect). The spec's JSON sample shows other values (-0.8, 0.4); it is a sample, not the defaults.
- `Overlay.cpp:288-297` - how placement is read today, including `max( 0.02f, vr_width )`. `Overlay.cpp:417-460` - nudge clamps: yaw/pitch +-90.
- `PanelMessages.cpp` - `getStr`, `getBool`, `getFloat`, `getIndex`, `getPlaceId`, then an `if/else if` chain on `cmd` in `parsePanelCommand()`. It fills a local `PanelCommand c` and assigns `out = c` only on success; a test checks that `out` is untouched on failure.
  - `getIndex()` accepts whole numbers 0 to 100000 and rejects strings and fractions. For `panel`, use it and also require > 0.
  - Builders (`placeCommandJson`, `lineUpCommandJson`, `useLapCommandJson`) fill a `picojson::object` and `serialize()` it.
  - `PanelMessages.h` documents every accepted command in the comment above `parsePanelCommand()`; add the new ones there.
- `Config.cpp:187-253` - `getStringMap()` is the pattern for `getValue()` (find, check `is<picojson::object>()`, insert nothing). `setString()` is the pattern for `setValue()`: `getOrInsertValue( component, key ) = v`, which also replaces a section that isn't an object.

## Dependencies

- `StackLayout.h` `stackVr()` - consumed by `Overlay.cpp:372` (publish) and `tests/telemetry_tests.cpp:829`. Today both sides are always >= 0, so the new condition gives the same result for existing callers.
- `StackLayout.h` `stackWindow()` / `stackRow()` - consumed by `Overlay.cpp:284,371,408,442`, `OverlaySlipAngleFrontRear.h:139,327` and the tests. No change needed.
- `PanelMessages.h` `PanelCommand` / `parsePanelCommand()` - consumed by `main.cpp:495-570` and the tests.
  - `main.cpp:498-499`: a `lineUp` with `panel` has an empty `place`, so `canLineUp()` is false and the command is ignored and logged. Correct for this phase.
  - `main.cpp:536-568`: the new command types would reach the final `else`, match no `case`, then save and reload the config. Nothing sends them in phase 1, so this is harmless and `main.cpp` need not change.
- `Config.h` - included by the app and tests; two added public methods affect no caller.
- `Layout.h/.cpp` - new; used only by the tests until phase 2.
- `iron.vcxproj` (ClCompile 154-171, ClInclude 172-196), `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` (ClCompile and ClInclude groups, `..\` prefix) - files are listed by hand. The test project already compiles `Config.cpp` and `PanelMessages.cpp`.

## Conventions

- **Naming**: PascalCase files and types, camelCase functions, `UPPER_CASE` constants, `m_` members.
- **Style**: `#pragma once`; spaces inside parentheses; braces on their own line; 4 spaces; short comments that explain why. LF line endings. `iron.vcxproj.filters` starts with a BOM: keep it.
- **Imports**: quoted includes from the repo root; tests use `../`.
- **Error handling**: pure code returns false, or an empty/default value, and doesn't log; the caller logs. Check `is<>()` before every `get<>()`, because a mismatch throws.
- **Types**: plain structs with default members. `PICOJSON_USE_RVALUE_REFERENCE=0` and `NOMINMAX` are set in both projects.
- **Testing**: one console exe, `static void test_*()` functions with `CHECK(cond)`, called from `wmain()` (`tests/telemetry_tests.cpp:1917-1977`). A suite saves `g_failures` before its tests and prints `suite <name>: ok` only if it is unchanged. The text must be exactly `suite layout: ok`.
- **Config in tests**: in memory only; never call `g_cfg.save()` or `load()` (comment at `telemetry_tests.cpp:882`).
- **VR geometry test to reuse**: `test_stack_vr()` (`telemetry_tests.cpp:818-848`) turns a row's center by -pitch about x, then yaw about y. `sameRect()` is at line 795. Line 831 of that test also uses `above + below == 0`; change it if the loops get negative sides.

## Edge Cases

- Reading: `stacks` null or not an array; entries, `panels` or numbers of the wrong type; unknown graph; mate without a name; duplicate or non-positive ids; fractional or huge ids; no valid panels; a 5th stack; a 6th panel.
- Numbers: clamp as `double` before casting to `int`, because casting an out-of-range double is undefined. `x`, `y`, and upper limits for `w`/`h` have no clamp in the spec; choose sane ones, since `stackWindow()` multiplies `h` by the row count and `top`.
- Ids: "largest + 1" overflows at `INT_MAX`, and the parser rejects ids above 100000. Skip larger ids when reading.
- Operations: unknown id, 5 panels, 4 stacks, first panel up, last panel down, last panel removed (removes its stack). Each impossible one leaves the layout unchanged.
- Geometry: the anchor row without a panel; all panels above or all below it; `top` of 1 with 1 panel (`above = -1`, `below = 1`, sum 0: the old early return fails here).
- `addStack()`: 4 stacks on 1920x1080, a screen smaller than 800x200, stacks partly off screen, and the fallback spot kept on screen.
- `lineUp` with both `place` and `panel`: not specified; decide on one and test it.

## Risks

1. **Spec contradiction about panels that stay.** The spec and contract goal 4 say adding or removing never moves the panels that stay, "for each operation and position". Rows are contiguous, so that is impossible in the middle of a stack. Following the literal `top` rules gives:
   - Add above panel P: P and everything below it stay; panels above P move up one row.
   - Add below P: P and everything above it stay; panels below P move down one row.
   - Remove the first or last panel: all others stay. Remove a middle one: panels above it stay, those below move up one row.

   Suggested: implement the literal rules, test exactly these outcomes (on screen and in VR), and report the deviation. Don't add gaps or weaken the test silently.
2. **Two-decimal numbers.** `picojson.h:504` writes fractions with 2 decimals by default. Tests that go through JSON text must use values with at most 2 decimals, or a tolerance. Passing a `picojson::value` through `g_cfg` in memory doesn't round, so test serialized text too.
3. **Non-finite numbers.** `picojson::value( double )` throws `std::overflow_error` for NaN and infinity (`picojson.h:249-264`), and parsing `1e999` throws too. `layoutToJson()` must not pass on a non-finite float. A test for NaN sizes can't use that constructor or JSON text; check whether `set<double>()` allows it.
4. **`posX` comparison in `addStack()`.** `1.1 x widthM` isn't exact in float and changes slightly after a save and reload. Compare with a small tolerance.
5. **Name clash later.** `ControlPanel.cpp:40` has its own `struct Panel` in an anonymous namespace. It doesn't include `Layout.h` or `PanelMessages.h` today, so phase 1 is fine, but including `Layout.h` there would make `Panel` ambiguous. Keep `Layout.h` out of `PanelMessages.h` and `ControlPanel.h`.
6. **Dropped data.** Unknown keys and skipped entries are lost on the next save. The spec accepts this.
7. **Shared test machine.** `smoke places` needs John's logged-in desktop and uses it; it refuses to start while iRacing or the app is running. No local compiler exists on the Mac, so each check is a round trip over SSH.

Decision log: no logged decision's reason is contradicted by the code. `Place_*` and `StackedTeammates` code still exists, as expected; phase 2 removes it.
