# Panel Layers Contract

**Created**: 2026-12-27
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

John and his teammates use Slide Guide while driving to compare their slip with a faster lap, a teammate or their own inputs. Each panel shows one graph for one driver, so the two curves sit in separate panels and the eye has to jump between them to compare the same corner.

Seeing where the live lap slips more or less than the reference lap needs both curves in the same place, on the same scale.

## Goals

1. Every panel can show a second graph (the back layer) behind its own (the front layer). Each layer is any of the graphs for the user, a teammate or the reference lap; the back layer can be off, the front layer can't. It costs iRacing no more than 3% of its frame rate.
2. The two layers can be told apart: the back is faded as in option F6 of mockup/back-layer-new-look.html, and the header names both.
3. In the back, teammates and the reference lap show the same track position as the user's car, so a column is the same spot on track in both layers.
4. The back layer can be set and removed in the Slide Guide window and in the panel's menu, and survives a restart.
5. Panels without a back layer behave as before, except that the slip fill is 75% everywhere.

## Success Criteria

- [ ] The app builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for layers pass: a back layer reads back as written; a panel without one reads as before; a damaged back layer is off and leaves the front layer as it is; commands set, change and clear it and bad ones are rejected; changing the front layer keeps the back layer, and the other way round; and changing the user's own name also changes it in back layers — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite layers: ok'` → exits 0
- [ ] With a simulated session: slip over the reference lap's slip, slip over the user's inputs, slip over a teammate's slip, and inputs over slip each draw both layers, with the back in its own faded colors; each of the nine graphs draws in the back and changes only with its own data; back slip is only a fill, also with show_balance_fill off; the header names both layers, and only the front when the back is off; a slip panel has the same 75% fill with and without a back layer; and a teammate in the back who leaves goes flat without affecting the front — check: `tests/sim-pc.sh smoke layers` → exits 0
- [ ] A teammate and the reference lap in the back line up with the user's position on track — check: `tests/sim-pc.sh smoke layerlineup` → exits 0
- [ ] The Slide Guide window sets, changes and clears a back layer; the change is saved and still there after a restart, and changes made elsewhere show up in the window — check: `out=$(tests/sim-pc.sh smoke choices) && printf '%s\n' "$out" | grep -q 'suite choices-layers: ok'` → exits 0
- [ ] With real mouse clicks, a panel's menu sets, changes and clears its back layer — check: `out=$(tests/sim-pc.sh smoke menu) && printf '%s\n' "$out" | grep -q 'suite menu-layers: ok'` → exits 0
- [ ] Existing check still passes: stacks — check: `tests/sim-pc.sh smoke stacks` → exits 0
- [ ] Existing check still passes: graphs — check: `tests/sim-pc.sh smoke graphs` → exits 0
- [ ] Existing check still passes: lineup — check: `tests/sim-pc.sh smoke lineup` → exits 0
- [ ] Existing check still passes: reference — check: `tests/sim-pc.sh smoke reference` → exits 0
- [ ] Existing check still passes: move — check: `tests/sim-pc.sh smoke move` → exits 0
- [ ] Existing check still passes: toggles — check: `tests/sim-pc.sh smoke toggles` → exits 0
- [ ] Existing check still passes: window — check: `tests/sim-pc.sh smoke window` → exits 0
- [ ] Existing check still passes: status — check: `tests/sim-pc.sh smoke status` → exits 0
- [ ] Existing check still passes: settings — check: `tests/sim-pc.sh smoke settings` → exits 0
- [ ] Existing check still passes: vrstacks — check: `tests/sim-pc.sh smoke vrstacks` → exits 0
- [ ] Existing check still passes: import — check: `tests/sim-pc.sh smoke import` → exits 0
- [ ] Existing check still passes: vrlayer — check: `tests/sim-pc.sh smoke vrlayer` → exits 0
- [ ] Existing check still passes: installer — check: `tests/sim-pc.sh installer` → exits 0
- [ ] On track, John can tell the layers apart at a glance and the look matches F6 in the mockup — judgment call: John drives with slip over the reference lap's slip and slip over inputs, on the monitor and in the headset
- [ ] Back layers on every panel of John's usual layout lower iRacing's average frame rate by no more than 3% — judgment call: John drives the same car and track in the headset with and without back layers, and compares frames/s in the stats lines of %TEMP%\slide-guide-xr-layer.log
- [ ] The docs explain the back layer, and none still describes one graph per panel — judgment call: John reads README.md and installer/README.txt; the reviewer checks SLIP_ANGLE_FRONT_REAR.md and CLAUDE.md

## Scope Boundaries

### In Scope

- An optional back layer per panel, saved with the panel in config.json — The core of the request; optional keys fit beside the panel's existing ones
- Drawing two layers in one panel, with a header that names both — Today each graph draws its background, curves and header in one go, so these steps have to come apart
- The F6 look: back slip as a fill only, 25%, #f09a45 and #6398ee; other graphs as 1.5 pixel lines at 45%, washed out, brake area at 15%; front slip fill at 75% on every slip panel — John's choice from the mockups
- Teammates and the reference lap in the back always lined up, live only for the reasons that apply to front layers today — Comparing the same corner is the point
- Back layer driver and graph in the Slide Guide window — The main place to set up panels
- The same choices in the menu on each panel — John wants both; quicker when the overlay is on screen
- Updated README, installer README, SLIP_ANGLE_FRONT_REAR.md and CLAUDE.md — They describe one graph per panel

### Out of Scope

- More than two layers — Two cover all of John's examples; more would be unreadable at 128 pixels high
- Choosing colors or strength per layer in the window — One look everywhere keeps panels easy to read
- Swapping front and back with one click — Setting both layers does the same
- A Lined up switch for the back layer — A back layer that isn't lined up can't be compared
- New kinds of graph or another reference lap — The reference lap stays the saved lap, or else the best
- Changes to stacks, positions or the VR layer — Belongs to panel-stacks; layers are drawn inside the existing panel, so VR shows them without changes

### Future Considerations

- A Lined up switch or a look per layer, if driving shows a need

## Decisions Considered and Rejected

- **One concept: a panel has two layers, each one graph for one driver** — rejected: Several metrics per panel as a separate feature. Layers cover both of John's wishes
- **Back slip as a fill only, 25%, slightly washed out** — rejected: Lines in the back, yellow and pink, gray lines, or a gray area. John's choice from mockups with his own laps
- **Front slip fill at 75%** — rejected: 0 to 50%, or the back drawn above the fill. John's choice (F6); his lap stands out more
- **The 75% fill applies to every slip panel** — rejected: Only panels with a back layer. The graph doesn't change when a back layer is switched on or off
- **Build after panel-stacks is merged, and write the specs from the merged code** — rejected: Layers first. John's decision; layers add a few settings to the new panel format, whose names can still change
- **The menu on each panel is part of the MVP** — rejected: Menu in the Full tier. John wants the back layer in both the window and the menu, so an MVP without it would miss a goal
- **A teammate in the back keeps the panel visible off track, as one in the front does** — rejected: Only the front layer decides. The same rule for both layers; otherwise a watched teammate disappears
- **Line-up of the back layer has its own smoke case** — rejected: One layers case for everything. Each case is stopped after 120 seconds

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Panel Stacks is merged
  └── Back layer: data and drawing  (blocked by Panel Stacks is merged)
        └── Back layer: controls and docs  (blocked by Back layer: data and drawing)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Panel Layers contract (panel-layers) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Panel Stacks is merged _(blocking)_

   ```bash
   # Review: Panel Stacks is merged
   ```

2. **Phase 2** — Back layer: data and drawing _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layers/spec-phase-1.md
   ```

3. **Phase 3** — Back layer: controls and docs _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layers/spec-phase-2.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
