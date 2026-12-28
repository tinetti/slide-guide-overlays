# Implementation Spec: Panel Layers - Phase 1, Metrics: data and drawing

**Contract**: ./contract.md
**Estimated Effort**: XL

## Technical Approach

A panel stops being one `Place` and becomes two short lists of metrics. A metric is a graph and a driver, where the driver is `me`, `reference`, `mate1` or `mate2`. The two names behind `mate1` and `mate2` are saved once, next to the stacks. All rules (limits, clashes, promotion) live in one pure operation, `dropMetric()` in `Layout.cpp`, which the page (phase 2) and the menu (phase 3) both use through one command.

Old layouts are converted once at startup in memory and saved, so everything else only knows the new format.

Drawing is split: first every metric of a panel gets its new sample, then guides, background, foreground and one title are drawn. The look is F6 in `mockup/back-layer-new-look.html` and the right side of `mockup/metrics-palette.html`.

Not released on its own. The page and the menu keep their present controls, which act on the first foreground metric (the bridge below).

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **1 to 3 foreground and 0 to 2 background metrics** — rejected: Exactly two layers of one graph each (the plan of 2026-12-27); 2 and 1; no limit. John's choice on 2026-12-28; a limit keeps the frame rate goal testable
- **Driver tabs above the palette** — rejected: A driver list on each metric, or a grid of all drivers and graphs. John's choice; stays small
- **Own color per metric, and the same graph for two drivers not together in front** — rejected: Allowing everything in other shades, or refusing pairs that look alike. John's choice
- **Teammate slots, set in one place** — rejected: A person per metric, as panels have today. John's choice; every panel follows when another teammate drives
- **Foreground row on the top half, background row on the bottom half** — rejected: One row with the word behind between them. John's choice after trying both
- **No Lined up choice** — rejected: A checkbox per panel or metric. John agreed; metrics that aren't lined up can't be compared
- **A resizable window that remembers its size** — rejected: A fixed size. John agreed; 960 x 1000 nearly fills a 1080p screen
- **The menu on each panel is part of the MVP** — rejected: Only dragging in the window. It is the only way without WebView2
- **Back slip as a fill only, 25%, slightly washed out** — rejected: Lines in the back, yellow and pink, gray lines, or a gray area. John's choice from mockups with his own laps
- **Front slip fill at 75%** — rejected: 0 to 50%, or the back drawn above the fill. John's choice (F6); his lap stands out more
- **The 75% fill applies to every slip panel** — rejected: Only panels with a back layer. The graph doesn't change when a back layer is switched on or off
- **A teammate in the background keeps the panel visible off track, as one in the foreground does** — rejected: Only the foreground decides. Otherwise a watched teammate disappears
- **The line-up check has its own result line and a case that must be apart** — rejected: Only the exit code of the existing lineup case. Critic blocker: that case passes today without a background or reference lap, and its proof used the Lined up switch, which goes
- **One smoke all run instead of a criterion per existing case** — rejected: Eleven separate runs. One build, and several cases change with the page anyway
- **The phases aren't released one by one** — rejected: Keeping the old controls complete until the new ones exist. The old lists would be rewritten twice

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for data and rules; `tests/sim-pc.sh smoke metrics` for drawing.

**Why this approach**: the rules are pure code; only the drawing needs the real window.

Runs share one PC and wait for each other. Never start two at once.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `testdata/metric_drops.json` | Table of drops with the layout before and after, used by the unit tests and in phase 2 by the page's test |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `Metric` replaces `Place`; Title Case labels; clash rule; metric names |
| `Layout.h`, `Layout.cpp` | Metric lists, teammate slots, conversion, `dropMetric()`, `setMate()` |
| `PanelMessages.h`, `PanelMessages.cpp` | Commands `dropMetric` and `setMate`, state, the bridge; `lineUp` goes |
| `OverlaySlipAngleFrontRear.h` | Drawing, histories per metric, menu bridge |
| `TeamTelemetry.h`, `TeamTelemetry.cpp` | `team_row()` loses `linedUp` |
| `main.cpp` | Conversion at startup and after `loadSettings`, commands, rename of the user's own name |
| `ui/panel.html` | Bridge only: the Lined up box goes, Title Case labels, colors of `LINES` |
| `tests/telemetry_tests.cpp` | Suite `metrics`; existing layout, message and line-up tests follow |
| `tests/smoke.ps1`, `tests/sim-pc.sh`, `tests/sim-pc.ps1` | New case `metrics`; `lineup`, `graphs`, `reference`, `menu`, `choices` follow |

## Implementation Details

### Metrics and the layout

**Pattern to follow**: `Layout.cpp` as it is: operations return false and change nothing when impossible.

```cpp
// Rows.h
struct Metric { std::string graph, who; };   // who: "me", "reference", "mate1" or "mate2"
bool operator==( const Metric&, const Metric& );
bool validMetric( const Metric& m );
// Not together in the foreground: the same graph, or "inputs" with "throttle", "brake" or "steering"
bool metricsClash( const Metric& a, const Metric& b );

// Layout.h
static const size_t MAX_FRONT = 3, MAX_BACK = 2;
struct Panel  { int id; std::vector<Metric> front, back; };      // front is never empty
struct Layout { std::vector<Stack> stacks; std::string mates[2]; };  // UTF-8; empty = nobody

Layout layoutFromJson( const picojson::value& stacks, const picojson::value& mates );
picojson::value layoutToJson( const Layout& l );      // the stacks
picojson::value matesToJson( const Layout& l );       // ["Austin",""]

// Where a metric is dropped. Above, Below: a new panel there. Remove: `panel` is ignored.
enum class DropAt { Front, Back, Above, Below, NewStack, Remove };
enum class DropResult { Done, WentToBack, Promoted, AlreadyHere, Full, Clash, NeedsForeground, TooManyPanels, TooManyStacks, LastMetric, Invalid };
// from: the panel it is dragged out of, 0 = a new metric. The first three results changed the layout.
DropResult dropMetric( Layout& l, const Metric& m, int from, DropAt at, int panel, int screenW, int screenH );
bool setMate( Layout& l, int slot, const std::string& name );   // slot 0 or 1; false if the other slot has them

// Old panels ("graph", "who", "name", "lined_up") to the new format. False if there was nothing to convert.
bool convertOldLayout( const picojson::value& stacks, const std::string& myName, Layout& out, std::vector<std::string>& leftOut );
```

config.json, section `Layout`: `"mates":["Austin",""]` and per panel `{"id":1,"front":[{"graph":"slip","who":"me"}],"back":[{"graph":"slip","who":"reference"}]}`.

**The rules of dropMetric**, the same as `drop()` in `mockup/metrics-palette.html`, which is the reference:

1. `Remove` needs `from`.
2. On a panel that already has the metric: `AlreadyHere` if it is in that row already, or if it comes from another panel. From the palette, or within the panel, it changes rows.
3. In front, with a clash there: it goes to the background instead (`WentToBack`). If that is full: `Clash`.
4. To the background of a panel whose foreground would be empty: the first background metric moves to the foreground (`Promoted`). Without one: `NeedsForeground`.
5. The row is full: `Full`.
6. `Above` and `Below` a panel, and `NewStack`, make a panel with only this metric. Use `addPanel()` and `addStack()`, so `top` (the anchor rule) stays right. The limits are checked before the old panel goes.
7. When the panel it left has no foreground: the first background metric is promoted, or the panel goes with `removePanel()`.
8. If no panel would be left: `LastMetric`.

Work on a copy and assign it at the end.

**Key decisions**:

- Reading leaves out invalid, repeated, clashing and surplus metrics. A panel whose foreground is empty after that gets its first background metric in front, or is left out.
- `Place`, `setPanel()`, `setLinedUp()`, `keepsLinedUp()`, `canLineUp()` and `placeFromConfig()` go. `addPanel()` and `addStack()` take a `Metric`.
- Conversion gives the slots to the first two different names in reading order that aren't `myName`, then to `myName` if there is room. Panels for others are left out, and their names returned for the log. Stacks keep id, place and `top` (one more for each left-out panel at the top, as `removePanel()` does). If nothing remains, `orStartLayout()` applies.
- `main.cpp` converts after loading the settings and before the first `handleConfigChange()`, and again after `loadSettings`. `myName` there is `General.team_name`, or else `General.iracing_name`. It saves, and logs `layout: converted` or `layout: converted, left out panels for <names>`.
- When the user's own name changes, it changes in the slots. If the other slot has the new name already, this one becomes empty.

**Implementation steps**:

1. Write `testdata/metric_drops.json`: at least one case per rule and result, each `{"name","before","mates","drop","result","after"}` with only ids and metrics in the layouts.
2. Write the failing tests, then `Rows.h` and `Layout`.
3. Conversion with its tests.

**Feedback loop**:

- **Playground**: `test_metric_drops()` reading the table (found like `testdata/hmac_vector.txt`), `test_metrics_json()`, `test_metrics_convert()`, all in a suite that prints `suite metrics: ok`
- **Experiment**: 0, 1, 3 and 4 foreground metrics; 2 and 3 background; Inputs with Brake; three teammates, and the user's own name first, last and alone; ids of 0, repeated and missing; `front` as a string
- **Check command**: `tests/sim-pc.sh unit`

### Commands and state

**Pattern to follow**: `placePanel` in `parsePanelCommand()` and `changeLayout()`

```
{"cmd":"dropMetric","graph":"slip","who":"mate1","from":3,"at":"front","panel":4}
     from: optional, a panel. at: "front", "back", "above", "below" (with panel), "new" or "remove" (without)
{"cmd":"setMate","slot":1,"name":"Austin"}      slot: 1 or 2. name: up to 128 bytes, empty = nobody
```

- State: per panel `id`, `front`, `back` (arrays of `{graph, who}`); top level `mates` (2 names) and `people` (`{name, label}`: names heard from and those in the slots, sorted; then the user's own name, labeled with " (relay)" behind it).
- `at:"new"` selects the new stack and turns Move & resize on, as `addPanel` does.
- Builders `dropMetricJson()` and `setMateJson()`.

**The bridge**, removed in phases 2 and 3: `setPanel` keeps its form and changes the first foreground metric. A person's name uses the slot that has it, else an empty slot, else slot 1. A clash with another foreground metric refuses it. The state also has `graph`, `who` and `name` of the first foreground metric in the old form, and `drivers`. No new controls for the bridge.

**Feedback loop**:

- **Playground**: `test_panel_command()` and `test_panel_state()`
- **Experiment**: every `at`, with and without `panel` and `from`; slot 0, 1, 2, 3; a name of 128 and 129 bytes; `lineUp` is refused now
- **Check command**: `tests/sim-pc.sh unit`

### Drawing

**Pattern to follow**: `drawPanel()`, `drawRow()` and `drawGraphRow()`, which this replaces

```cpp
struct MetricView { std::string label; bool live; };       // for the title
MetricView sampleMetric( const Metric& m, Trace& t, ... ); // source, history rules and the new sample
void drawGuides( const Panel& p, float h );                // center line, zero line, target zone
void drawMetric( const Metric& m, const Trace& t, bool back, float h );
void drawTitle( const std::vector<MetricView>& front, const std::vector<MetricView>& back );
```

**Key decisions**:

- Histories: one `Trace` per panel id and metric. A metric that stays in the panel keeps its curve, also when it changes rows. Changing the person in a slot restarts the traces of that slot.
- Order: guides, background metrics from last to first, foreground from last to first, title. Each metric draws its fill, then its lines.
- Guides: the center line if any metric has a center; the zero line and the green zone if slip is in the foreground.
- Background: slip is only the two gap areas at 25% in #f09a45 and #6398ee, whatever `show_balance_fill` says. Others are 1.5 pixel lines at 45%: throttle #85df78, brake #e34a5b with its area at 15%, steering #eaecee, the rest in their own color.
- Foreground: as today, with `BALANCE_FILL_OPACITY` 0.75 and these colors at 90%: speed #ffd84a, G lateral #c39bff and forward #ff7ac6, delta #35dcd5, yaw #c49a6c. Brake alone gets no area in front, as today.
- Always lined up when possible: `team_row()` decides as it does with `linedUp` true. The user's own name stays live.
- Title: one line, foreground names separated by ", ", then " / " and the background names at 55% of the opacity. Names are "Slip Angle", or "Slip Angle (Austin)", "(Reference)", "(Teammate 2)" for an empty slot. Notes go into the parentheses: "Slip Angle (Austin, not here yet)", "Slip Angle (Reference, none yet)", "Lap Delta (no best lap yet)", "Slip Angle (John, relay)". Speed and G-Forces name their scale only when they are the panel's only metric: "Speed 0-200 mph (Austin)", "G-Forces +/-3, side purple, forward pink". A metric without live data is dimmed as today. Too long: cut at the panel's width with an ellipsis (DirectWrite trimming). The network icon goes, because the names say it.
- `show_readout` stays and shows the first foreground slip.
- `canEnableWhileNotDriving()`: any metric, front or back, of a slot with a person.
- An empty slot draws a flat line, like a teammate who isn't driving.

**Feedback loop**:

- **Playground**: the smoke case `metrics`, first with one panel of 3 + 2 metrics
- **Experiment**: each graph in front and behind; a teammate who leaves while in the background; off track with a teammate only behind; a panel 200 and 800 pixels wide with five names
- **Check command**: `tests/sim-pc.sh smoke metrics`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `metrics`: the drop table, reading and writing, damaged input, conversion, slots, commands, state, names |

### Smoke Tests

| Case | Coverage |
| --- | --- |
| `metrics` (new) | Criterion 3 of the contract. Several graphs at once in several stacks, as `Test-Graphs` does. Own color detectors for background colors; the 75% fill must not count as a line in `CountTrace` and `TopCenter` |
| `lineup` | Teammate and reference lap in front and behind; on pit road the columns must be apart (this replaces the Lined up switch as proof). Prints `suite lineup-metrics: ok` |
| `graphs`, `reference` | New colors and titles |
| `menu`, `choices` | Without Lined up; layouts in the new form |

- `New-Stack` gets a form for lists, for example `'slip me + steering me / slip reference'`; `Get-Layout` prints the same form. The names of the slots are a parameter of `Get-LayoutJson`.
- The conversion step writes an old config.json with three teammates, checks the result and the log line, changes something, and restarts.
- Each case must finish within 120 seconds.
- `SMOKE_FORCE_FAIL=1` must still make every case fail.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Conversion | Layout lost | An old file read by code that expects the new format | The user starts over | Convert before the first read; smoke step with a real old file |
| Conversion | Own data takes a teammate's slot | The user's own name comes first | A teammate's panels go | Own name last; unit test |
| dropMetric | Half a change | A refusal after the source panel was changed | A metric disappears | Work on a copy |
| dropMetric | Stack moves | A panel removed or added at the top without `top` | The overlay jumps | Only through `addPanel()` and `removePanel()`; test the window's rect |
| Traces | Old curve under a new name | Another person in a slot | Wrong comparison | Restart by person |
| Drawing | Frame rate | 20 panels of five metrics | iRacing slows down | One geometry per line as today; no layers or effects. John measures |
| Title | Name with other characters | UTF-8 names from the network | Cut in the middle of a character | Convert first, let DirectWrite trim |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke metrics lineup graphs reference menu choices stacks
```
