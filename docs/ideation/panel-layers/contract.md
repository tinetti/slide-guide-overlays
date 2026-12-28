# Panel Layers Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

John and his teammates use Slide Guide while driving to compare their slip with a faster lap, a teammate or their own inputs. Each panel shows one graph for one driver, so the curves sit in separate panels and the eye has to jump between them to compare the same corner.

Setting panels up is also slow: every panel has its own driver and graph lists, and the places to add a panel are thin bars. With several metrics per panel that would get worse.

## Goals

1. A panel shows 1 to 3 metrics in the foreground and 0 to 2 in the background. A metric is one of the nine graphs for Me, Reference, Teammate 1 or Teammate 2. With every panel of John's usual layout full, iRacing loses no more than 3% of its frame rate.
2. The metrics in a panel can be told apart: each has its own fixed color, the background is faded as in option F6 of mockup/back-layer-new-look.html, and the panel's title names them all.
3. Every column of a panel is the same spot on track: teammates and the reference lap always line up with the user's position when that is possible. Only the user's own data back from the relay stays live.
4. In the Slide Guide window, metrics are dragged from a palette to a panel or a New panel area, between foreground and background, between panels, and back to the palette to remove them, as in mockup/metrics-palette.html. The panel's menu offers the same without dragging. The window is bigger, can be resized and keeps its size.
5. Teammate 1 and Teammate 2 are each set to a person in one place, and every panel follows.
6. Layouts from before this change open with the same panels, except those for a third teammate, and everything survives a restart.

## Success Criteria

- [ ] The app builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for metrics pass: a panel reads back as written; damaged metrics are left out without losing the rest; add, move and remove follow the rules (limits, no metric twice, the same graph or Inputs with its parts not twice in front, promotion from the background, the last metric stays); bad commands are rejected; an old layout becomes the new one, with its first two teammates as Teammate 1 and 2; the user's own name changes in a teammate slot too — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite metrics: ok'` → exits 0
- [ ] With a simulated session: three foreground and two background metrics all draw in one panel; each of the nine graphs draws in both places in its own color and changes only with its own data; background slip is only a fill; the front slip fill is 75% on every slip panel; the title names every metric or is cut with an ellipsis; a teammate who leaves goes flat without affecting the others; a teammate only in the background keeps the panel visible off track; and the app started with an old config.json with three teammates shows the converted panels, logs what it left out, and shows the same after a change and a restart — check: `tests/sim-pc.sh smoke metrics` → exits 0
- [ ] A teammate and the reference lap line up with the user's position, each in the foreground and the background; and the check can tell: on pit road the teammate is live and the columns are apart — check: `out=$(tests/sim-pc.sh smoke lineup) && printf '%s\n' "$out" | grep -q 'suite lineup-metrics: ok'` → exits 0
- [ ] With the real mouse in the window: every kind of drag in goal 4 does what the page announced; refused drops change nothing; Escape cancels; the list scrolls during a drag; the result is saved and there after a restart — check: `tests/sim-pc.sh smoke palette` → exits 0
- [ ] Setting, changing and clearing Teammate 1 changes every panel that shows them, and one person can't be both teammates — check: `out=$(tests/sim-pc.sh smoke choices) && printf '%s\n' "$out" | grep -q 'suite choices-teammates: ok'` → exits 0
- [ ] With real mouse clicks, a panel's menu adds, moves and removes metrics in the foreground and background, and works without the window — check: `out=$(tests/sim-pc.sh smoke menu) && printf '%s\n' "$out" | grep -q 'suite menu-metrics: ok'` → exits 0
- [ ] The window's size is right for a large screen, a small one, other scaling, and a saved size that no longer fits (unit tests) — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite window-size: ok'` → exits 0
- [ ] The window opens at 960 x 1000 or what fits the screen, can be resized, and opens at its last size after closing it and after a restart — check: `out=$(tests/sim-pc.sh smoke window) && printf '%s\n' "$out" | grep -q 'suite window-size: ok'` → exits 0
- [ ] Every smoke case passes, old and new, some of them updated for the new page, menu and colors — check: `tests/sim-pc.sh smoke all` → exits 0
- [ ] The installer still builds and passes its checks — check: `tests/sim-pc.sh installer` → exits 0
- [ ] On track, John can tell the metrics apart at a glance, and the look matches F6 and the try-out — judgment call: John drives with slip over the reference lap's slip, and with three metrics in front, on the monitor and in the headset
- [ ] Full panels lower iRacing's average frame rate by no more than 3% — judgment call: John drives his usual layout on the same car and track in the headset, twice with one metric per panel and twice with five, with graphics settings that keep iRacing below the headset's refresh rate (at that rate a cost doesn't show), and compares frames/s in %TEMP%\slide-guide-xr-layer.log
- [ ] The window works like the try-out — judgment call: John sets up his usual layout by dragging and compares it with mockup/metrics-palette.html
- [ ] The docs explain metrics and the palette, and none still describes one graph per panel or Lined up as a choice — judgment call: John reads README.md and installer/README.txt; the reviewer checks SLIP_ANGLE_FRONT_REAR.md and CLAUDE.md

## Scope Boundaries

### In Scope

- 1 to 3 foreground and 0 to 2 background metrics per panel, saved in config.json — The core of the request
- Rules for metrics: no metric twice in a panel; the same graph for two drivers, or Inputs with Throttle, Brake or Steering, not together in front (the new one goes to the background); when the last front metric leaves, the first background one moves up, or the empty panel goes; the last metric of all stays — They keep every panel readable and never empty
- Teammate 1 and Teammate 2 as slots, each set to a person or nobody; the user's own name can be picked too, to see their data as it comes back from the relay, and stays live — Changing who is driving doesn't mean rebuilding the layout
- Old layouts are converted: each panel's graph becomes its foreground metric, and the first two teammates become Teammate 1 and 2, real teammates before the user's own relayed data; panels for a third are left out and logged — Nobody has to start over after the update
- Drawing several metrics in one panel: F6 for the background (slip as a fill only, 25%, #f09a45 and #6398ee; others as 1.5 pixel lines at 45%, washed out, brake area at 15%), the front slip fill at 75% — John's choice, confirmed on 2026-12-28
- Own colors: Speed #ffd84a, G-Forces #c39bff and #ff7ac6, Lap Delta #35dcd5, Yaw Rate #c49a6c; Slip Angle, Throttle, Brake and Steering keep theirs — Five graphs share one orange today
- Metric names in Title Case with the driver in parentheses unless it is Me, for example Slip Angle (Reference), on panels, in titles, menus and messages — John's choice
- Teammates always line up when possible, and the Lined up choice goes from the window, the menu and the settings — Metrics in one panel only compare at the same spot
- The palette, the two rows per panel with Drag a metric here, borders around panels and bigger New panel areas, as in the try-out; whole panels are still dragged and moved as today — The design John approved
- The window at 960 x 1000, smaller if the screen is, resizable, remembering its size — The new layout needs the room, but nearly fills a 1080p screen
- The same changes in the menu on each panel — Works without dragging, and without the window
- Updated README, installer README, SLIP_ANGLE_FRONT_REAR.md and CLAUDE.md — They describe one graph per panel

### Out of Scope

- More than two teammates at once — Two cover Austin and Pauly
- Choosing colors or strength per metric in the window — One look everywhere keeps panels easy to read
- New graphs or another reference lap — The reference lap stays the saved lap, or else the best
- Dragging metrics on the overlay itself — The menu there does the same
- Dragging metrics with the keyboard — The menu on each panel does the same without dragging
- Opening a new layout in an older version — Updates only go forward
- Changes to the VR layer — Metrics are drawn inside the panel, so VR shows them without changes

### Future Considerations

- More teammate slots, if the team grows

## Decisions Considered and Rejected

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

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Metrics: data and drawing
  └── Window: palette, teammates and size  (blocked by Metrics: data and drawing)
        └── Menu and docs  (blocked by Window: palette, teammates and size)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/panel-layers/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Panel Layers contract (panel-layers) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/panel-layers/contract.md`. All commits belong on branch feat/metrics-palette — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/panel-layers/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=3/3 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Metrics: data and drawing _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layers/spec-phase-1.md
   ```

2. **Phase 2** — Window: palette, teammates and size _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layers/spec-phase-2.md
   ```

3. **Phase 3** — Menu and docs _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layers/spec-phase-3.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
