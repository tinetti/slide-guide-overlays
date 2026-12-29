# Implementation Spec: Corner Practice - Phase 2: Corner delta bar

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

A new graph `cornerDelta` ("Corner Delta") that is a strip along the top of a panel, one section per pass of a corner. It works like the gear strip: a history of whole numbers per sample, here the number of the pass from `CornerBoard::pass()`. The color is looked up when drawing with `CornerBoard::delta( pass )`, so the section of the current corner changes color as a whole and is fixed at the corner's end.

Everything else in the panel moves below the strip.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice` (never in the main checkout), on the branch `ideation/corner-practice`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `f91462b`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The app counts corners itself, by rules that the user can change, when a reference is loaded**: rejected: Correcting single numbers per track, or a table of official numbers. John's choice; the rules work on every track without maintenance
- **Colors follow the corner live and are fixed at the next corner**: rejected: Only a final color, or judging the corner without its straight. Quick, and a slow exit still counts
- **Single passes count, from full laps and Active Reset**: rejected: Only corners of complete laps. John practises both ways
- **The list shows three times and one difference**: rejected: Differences only, or columns that can be chosen. John's choice; fewer settings
- **Green and red shades by the size of the difference**: rejected: Racing colors with purple. Shows how much, not only which way
- **Flashes 0.25 s apart by default, adjustable**: rejected: 1 s, 0.5 s or fixed distances. John's choice
- **BEST is the best clean pass of this session**: rejected: Best ever, or the corners of the best lap. Shows whether today's practice works, also with Active Reset
- **The app keeps the driven times by track position for the session, and cuts them into corners again when the corners change**: rejected: Keeping one best and last time per corner. With the best lap as reference, every new best lap would otherwise empty the list
- **List and marker are overlays of their own**: rejected: A new kind of panel in a stack. Everything in a stack assumes a graph over time with rows of equal height
- **Eight VR slots, falling back to four when an older mapping is still open**: rejected: Sharing the four slots. The list or marker would silently be missing next to four stacks
- **The list and the marker are off until the user switches them on**: rejected: On by default. Teammates who update shouldn't get three new windows
- **One smoke case for all three features**: rejected: One case each. A full run takes about 267 s of the 300 s limit
- **A reference without times by position (a lap saved by an old version, or imported from Garage 61 before this) gives corners and the marker, but no times; the list says to import or save it again**: rejected: Estimating the times from the speed. The car's line is longer or shorter than the track's middle, so an estimate can be off by more than the 0.05 s that count as equal
- **The bar, list and marker use the new rules; the optimum laps keep cornerBorders() with its fixed values. Both share the search for full-throttle stretches**: rejected: The adjustable rules for the optimum laps too. Critics: the contract didn't say which; this is the smaller change, and settings for the display don't affect lap times
- **The distance before the lift is calculated from the reference's speed and times**: rejected: Reading the track's length from iRacing. Critic: the app doesn't know the length; laps already have speed
- **Corner delta is only for the user (me)**: rejected: Every driver, like all other metrics. Critic: corner times for teammates are out of scope, so it would have no meaning for them
- **Hide panels and the switches for monitors and VR also control the list and the marker**: rejected: Switches of their own for each place. Critic: new overlays would ignore them; for the user they are all panels
- **In the fallback with four slots, stacks go first, and the window says that iRacing must be restarted for the rest**: rejected: Leaving something out without a word. Critic: the list or marker would silently be missing
- **Phase 1 first checks in a recorded .ibt what Active Reset does to time, position and incident count**: rejected: Simulating it from a guess. Critic: the simulated reset could pass while the real one fails
- **The acceptance check reads the saved output of a full smoke run on the same code**: rejected: Running all cases in the check. Critic: the verifier stops a command after 120 s
- **The VR slot tests get a new suite, vrslots-eight**: rejected: Extending the suite vrslots. Critic: its line is already printed today, so the check would pass without the feature

## Feedback Strategy

**Inner-loop command**: `bun test tests/panel-rules.test.js` for the page's rules, `tests/sim-pc.sh unit` for the rest

**Playground**: the unit tests (`tests/telemetry_tests.cpp`) for pure code, the smoke case `corners` for what is drawn, and `ui/panel.html` in a normal browser (sample state) for the page.

**Why this approach**: the rules exist twice (app and page) and are compared by shared cases; colors and geometry are pure functions.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `CornerDisplay.h` | Pure: colors, texts and sections of the bar, later also the list and the marker |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `GRAPHS` (67), `validMetric()` (284), comment at `graphValues()` |
| `Layout.cpp` | Only if a rule for metrics doesn't come from `validMetric()` |
| `LayoutShare.cpp` | One new character in `CODES` (9), for `me` only |
| `OverlaySlipAngleFrontRear.h` | History, strip, height, menu |
| `ui/panel.html` | `GRAPHS` (423), the valid drivers (459), `LINES` (536), `drawPlot()` (569), the palette (936) |
| `testdata/metric_drops.json` | Cases with `cornerDelta` |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | New file |
| `tests/telemetry_tests.cpp` | Suite `corner-display`; loops over all graphs (681, 5704) |
| `tests/smoke.ps1` | Case `corners`; lists of ids and labels (3151, 3443) |
| `CLAUDE.md` | The new metric |

## Implementation Details

### 1. The metric

- Valid only with `who` = `me`. Put the rule in `validMetric()`, so that layouts, files, shared layouts and commands refuse the rest, and in the page's copy. The palette shows the chip only while "me" is the chosen driver, and the panel menu offers it only there.
- Clash and front/back rules are those of any other graph. In the back it looks the same.
- `graphNeedsExtra()` is false for it.
- Sharing: one unused character for `me`. The unit test that wants a code for every driver must ask `validMetric()` instead of being weakened. Older versions drop the unknown character.

**Feedback loop**: **Playground** `testdata/metric_drops.json`. **Experiment**: add it to a panel, twice, with `who` = `mate1`, move it to the back, make a panel of it alone. **Check command**: `bun test tests/panel-rules.test.js`

### 2. Colors

```cpp
static const float CORNER_EQUAL = 0.05f, CORNER_FULL = 0.3f;    // seconds
unsigned cornerColor( float delta );    // 0xRRGGBB. Gray for NAN and within CORNER_EQUAL, green below, red above
std::string cornerDeltaText( float delta );     // "+0.09", "-0.15", "" for NAN
```

From 0.05 to 0.3 s the color goes evenly from a weak to the full green or red, then stays. The weak one must already differ clearly from the gray, and NAN has a darker gray than "equal". Dark text (`0x14171c`) or white, whichever has more contrast. Use the same colors in the page.

### 3. The strip

**Pattern to follow**: `drawGearStrip()` (`OverlaySlipAngleFrontRear.h:908`), `driverSections()` (`DriverStrip.h:103`)

- `Trace` gets `std::vector<int> passes` (-1 = none), handled in `resizeHistory()`, `sampleMetric()` and `restartHistory()`. Add with `addGears()`. A new reference doesn't clear it: passes keep their own difference.
- Height as the gear strip in front (`gearStripHeight( h, false )`), also in the back. At most one in a panel.
- Give the curves the area between the top strip and the bottom strips with a translation, so guides, tint and curves need no change of their own. The title and readout move down with them; the gear strips, drivers' strip and menu button stay at the bottom. A panel without the metric is drawn exactly as before.
- Each section shows the corner's number and the difference where they fit (`2 +0.09`), else only the number, else nothing. A thin dark line separates two sections.
- Move & resize without driving: made-up sections in green, gray and red.
- The title says why nothing shows: `Corner Delta (no reference lap)`, `(no corners found)` or, if `hasTimes()` is false, `(import the reference again)`.

**Implementation steps**: pure functions with tests; the history; drawing; the page; the smoke case.

**Feedback loop**: **Playground** the smoke case with `CornerPlan`. **Experiment**: a faster and a slower corner; the current section before and after its end; with a gear and a drivers' strip in the same panel; a row of 30 px. **Check command**: `tests/sim-pc.sh smoke corners`

### 4. The page

A chip like the others. `drawPlot()` draws a sample strip along the top with three sections and moves the rest down.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `corner-display` (`suite corner-display: ok`): colors at 0, ±0.05, ±0.051, ±0.3, ±1 and NAN; texts; sections; metric rules, reading and sharing a layout with it |
| `tests/panel-rules.test.js` | The shared cases |
| `tests/smoke.ps1` | Case `corners`: color of a faster and a slower corner; the current section changes color before the corner ends; curves start below the strip |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Strip | Flickers between colors | Difference near a limit | Restless | Even change of color; gray only within 0.05 s |
| Strip | Current section empty | After a reset into a corner | Dark gray | Intended: no start, no time |
| Layout | Old app reads a new layout | Teammate on an older version | Metric missing | Existing rule: unknown metrics are left out |
| Panel | No height left for curves | Row of 30 px with several strips | Curves squashed | The existing minimum height for graphs |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-display: ok'
tests/sim-pc.sh smoke corners palette choices graphs gear metrics menu drivers layoutfile share
```
