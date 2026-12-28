# Implementation Spec: Panel Layers - Phase 3, Menu and docs

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

The panel's menu gets everything the palette can do. Each choice carries a finished `dropMetric` or `setMate` command, as the menu does today. Whether a choice is possible comes from trying `dropMetric()` on a copy of the layout, so the menu has no rules of its own. Then the rest of the bridge goes, and the four documents are brought up to date.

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

**Inner-loop command**: `tests/sim-pc.sh smoke menu`

**Playground**: the smoke case, which reads the menu's texts and clicks with the real mouse.

**Why this approach**: the menu is native, so only the real one shows whether it works.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `OverlaySlipAngleFrontRear.h` | `showMenu()` and its parts |
| `PanelMessages.h`, `PanelMessages.cpp`, `main.cpp`, `Layout.h`, `Layout.cpp` | `setPanel` and what else only the bridge used go |
| `tests/telemetry_tests.cpp`, `tests/smoke.ps1` | The new menu; `setPanel` is refused |
| `README.md`, `installer/README.txt`, `SLIP_ANGLE_FRONT_REAR.md`, `CLAUDE.md` | Metrics, palette, teammate slots, window size, always lined up |

## Implementation Details

### The menu

**Pattern to follow**: `driverMenu()`, `graphMenu()` and `referenceMenu()` in `OverlaySlipAngleFrontRear.h`

```
Slip Angle                 > Move to background | Remove
Slip Angle (Reference)     > Move to foreground | Remove
Add to foreground          > Me | Reference | Teammate 1 (Austin) | Teammate 2   > the nine graphs
Add to background          > the same
---
Teammate 1 (Austin)        > Nobody yet | the people (one checked)
Teammate 2                 > the same
---
Add above | Add below | Move up | Move down | New panel somewhere else
---
Reference lap              > as today
---
Remove
```

- The panel's own metrics come first, foreground and then background. Background ones end in ", background" so the two rows can be told apart: "Slip Angle (Reference), background".
- A choice that `dropMetric()` refuses has no command, so it is disabled. "Add to foreground" with a clash is disabled too: in a menu it would be a surprise if it went to the background.
- Someone in the other slot is disabled. Without a team key or anyone heard from, the disabled lines of today's Driver menu are in the teammate menus.
- "Remove" for the last metric of all, and the bottom "Remove" for the last panel, are disabled.
- Texts come from the same function as the panel's title.

**Implementation steps**:

1. Change the `menu` smoke case to the new texts and see it fail.
2. Build the menu.
3. Remove the bridge.

**Feedback loop**:

- **Playground**: `Test-Menu`, which prints `suite menu-metrics: ok` after the new steps
- **Experiment**: a panel with 1 + 0 and with 3 + 2 metrics; the only panel; an empty slot; without WebView2 (the existing step that runs without the window)
- **Check command**: `tests/sim-pc.sh smoke menu`

### Documents

- README and installer README: for drivers, in plain words. How to drag, foreground and background, the two teammates, that teammates are always lined up when possible, and the menu.
- `SLIP_ANGLE_FRONT_REAR.md`: the 75% fill, the background look, colors.
- `CLAUDE.md`: the layout format, `dropMetric()` and the table that the page's copy shares, conversion, drawing order, histories per metric, the window size and its threading, the new smoke cases and `bun test tests/panel-rules.test.js`. Rewrite what is outdated instead of adding to it.
- Search all four for "Lined up", "one graph", "setPanel", "lineUp" and "Slip angle" afterwards.

## Testing Requirements

- `menu`: adds, moves and removes in both rows, sets and clears a teammate, checks disabled choices, all with the real mouse.
- `setPanel` and `lineUp` are refused and logged.
- Each case must finish within 120 seconds. Split `menu` if it doesn't.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Menu | Outdated choice | The layout changes while it is open | A command that isn't possible any more | Ignored and logged, as today |
| Menu | Slow to open | Up to 72 trial drops on a copied layout | A short stall of the overlay | Small copies; check that it isn't noticeable |
| Bridge | Something still sends `setPanel` | An overlooked caller | A control does nothing | Remove the parser branch and its builder, so the build finds callers |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke all
tests/sim-pc.sh installer
```
