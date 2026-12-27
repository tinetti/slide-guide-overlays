# Implementation Spec: Always One Panel

**Contract**: ./contract.md
**Estimated Effort**: S

## Technical Approach

The layout never has zero panels as far as the app is concerned. A pure function in `Layout.h/.cpp`, `orStartLayout()`, returns the given layout, or one stack with one me / slip panel if it has no stacks. `OverlaySlipAngleFrontRear::readLayout()`, the only production reader, passes the result of `layoutFromJson()` through it. That covers startup, reloads, new installs, emptied layouts and invalid ones. `layoutFromJson()` stays a pure reader and still returns an empty layout for invalid input.

The starting layout is not written to config.json by itself. The first change (a drag, a panel command) writes it, because every change reads, modifies and writes the whole layout. This needs the same ids on every read: `addStack()` on an empty layout gives stack 1, panel 1, at 40,40.

`removePanel()` refuses the only panel. The window and the panel's menu gray out Remove for it with the means they already have. No new setting, state field or command.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Remove is grayed out for the only panel** — rejected: Remove resets the only panel to me / slip. John's choice; one more behavior to explain, and it does nothing visible if the panel already shows that.
- **The starting panel appears when driving, with Move & resize off** — rejected: turn Move & resize on at the first start. John's choice; nothing unexpected covers the screen.
- **The starting layout is applied in readLayout()** — rejected: write it to config.json at startup, or build it into layoutFromJson(). The first misses later reloads; the second mixes a product default into the code that only checks and reads the file.
- **Everyone without a panel gets the starting one, also people who removed all of theirs** — rejected: panel-stacks' "everyone starts empty" and "removing every panel leaves nothing on screen". Replaced by John's request to always require a panel.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests, then the smoke cases on the Sim PC (on, John logged in, iRacing and Slide Guide closed).

**Why this approach**: the rules are pure code in `Layout.cpp`; only the window, menu and overlays need the real app.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Layout.h`, `Layout.cpp` | `orStartLayout()`; `removePanel()` refuses the only panel |
| `OverlaySlipAngleFrontRear.h` | `readLayout()` uses `orStartLayout()`; `showMenu()` grays out Remove for the only panel |
| `main.cpp` | `selectStack()` loses its case without stacks |
| `ui/panel.html` | Remove disabled for the only panel; empty-layout texts and `noPanels` gone; the button always says "New panel somewhere else" |
| `tests/telemetry_tests.cpp` | See Testing Requirements |
| `tests/smoke.ps1` | See Testing Requirements |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Describe the starting panel; no empty layout |

## Implementation Details

### Layout rules

```cpp
Layout orStartLayout( Layout l );   // l, or one stack with my slip angle if it has none
```

1. Failing unit tests first.
2. `orStartLayout()`: if `l.stacks` is empty, `addStack()` with `{ "slip", "me", "" }`. The screen size passed doesn't matter for the first stack; use a constant so the result is always the same.
3. `removePanel()`: return false when there is one stack with one panel.

**Feedback loop**: **Playground**: `test_layout_operations`. **Experiment**: 0 and 1 stacks; the only panel, the last panel of one of two stacks, one of two panels in a stack. **Check command**: `tests/sim-pc.sh unit`

### Window and menu

**Pattern to follow**: `up-`/`down-` in `renderPanel()` (`ui/panel.html`) and "Move up"/"Move down" in `showMenu()` (`OverlaySlipAngleFrontRear.h`): an entry with an empty command is gray.

**Feedback loop**: **Playground**: `ui/panel.html` in a browser shows sample state. **Experiment**: 1 panel; 2 panels in one stack; 2 stacks of 1. **Check command**: `tests/sim-pc.sh smoke choices`

## Testing Requirements

**Unit** (`tests/telemetry_tests.cpp`)
- `orStartLayout( Layout() )`: one stack, one panel, me / slip, ids 1 and 1, the same text twice; a layout with panels comes back unchanged.
- The n = 1 pass of the remove loop expects a refusal and an unchanged layout. Removing the last panel of one of two stacks still works.

**Smoke** (`tests/smoke.ps1`)
- `Send-Ignored` moves to script level.
- `stacks`: without settings one overlay on track and Move & resize off. The start panel is placed through Move & resize instead of a click on addStack, so later panel ids stay the same. At the end three of the four stacks are removed; the last one's Remove is disabled, a sent command is ignored, and the panel is there with its place after a restart. It isn't me / slip, or the starting layout could hide a removal.
- `choices`: `"Layout":[1]`, `{"stacks":[]}` and a list with only invalid entries show the start panel at startup or while running; its driver and graph can be changed.
- `menu`: Remove is `Remove-` (gray) for the only panel.
- `vrstacks`: one slot without a saved layout; at the end the only panel's Remove is disabled and its slot stays.
- `graphs`: the wait drops `noPanels` and keeps the graph comparison.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| `orStartLayout()` | Ids differ between reads | Ids from a counter | Stack recreated on every reload | Ids come from the empty layout: always 1 and 1; unit test |
| `removePanel()` | The starting layout hides a wrong removal | Only panel is me / slip | Placement lost unnoticed | Smoke test uses another graph and place |
| Menu | It is a snapshot | Other stack removed while it is open | Remove looks possible | The command is refused and logged |
| config.json | Edited to an empty layout while running | Hand edit | Panel goes back to the starting one | Intended; smoke test |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
for c in stacks choices menu vrstacks graphs window move toggles status settings import vrlayer lineup reference; do tests/sim-pc.sh smoke $c || exit 1; done
```

---

_This spec is ready for implementation._
