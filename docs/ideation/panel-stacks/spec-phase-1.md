# Implementation Spec: Panel Stacks - Phase 1: Layout model

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Add the new layout as pure, unit-tested code next to the current four places. Nothing visible changes: the overlay, page and menu keep using `Place_*` until phase 2.

A **layout** is up to 4 **stacks**; a stack is 1 to 5 **panels** from top to bottom. A panel is an id plus the existing `Place` (`graph`, `who`, `name`, `linedUp`). It is saved as one list in `config.json`, so there are no per-stack sections to clean up when a stack is removed.

**Anchor rule.** A stack saves the rectangle and VR placement of one *anchor row*, plus `top`: the row number of its first panel relative to the anchor row (0 at creation). Adding above does `top -= 1`; removing the first panel does `top += 1`; nothing else touches the anchor. So panels that stay never move, and no saved coordinate is recalculated. This matters because `config.json` numbers are written with 2 decimals (the patched `picojson.h`): recalculating a tilted VR position on every change would drift. The anchor row need not contain a panel. In `StackLayout.h` terms: `above = -top`, `below = panels.size() - 1 + top`; either can be negative.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Free stacks of ordinary panels** — rejected: four fixed places around the user's own slip graph. John wants graphs in separate spots, layouts without his own slip graph, and an easier setup.
- **Everyone starts empty** — rejected: converting existing rows into one stack. Nobody has anything configured yet.
- **At most 4 stacks of 5 panels** — rejected: 8 stacks, or 2. Enough locations while limiting the time spent on iRacing's render thread.
- **This work merges before the front/back layers plan** — rejected: layers first. Layers add a few settings to the new panel format.
- **Phase 2 tests use the window; menu steps return in phase 3** — rejected: leaving the lineup and reference checks unchanged through phase 2.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: `tests/telemetry_tests.cpp`, a console exe built and run on the Sim PC over SSH.

**Why this approach**: Everything in this phase is pure code; there is no local Windows compiler on the Mac.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Layout.h` | `Panel`, `Stack`, `Layout`, limits and the layout operations |
| `Layout.cpp` | Operations, and conversion to and from `picojson::value` |

### Modified Files

| File Path | Changes |
| --- | --- |
| `StackLayout.h` | `stackVr()` must accept negative `above`/`below` |
| `Config.h` | `getValue()` / `setValue()` for a raw `picojson::value` |
| `Config.cpp` | Same |
| `PanelMessages.h` | New panel commands and their JSON builders |
| `PanelMessages.cpp` | Same |
| `iron.vcxproj` | Add `Layout.h`, `Layout.cpp` |
| `iron.vcxproj.filters` | Same |
| `tests/telemetry-tests.vcxproj` | Add `Layout.cpp` |
| `tests/telemetry_tests.cpp` | New tests and `suite layout: ok` |

## Implementation Details

### Layout model

**Pattern to follow**: `Rows.h` (pure code, `placeFromConfig` treats anything invalid as absent), `StackLayout.h`

```cpp
static const size_t MAX_STACKS = 4, MAX_PANELS = 5;

struct Panel { int id = 0; Place show; };           // id: unique in the layout, > 0
struct Stack
{
    int                id = 0;                      // unique among stacks, > 0
    RowRect            row = { 0, 0, 800, 200 };    // the anchor row on screen
    VrPlacement        vr;                          // the anchor row in VR
    int                top = 0;                     // row number of panels[0]; the anchor row is 0
    std::vector<Panel> panels;                      // top to bottom, never empty
    int above() const { return -top; }
    int below() const { return (int)panels.size() - 1 + top; }
};
struct Layout { std::vector<Stack> stacks; };

Layout          layoutFromJson( const picojson::value& v );   // `v` = the "stacks" array
picojson::value layoutToJson( const Layout& l );

const Stack* findStack( const Layout& l, int stackId );
const Panel* findPanel( const Layout& l, int panelId, const Stack** stack = nullptr );

// All return false and change nothing when impossible (unknown id, at the limit, already first/last)
bool addStack( Layout& l, const Place& show, int screenW, int screenH );
bool addPanel( Layout& l, int panelId, bool above, const Place& show );
bool setPanel( Layout& l, int panelId, const Place& show );
bool setLinedUp( Layout& l, int panelId, bool on );
bool movePanel( Layout& l, int panelId, bool up );             // swaps two neighbours
bool removePanel( Layout& l, int panelId );                    // the last one removes its stack
```

**JSON** (section `Layout`, key `stacks`):

```json
{ "Layout": { "stacks": [ {
  "id": 1, "x": 100, "y": 100, "w": 800, "h": 200, "top": -1,
  "vr_pos_x": 0, "vr_pos_y": -0.25, "vr_pos_z": -0.8, "vr_yaw": 0, "vr_pitch": 20, "vr_width": 0.4, "vr_height": 0,
  "panels": [ { "id": 1, "graph": "slip", "who": "me" },
              { "id": 2, "graph": "brake", "who": "mate", "name": "Pauly", "lined_up": "off" } ]
} ] } }
```

**Key decisions**:

- Panel keys keep today's names and meaning (`graph`, `who`, `name`, `lined_up`), so parse a panel by collecting its string values into a map and calling `placeFromConfig()`; `lined_up` is written only as `"off"`. The planned front/back layers can add keys here.
- **Tolerant reading**: skip an entry that isn't an object, a panel that `placeFromConfig()` calls off, a duplicate or non-positive id, a stack without valid panels, and everything over the limits. Missing or non-finite numbers get the default. Clamp `w`/`h` to at least 30 (`MIN_ROW_HEIGHT`), `top` to ±1000, `vr_width` to at least 0.02, yaw and pitch to ±90.
- New ids are the largest existing id + 1 (panels across all stacks).
- `setPanel()` keeps `linedUp` only when `keepsLinedUp()` says so.
- `addStack()` picks a **free spot**: 800x200, first position on a left-to-right, top-to-bottom grid with a 40 px margin that doesn't overlap any existing stack's whole window (`stackWindow()`); when nothing is free, 40 px right of and below the newest stack's window, kept on screen. Its VR placement is the `VrPlacement` default moved sideways by 1.1 x `widthM` times the first of 0, 1, -1, 2 whose `posX` no other stack uses.

**Implementation steps**:

1. Write the failing tests, then `Layout.h` / `Layout.cpp`.
2. In `stackVr()` replace the early return `above + below == 0` by `above == 0 && below == 0`: with a negative side the sum can be 0 while the panel has moved. The rest of the formula already holds.
3. Add the files to both projects by hand.

**Feedback loop**:

- **Playground**: a `suite layout` block in `tests/telemetry_tests.cpp`, printed as `suite layout: ok` only if it added no failures (same as the existing suites).
- **Experiment**: layouts with 0, 1 and 4 stacks and 1 and 5 panels; add above five times then once more; remove first, middle and last; yaw 30 / pitch 20.
- **Check command**: `tests/sim-pc.sh unit`

### Config access

```cpp
// A null value when missing. Doesn't add anything.
picojson::value getValue( const std::string& component, const std::string& key );
void            setValue( const std::string& component, const std::string& key, const picojson::value& v );  // adds the section when missing
```

### Panel commands

**Pattern to follow**: `parsePanelCommand()`, `placeCommandJson()` in `PanelMessages.cpp`

```
{"cmd":"addPanel","at":"new"}                       a new stack in a free spot
{"cmd":"addPanel","at":"above","panel":3}           or "below"
{"cmd":"setPanel","panel":3,"graph":"brake","who":"mate","name":"Pauly"}
{"cmd":"lineUp","panel":3,"on":false}
{"cmd":"movePanel","panel":3,"up":true}
{"cmd":"removePanel","panel":3}
```

- `panel` must be a whole number > 0. An added panel starts as the user's slip angle (`{ "slip", "me" }`); it is changed with `setPanel`.
- The parser checks only the shape; whether a panel exists or fits is the layout operations' job.
- Add enum values `AddPanel, SetPanel, MovePanel, RemovePanel`, reuse `LineUp`, and add fields `int panel` and `std::string at`. The old `place` command and `lineUp` with `place` stay valid until phase 2.
- Builders: `addPanelJson(at, panel)`, `setPanelJson(panel, Place)`, `lineUpPanelJson(panel, on)`, `movePanelJson(panel, up)`, `removePanelJson(panel)`.

**Feedback loop**: round-trip each builder through the parser; reject panel 0, -1, 1.5, "3" and missing; reject `at` "left"; reject an unknown graph and a mate without a name. Check: `tests/sim-pc.sh unit`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Layout reading, writing, operations, geometry, commands, Config values |

**Key test cases**:

- A layout with every field set reads back as written, also through `g_cfg` in memory.
- Damaged input: not an array, wrong types, unknown graph, duplicate ids, 5 stacks, 6 panels, NaN sizes.
- For each operation and position: the screen rectangle of every panel that stays (`stackWindow()` plus its row) is unchanged, and so is its center in VR with yaw 30 / pitch 20, also after writing and reading the layout.
- Removing the anchor row's panel, and removing until only a panel above or below it is left.
- A new stack overlaps no other for 1 to 4 stacks on 1920x1080; on a screen that is too small it still lands on screen.
- Moving the first panel up or the last one down returns false.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Hand-edited, damaged layout | Skip the bad entries; never throw (check types before every `get<>`) |
| Impossible operation | Return false; the caller logs and ignores the command |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Layout reading | Throws on a wrong type | Hand-edited file | App exits | Type checks, damaged-input tests |
| Layout reading | Dropped entries lost on the next save | A 6th panel in the file | That panel disappears | Accept; limits are documented |
| Anchor rule | Panels move when others are added | `stackVr()` early return | Visible jump in VR | Tests with tilt and negative sides |
| Ids | Reuse after removing the newest panel | Remove, then add | A late command hits the new panel | Accept; phase 2 applies removal before the next command |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke places   # nothing visible may change in this phase
```

## Rollout Considerations

- Additive only. **Rollback plan**: drop the commit.
