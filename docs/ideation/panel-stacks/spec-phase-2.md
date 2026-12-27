# Implementation Spec: Panel Stacks - Phase 2: Stacks on the desktop

**Contract**: ./contract.md
**Estimated Effort**: XL

## Technical Approach

Switch the app to the phase 1 layout. `OverlaySlipAngleFrontRear` becomes "one stack": it gets a stack id, draws that stack's panels, and `main.cpp` creates and deletes one instance per stack whenever the config changes. The Slide Guide window gets controls for stacks and panels. The four places, the fixed own row, the carry-over and the old menu are deleted.

**Shared and per-stack settings.** The config section `OverlaySlipAngleFrontRear` keeps everything shared: `enabled`, `vr_enabled`, `scroll_speed`, colors, `corner_radius`, hotkeys and the car geometry (also read by `TeamTelemetry.cpp` and `ReferenceLap.cpp`). `m_name` stays that section for every instance. Only position, size and VR placement come from the stack. The class and section keep their names; renaming would lose settings and add noise.

**VR in this phase**: only the first stack in the list publishes, through the unchanged `VrPublisher`. Phase 4 adds the rest.

**Not released on its own**: the overlay's menu button is gone until phase 3, and with it the only way to choose a reference lap by hand (`.ibt` import still works).

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Free stacks of ordinary panels** — rejected: four fixed places around the user's own slip graph. John wants graphs in separate spots, layouts without his own slip graph, and an easier setup.
- **Everyone starts empty** — rejected: converting existing rows into one stack. Nobody has anything configured yet.
- **Controls in the window and in a menu on each panel** — rejected: window only. John's choice, although it is more to build.
- **At most 4 stacks of 5 panels** — rejected: 8 stacks, or 2.
- **All stacks appear in VR, each with its own position** — rejected: one chosen stack, or one flat panel (phase 4).
- **Phase 2 tests use the window; menu steps return in phase 3** — rejected: leaving the lineup and reference checks unchanged. They click a menu that this phase removes.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke stacks`

**Playground**: the real app on the Sim PC with a simulated iRacing session; `ui/panel.html` opened in a browser on the Mac for page layout (it shows sample state there).

**Why this approach**: Windows, config and page have to work together; only the smoke harness sees all three.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Overlay.h` | Placement read/write become virtual; `getStack()` stays |
| `Overlay.cpp` | `configChanged()`, `saveWindowPosAndSize()`, `nudgeVr()` use them |
| `OverlaySlipAngleFrontRear.h` | One instance per stack; no main row; traces by panel id; menu code removed |
| `main.cpp` | Create/delete stacks, new commands, state, rename; remove places and carry-over |
| `Rows.h` | Remove `PLACE_IDS`, `countRows()`, `carryOver()`; fix comments |
| `StackLayout.h` | Comments: anchor row instead of the user's own row |
| `PanelMessages.h` | State carries stacks; old place commands removed; `driverEntries()` takes a list of `Place` |
| `PanelMessages.cpp` | Same |
| `ui/panel.html` | Stack and panel controls instead of the four rows |
| `tests/telemetry_tests.cpp` | Remove place and carry-over tests; adapt the state, driver and command tests |
| `tests/smoke.ps1` | Layout helpers; `places` becomes `stacks`; other cases adapted |
| `tests/sim-pc.sh` | Case list: `stacks` instead of `places` |
| `tests/sim-pc.ps1` | Same (`ValidateSet`) |

## Implementation Details

### Overlay placement

**Overview**: Let a subclass decide where position, size and VR placement live. `OverlayDebug` keeps the base behavior.

```cpp
struct OverlayPlacement { RowRect row; VrPlacement vr; };
virtual OverlayPlacement readPlacement();                        // base: the section m_name, as today
virtual void             writePlacement( const OverlayPlacement& p );  // in memory only; callers save
```

- `configChanged()`: `readPlacement()`, then `getStack()` + `stackWindow()` as now. `vr_enabled`, `corner_radius` and `background_col` still come from `m_name`.
- `saveWindowPosAndSize()`: `stackRow()`, then `writePlacement()` and `g_cfg.save()`. `nudgeVr()` reads, changes and writes the placement; it must not save.
- `stackWindow()`, `stackRow()` and `stackVr()` get `above()` and `below()` from the stack, possibly negative. Their sum + 1 is always the number of panels, so it is never 0.

### Stack overlay

**Pattern to follow**: the present `drawRow()` / `drawGraphRow()` / `drawPlace()`

```cpp
OverlaySlipAngleFrontRear( int stackId );
int stackId() const;
```

- `readLayout()` / `writeLayout()` helpers wrap `g_cfg.getValue("Layout","stacks")` and `setValue()`. Put them where both `main.cpp` and the overlay can use them (static members, like `readPlaces()` now).
- Remove `m_trace` and the special main row. `drawPlace()` draws every panel, row `i` at `i * rowHeight`. The user's slip panel gets the ordinary "Me - Slip angle" header.
- Traces: `std::map<int, Trace>` by panel id. In `onConfigChanged()` drop those that are gone, reset one whose `Place` changed (`operator==` ignores `linedUp`), and keep the rest. Reordering or adding must not clear the other curves.
- `canEnableWhileNotDriving()`: any panel **in this stack** shows a mate.
- `canShowInVr()`: this is the first stack in the layout.
- If the stack is missing from the layout (file edited between two frames), `readPlacement()` returns the last known placement and `onUpdate()` draws nothing; the next sync deletes the instance.
- Delete `isButton()`, `onButton()`, `buttonRect()`, `choice()` and the button drawing. Keep `referenceMenu()` only if it compiles without a caller warning; phase 3 needs it (it is in git history either way).

**Feedback loop**: `Set-Layout` with stacks of 1, 3 and 5 panels, compare rectangles and moving rows. Check: `tests/sim-pc.sh smoke stacks`

### Stacks at run time (`main.cpp`)

1. `handleConfigChange()` takes the vector by reference. First `syncStacks()`: delete instances whose stack is gone, then create missing ones in layout order. Then the existing enable/configChanged loop. Last, call `enableUiEdit( true )` on new instances when in Move & resize: only after `configChanged()`, because in that mode a window saves its position whenever its size changes.
2. Never sync from inside `windowProc` (dragging runs a nested message loop). All present callers of `handleConfigChange()` are in the main loop, which is safe.
3. Commands: `AddPanel`, `SetPanel`, `MovePanel`, `RemovePanel` and `LineUp` read the layout, apply the operation, and on success write, save and call `handleConfigChange()`; on failure log "Ignored" as for other invalid commands. `LineUp` also needs `canLineUp()`. After `at:"new"` succeeds, call `setUiEdit( true )`. Pass `GetSystemMetrics( SM_CXSCREEN / SM_CYSCREEN )` to `addStack()`.
4. Renaming the user: go through all panels in the layout instead of the four places.
5. `buildPanelState()`: the overlay's `enabled` entry comes from the config once, not from the instances, since there may be none or several.
6. `enabled` keeps its default `true`; an empty layout draws nothing anyway.
7. Delete `savePlace()`, `carryOverStack()` and every `Place_` and `StackedTeammates` string. The contract greps for them in `*.cpp`, `*.h` (tests included) and `ui/`.

**Feedback loop**: add, stack, remove through the page while the simulated car drives. Check: `tests/sim-pc.sh smoke stacks`

### Window page

State replaces `places` with:

```json
"stacks": [ { "id": 1, "canAdd": true, "panels": [ { "id": 1, "graph": "slip", "who": "me", "name": "", "linedUp": true } ] } ],
"canAddStack": true
```

`linedUp` only for mates other than the user, as now. `canAdd` is false at 5 panels, `canAddStack` at 4 stacks.

Page: one block per stack with *Add above*, the panels (driver select, graph select, Lined up, move up, move down, remove), *Add below*; then *New panel somewhere else*. With no stacks: one line, "Nothing is on screen yet. Add your first panel.", and the button reads *Add a panel*. The switch is relabeled from "My slip angle" to "Show panels". *Add above* targets the stack's first panel, *Add below* its last.

- Render incrementally: create, move and delete elements by stack and panel id; never rebuild a control that has focus (keep the `inUse` rule), and attach handlers on creation. The first panel's up button and the last one's down button are disabled.
- Names only through `textContent`. Icon buttons need an `aria-label`.
- Element ids for the smoke tests: `stack-<id>`, `panel-<id>`, `driver-<id>`, `graph-<id>`, `linedUp-<id>`, `up-<id>`, `down-<id>`, `remove-<id>`, `addAbove-<stackId>`, `addBelow-<stackId>`, `addStack`.
- Update the sample state for viewing in a browser.

**Feedback loop**: open `ui/panel.html` in a browser with 0, 1 and 4 stacks and with 5 panels. Check: `tests/sim-pc.sh smoke choices`

### Smoke tests

New helpers: `Set-Layout` / `Get-Layout` (the `Layout` section), `Wait-Rects` (the exact set of visible overlay rectangles, any order), and finding an overlay by its rectangle instead of `[0]`.

| Case | Change |
| --- | --- |
| `stacks` (was `places`) | No config: nothing visible on track. Page adds the first panel: visible, Move & resize on. Stack above and below: the first panel's row stays put. Second stack: no overlap; drag it, the first keeps its rectangle and saved position. Reorder and remove in one stack: the other is unchanged. Restart: same rectangles. Four stacks: teammates still receive about 20 packets/s. Remove all: nothing visible. Keep from `places`: a stack with a mate stays up off track and its row goes flat; one without a mate hides |
| `choices` | Every window action changes `Layout`; a change in the file shows in the page; add buttons disabled at 5 and 4; Lined up; renaming the user |
| `graphs`, `lineup`, `reference` | Fixtures via `Set-Layout`, in stacks without the user's slip where possible. `lineup`: the mate in another stack than the user's row. Menu steps removed until phase 3; the reference lap comes from completed laps |
| `move` | Two stacks; drag and resize one; only its entry in `Layout` changes |
| `toggles` | Two stacks; the switch and the real toggle hotkey each hide both windows and bring both back in place |
| `window`, `status` | One-panel layout; `Get-Drivers` reads the first panel's driver select |
| `menu` | Skip with a clear message until phase 3 |

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | State JSON with 0, 1 and 4 stacks; `canAdd` flags; drivers collected from all stacks; old `place` command rejected |

`suite places: ok` disappears with the places; still-valid graph tests move to another suite or run without one.

### Manual Testing

- [ ] Page in a browser: 0, 1 and 4 stacks, light and dark, narrow window

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Command for a panel that is gone | Log "Ignored", change nothing |
| `config.json` can't be parsed on reload | As now: keep the loaded settings, retry once a second |
| Window or swap chain creation fails | As now: `HRCHECK` message box |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Run-time stacks | Overlay used after deletion | Sync during a drag's nested loop | Crash | Sync only from the main loop |
| Run-time stacks | Wrong position saved on creation | Move & resize enabled before `configChanged()` | Stack jumps | Order in step 1; `stacks` checks it |
| VR | Two publishers on one mapping | First stack removed, next becomes first | Broken picture | Delete before create; the old publisher is destroyed first |
| Main loop | Slower with several windows | One `Present( 1, 0 )` per window | Slower scrolling, late packets | `stacks` measures packets with 4 stacks; if it drops, use sync interval 0 for all but the first enabled overlay |
| Config | Reload discards an unsaved VR nudge | Another write in Move & resize | Last nudges lost | As now |
| Page | Control rebuilt while in use | State arrives every 250 ms | Open select closes | Incremental rendering, `inUse` rule |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
for c in stacks choices graphs lineup reference move toggles window status settings import vrlayer; do tests/sim-pc.sh smoke $c || break; done
tests/sim-pc.sh installer
! git grep -nE 'Place_|StackedTeammates' -- '*.cpp' '*.h' ui/
```

## Rollout Considerations

- Don't publish an installer between this phase and phase 3.
- Old `Place_*` and `StackedTeammates` sections in an existing `config.json` are ignored and stay there.
- **Rollback plan**: revert the branch; older versions ignore the `Layout` section.
