# Implementation Spec: Faster Smoke Tests - Phase 2: Remove duplicate steps

**Contract**: ./contract.md
**Estimated Effort**: S

## Technical Approach

Removes steps from five smoke cases whose time goes to mouse actions and app starts, so the virtual clock of phase 3 can't make them cheap. This spec is the complete list. Nothing else is removed, also when it looks like a duplicate. The checks that wait for laps, filled graphs or expiry stay, and so do all color checks.

Only `tests/smoke.ps1` changes. Find the steps by their texts; line numbers move.

Main changed after this plan was approved (#42, #50 to #53). Steps that those added stay, for example five metrics in front and behind (`Add-Metrics`, `Remove-Metrics`) in palette, menu and metrics. If a step named here is gone or means something else now, leave it as it is and say so in the notes. In `update`, leave the wait for the web view alone: another PR removes it.

## Decisions Considered and Rejected

- **Cut only steps that the clock can't make cheap** — rejected: make all proposed cuts now. The line-up and share expiry checks in the real window become cheap with the clock.
- **Hold back the color cut in `metrics`** — rejected: remove it first. `graphs` doesn't check background colors, and those waits are ones the clock makes cheap.
- **Unit tests stay** — rejected: delete those that smoke tests cover. They take under 3 s and are what makes these cuts safe.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke <the case that was changed>`

**Playground**: the Sim PC, through `tests/sim-pc.sh`.

**Why this approach**: each case can be run alone, in 10 to 40 s.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `tests/smoke.ps1` | The removals below, with the expected values after them |

## Implementation Details

### palette: 8 of 16 metric drags

Remove the `Drag-Metric` calls with these texts: `one that is there`, `to a new panel below`, `back to the palette`, `to the other row`, `the last one in front`, `a stack's only one`, `a sixth panel`, `a fifth stack`. One drag stays for each kind of target: foreground, clash, background, a refusal (`Full`), new panel, new stack, another panel, palette.

Layouts of the drags that stay, from `to a new panel above` on:

| Drag | Layout after it |
| --- | --- |
| to a new panel above | `inputs me\|slip me + g me / slip reference + brake mate1\|brake me/speed me` |
| to a new stack | the same, then `/yaw me` |
| to another panel (`#chip-11-g-me` to `#back-12`) | `inputs me\|slip me / slip reference + brake mate1\|brake me / g me/speed me/yaw me` |
| to the palette (`#chip-12-g-me`) | `inputs me\|slip me / slip reference + brake mate1\|brake me/speed me/yaw me` |

Then the page shows `Inputs|Slip Angle / Slip Angle (Reference) + Brake (Bert)|Brake/Speed/Yaw Rate`, the button of `brake mate1` changes the layout with `.Replace(' + brake mate1', '')`, and after the restart it is `Inputs|Slip Angle / Slip Angle (Reference)|Brake/Speed/Yaw Rate`. If a value differs from this table, find out why before changing it. The part with the list that is too long keeps its scrolling drag.

### menu

1. Remove these checks: `nor can it be added to the background`, `Inputs has the brake too`, `nor for a sixth one in the background` (it was `a third one` before #52), `or from the background`.
2. Remove the three actions after `and one to the background`: `one is left in the foreground`, `without it, the first one in the background moves up`, `and they change places`. In their place, without the mouse, set the state that the following steps expect: `Set-Layout` with stack 1 = `slip me`, `slip mate1 / slip reference`, `g reference`, stack 2 = `speed me`, and the same two teammates. Wait for the layout.
3. Without the runtime, stop after `the menu works without the runtime`: remove `also to remove a metric`, `also to add a panel`, `which shows`, `also to remove a panel`, `which leaves the other one` and `the only panel can't be removed`.

### choices

1. Start the app once, with `$invalid`. The empty list of stacks is checked further down (`without panels in the file my slip angle is back`). Check `[1]` there too: after that step, set `speed me`, wait for it, write a config with `"Layout":[1]`, `Load-Settings`, and wait for `Slip Angle`.
2. The loop over ten graphs: change only to `gear` and then `slip`. Check all ten labels at once instead: `Set-Layout` with the ten graphs in two stacks of five, and compare `Get-Choices` with all labels.

### metrics and stacks

- `metrics`: remove the restart with `after a restart they are the same`, `as saved` and `and nothing is converted again`. The step after it (`old settings that are loaded later are converted too`) runs in the same app.
- `stacks`: remove the last restart (`also after a restart`, `with its graph`). `Assert-Relay` and `Exit-App` stay.

**Feedback loop**:

- **Playground**: one case at a time.
- **Experiment**: after each change run the case, then once with `SMOKE_FORCE_FAIL=1`.
- **Check command**: `tests/sim-pc.sh smoke palette menu choices metrics stacks`

## What is lost

This table goes into the pull request.

| Case | Removed | Still covered by | Lost |
| --- | --- | --- | --- |
| palette | 8 drags | `test_metric_drops`, `tests/panel-rules.test.js`; the buttons in `choices` | The note texts "Already here", "No more than 5 panels", "No more than 4 stacks" and "moved to the foreground" in the real page |
| menu | 4 checks of disabled entries | `test_metric_drops` for the rules | That the menu shows these four combinations as disabled |
| menu | 3 actions with metrics | `test_metric_drops`; the same actions on other metrics | Moving up the first background metric through the menu |
| menu | Steps without the runtime | The same actions with the runtime | Removing and adding panels without the runtime, and the disabled Remove of the only panel |
| choices | 2 app starts | `test_layout_damaged`; the same files loaded in a running app | Starting with an empty or wrong `Layout` |
| choices | 8 graph changes | All labels at once; `test_metric_commands` | Choosing each graph one by one |
| metrics | Last restart | `test_metrics_convert`; restarts in `palette` | That the real app converts only once |
| stacks | Last restart | The earlier restart in `stacks` | The same after removing stacks |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Expected layouts | Changed to whatever the app says | A value differs from this spec | A test that checks nothing | Derive it from the drags, as above |
| choices, `[1]` | Always passes | The page already shows Slip Angle | An empty check | Set `speed me` first |

## Validation Commands

```bash
tests/sim-pc.sh smoke palette menu choices metrics stacks
bun test tests/panel-rules.test.js
tests/sim-pc.sh unit
```
