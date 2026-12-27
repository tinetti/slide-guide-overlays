# Implementation Spec: Panel Stacks - Phase 3: Panel menu and docs

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Bring back the overlay's menu button, now one per panel, offering every action the window has plus the existing Reference lap submenu. The menu machinery stays as it is: the main thread builds a finished `MenuEntry` tree in which each choice carries its own command (phase 1 builders), and the window's thread shows it (`panel_showStackMenu()`), because a native menu blocks the thread it runs on. Then update the docs.

Start from the code phase 2 removed: `git show main:OverlaySlipAngleFrontRear.h`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Controls in the window and in a menu on each panel** — rejected: window only. John's choice, although it is more to build.
- **Free stacks of ordinary panels** — rejected: four fixed places around the user's own slip graph.
- **At most 4 stacks of 5 panels** — rejected: 8 stacks, or 2.
- **Phase 2 tests use the window; menu steps return in phase 3** — rejected: leaving the lineup and reference checks unchanged through phase 2.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke menu`

**Playground**: the real app on the Sim PC, clicked with the real mouse by the smoke test.

**Why this approach**: The menu is native Windows UI; only a real click proves it.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Overlay.h` | Comment only, if `isButton()` changes meaning |
| `OverlaySlipAngleFrontRear.h` | A button per panel and its menu |
| `tests/smoke.ps1` | `menu` rewritten; menu steps back in `lineup` and `reference` |
| `tests/sim-pc.ps1` | Longer limit for `menu` only, if it doesn't fit in 120 s |
| `README.md` | Panels and stacks instead of the four places |
| `installer/README.txt` | Same ("MORE GRAPHS") |
| `CLAUDE.md` | Architecture: layout, stacks, commands, smoke cases, anchor rule |

## Implementation Details

### Panel menu

**Pattern to follow**: `onButton()`, `choice()`, `referenceMenu()` on `main`

Menu of the panel whose button was clicked:

```
Driver >        Me | teammates | me via relay | Reference lap     (radio; keeps the graph)
Graph >         the 9 graphs                                      (radio; keeps the driver)
Lined up                                                          (only for mates other than the user)
---
Add above
Add below
Move up
Move down
New panel somewhere else
---
Reference lap >                                                   (as before)
---
Remove
```

- Three lines in the lower left corner of **every** panel, same size as before. `isButton( x, y )` is true for any of them; on mouse down remember the panel **id**, on mouse up open that panel's menu if the pointer is still on the same button.
- Driver and Graph are separate, unlike the old driver > graph tree: a panel always has both, and it matches the window's two selects. Driver uses `driverEntries()` and keeps the notes "No teammates heard from yet" / "Team sharing isn't set up on this PC".
- At a limit, *Add above* / *Add below* (5 panels) and *New panel somewhere else* (4 stacks) are disabled, as are *Move up* on the first and *Move down* on the last panel. A `MenuEntry` without a command and children is already shown disabled (`ControlPanel.h:20`), so leave the command empty.
- The menu is a snapshot. If the panel is gone when a choice arrives, the layout operation returns false and the command is logged and ignored.
- A click that closes a menu must not open another (`panel_closedMenuWithClick()`), also when it lands on another panel's button.

**Feedback loop**:

- **Playground**: a layout with one stack of 3 panels and one of 1, in a simulated session.
- **Experiment**: click the button of the first, middle and last panel; run every action; then repeat at 5 panels and 4 stacks.
- **Check command**: `tests/sim-pc.sh smoke menu`

### Smoke tests

- `menu`: real clicks for add above, add below, new panel elsewhere, driver, graph, Lined up, move up, move down and remove, checking `Get-Layout` after each; disabled entries at the limits; Reference lap submenu; packets and drawing continue while a menu is open; works without WebView2.
- `lineup`: Lined up off and on from the menu. `reference`: choose best, saved and a teammate's last lap from the menu, also after a restart.
- `Open-Menu` takes an overlay rectangle and a row number.

### Docs

- `README.md`, `installer/README.txt`: starting empty, adding the first panel in the window, stacking, a second spot, moving with Move & resize, the menu button, the limits, and that `config.json` keeps the layout under `Layout`. No mention of the four places. The VR part says one stack until phase 4 changes it.
- `CLAUDE.md`: replace the Places, Carry-over, Row rule and Menu button parts; list the smoke cases (`stacks`; `vrstacks` comes in phase 4).
- Plain ASCII in `installer/README.txt`.

## Testing Requirements

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` (`menu`) | All panel actions with the real mouse |
| `tests/smoke.ps1` (`lineup`, `reference`) | Lined up and reference lap from the menu |

### Manual Testing

- [ ] John reads README.md and installer/README.txt (contract judgment)

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Panel removed while its menu is open | Command ignored and logged |
| No WebView2 | The menu still works; it doesn't use the page |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Menu button | Opens another panel's menu | Press on one, release on another | Wrong panel changed | Remember the pressed panel id |
| Menu button | Click starts a drag in Move & resize | Hit test misses the button | Window moves instead | `WM_NCHITTEST` already asks `isButton()`; test a middle panel in that mode |
| Menu button | Covers the graph on very low rows | 30 px rows | Hard to read | Accept, as before |
| Thread rule | Main loop blocked by the menu | Menu shown on the main thread | Drawing and packets stop | Only `panel_showStackMenu()`; the smoke case checks it |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
for c in menu lineup reference stacks choices; do tests/sim-pc.sh smoke $c || break; done
tests/sim-pc.sh installer
```

## Rollout Considerations

- After this phase the desktop part is complete.
- **Rollback plan**: revert the commit; the window still does everything except choosing a reference lap.
