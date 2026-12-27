# Panel Stacks Contract

**Created**: 2026-12-27
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

Everyone who uses Slide Guide (John and his teammates) gets one block of graphs: their own slip angle in the middle and up to four rows around it. The block has one position, so slip can't sit in one spot on screen while pedals or lap delta sit in another.

The user's own slip graph can't be removed or replaced. Someone who wants only a teammate, or only inputs, still has it on screen.

The four places ("Top row", "Above my graph", "Below my graph", "Bottom row") have to be understood before anything can be set up. Adding one panel at a time is easier to follow.

## Goals

1. With no layout configured, nothing is drawn on the desktop or in VR until the user adds a panel.
2. The user can add a panel (one graph for one driver), stack panels directly above or below any panel, change, reorder and remove them, and start separate stacks elsewhere: up to 4 stacks of up to 5 panels.
3. The user's own slip graph is an ordinary panel: any panel can show any graph for the user, a teammate or the reference lap.
4. Adding, removing or reordering panels never moves or resizes the other stacks, and adding or removing never moves the panels that stay in the same stack. The layout survives a restart.
5. The Slide Guide window and the menu button on each panel offer the same panel actions.
6. In VR, every stack is a separate surface with its own position, tilt and size, and a key selects which one the arrow keys move.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for the layout pass: a layout reads back as written; damaged entries and anything over 4 stacks or 5 panels are ignored; add above, add below, move up, move down and remove give the right order; the panels that stay keep their screen rectangle and their place in VR, also when the stack is tilted; removing the last panel removes the stack; and bad commands are rejected — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite layout: ok'` → exits 0
- [ ] Unit tests for VR slots pass: each stack gets its own slot; a removed or stale stack is hidden without hiding the others; slot 1 keeps the existing field offsets, so an older layer still reads it; and the layer never adds more surfaces than the runtime has room for — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite vrslots: ok'` → exits 0
- [ ] Starting without a config file shows no overlay on track. From the window, the first panel appears with Move & resize on; panels stacked above and below leave it where it was; a second stack appears without overlapping the first and can be dragged on its own; adding, removing and reordering panels in one stack leaves the other stack's window and saved position unchanged; both come back in the same place after a restart; and removing every panel leaves nothing on screen — check: `tests/sim-pc.sh smoke stacks` → exits 0
- [ ] With real mouse clicks, a panel's menu does all of these: add above, add below, new panel elsewhere, change graph, change driver, Lined up, move up, move down and remove. Adding is unavailable at 5 panels or 4 stacks, the Reference lap submenu still works, and drawing and packets continue while the menu is open — check: `tests/sim-pc.sh smoke menu` → exits 0
- [ ] The Slide Guide window does the same: add above, add below, new panel elsewhere, change graph, change driver, Lined up, move up, move down and remove. Each change is saved, changes made elsewhere show up in the window, and adding is unavailable at 5 panels or 4 stacks — check: `tests/sim-pc.sh smoke choices` → exits 0
- [ ] Each kind of graph still changes only with its own data, in stacks that don't contain the user's slip graph — check: `tests/sim-pc.sh smoke graphs` → exits 0
- [ ] Teammates' panels still line up with the user's position on track, also when they are in a different stack — check: `tests/sim-pc.sh smoke lineup` → exits 0
- [ ] Reference lap panels line up with the user's position, are flat without a lap, and switch between best and saved laps, also after a restart — check: `tests/sim-pc.sh smoke reference` → exits 0
- [ ] Dragging and resizing one stack saves only that stack's position and size — check: `tests/sim-pc.sh smoke move` → exits 0
- [ ] With several stacks, the app publishes one VR slot per stack with its own position; the select key changes which stack the arrow keys move; removing a stack hides only its slot; and with an empty layout, or after the last panel is removed, no slot is visible — check: `tests/sim-pc.sh smoke vrstacks` → exits 0
- [ ] With two stacks on screen, the switch and the toggle hotkey each hide both windows and bring both back in the same places — check: `tests/sim-pc.sh smoke toggles` → exits 0
- [ ] Window and tray check passes, with a one-panel layout as its starting point — check: `tests/sim-pc.sh smoke window` → exits 0
- [ ] Status check passes, with the new driver control — check: `tests/sim-pc.sh smoke status` → exits 0
- [ ] Existing check still passes: settings — check: `tests/sim-pc.sh smoke settings` → exits 0
- [ ] Existing check still passes: .ibt import — check: `tests/sim-pc.sh smoke import` → exits 0
- [ ] Existing check still passes: VR support row — check: `tests/sim-pc.sh smoke vrlayer` → exits 0
- [ ] No code for the four places or the old carry-over is left — check: `! git grep -nE 'Place_|StackedTeammates' -- '*.cpp' '*.h' ui/` → exits 0
- [ ] Existing check still passes: installer — check: `tests/sim-pc.sh installer` → exits 0
- [ ] In the headset, John sees every stack and moves each one separately with the keys — judgment call: John installs the new package with iRacing closed, starts iRacing in OpenXR mode, confirms in %TEMP%\slide-guide-xr-layer.log that the multi-stack layer is loaded, then builds 4 stacks and moves each
- [ ] Going from 1 to 4 stacks lowers iRacing's average frame rate in VR by no more than 3% — judgment call: John drives the same car, track and settings with 1 and then 4 stacks, and compares frames/s in the stats lines of %TEMP%\slide-guide-xr-layer.log
- [ ] The user docs explain adding, stacking and moving panels, and no longer mention the four places — judgment call: John reads README.md and installer/README.txt

## Scope Boundaries

### In Scope

- A layout of stacks and panels, saved in config.json, that starts empty — The core of the request; it replaces the four Place_* sections
- One overlay window per stack, created and removed while the app runs — Gives each stack its own position and size. Position, size and VR placement come from the stack; colors, scroll speed, the VR switch and the on/off switch stay shared
- Add above, add below, new panel elsewhere, change graph or driver, Lined up and remove, in the Slide Guide window — With an empty layout, the window is the only place the first panel can come from
- New panels appear in a free spot with Move & resize on — John's choice; the panel is visible at once, even without iRacing
- Removal of the fixed own row, the Place_* settings and the StackedTeammates carry-over — Nobody has anything configured, so there is nothing to convert
- A menu button on every panel with the same actions as the window, plus the existing Reference lap submenu — John wants both; the menu is quicker when the overlay is on screen
- Move up / down within a stack — Without it, a new order means removing and adding panels again
- Every stack in VR as its own surface — John wants all stacks in the headset; the VR layer can show only one today
- A Move & resize hotkey that selects the next stack and outlines it — The arrow keys would otherwise move all stacks together, and the mouse is awkward in a headset
- Updated README and installer README — Both describe the four places

### Out of Scope

- Converting old layouts — John says nobody has anything configured yet
- Dragging a panel from one stack to another — Not picked; needs new mouse handling on the overlay. Remove and add does the same
- A separate look (colors, scroll speed, opacity) per stack — Not picked; matching panels are easier to compare
- Several saved layouts — Not picked
- A second graph layer behind a panel's graph — Planned in a separate session; it builds on this panel format
- New kinds of graph or telemetry — This is about layout only
- Adding or changing panels from inside the headset — The native menu isn't visible in VR; only moving and resizing work there

### Future Considerations

- Front and back graph layers per panel (the next plan)
- Drag to snap between stacks
- Saved layouts

## Decisions Considered and Rejected

- **Free stacks of ordinary panels** — rejected: Four fixed places around the user's own slip graph (telemetry-rows). John wants graphs in separate spots, layouts without his own slip graph, and an easier setup
- **All stacks appear in VR, each with its own position** — rejected: One chosen stack, or all stacks drawn on one flat panel. John's choice; one flat panel can't give stacks their own depth or angle
- **Extend the existing shared memory with one slot per stack, without changing its version** — rejected: A separate shared memory mapping per stack. An explicit list is simpler to discover, and an older VR layer still shows the first stack
- **Everyone starts empty** — rejected: Converting existing rows into one stack. John says nobody has anything configured yet
- **Controls in the window and in a menu on each panel** — rejected: Window only. John's choice, although it is more to build
- **A key selects the stack that the arrow keys move in VR** — rejected: Selecting only by clicking. Clicking is awkward while wearing a headset
- **At most 4 stacks of 5 panels** — rejected: 8 stacks, or 2. Enough locations while limiting the time spent on iRacing's render thread
- **This work merges before the front/back layers plan** — rejected: Layers first. Layers add a few settings to the new panel format; the other order would mean writing parts of them twice
- **Phase 2 tests use the window; menu steps return in phase 3** — rejected: Leaving the lineup and reference checks unchanged through phase 2. They click a menu that phase 2 removes with the user's own row, so they could not pass between the phases

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Layout model
  └── Stacks on the desktop  (blocked by Layout model)
        └── Panel menu and docs  (blocked by Stacks on the desktop)
              └── All stacks in VR  (blocked by Panel menu and docs)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/panel-stacks/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Panel Stacks contract (panel-stacks) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/panel-stacks/contract.md`. All commits belong on branch feat/panel-stacks — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/panel-stacks/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Layout model _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-stacks/spec-phase-1.md
   ```

2. **Phase 2** — Stacks on the desktop _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-stacks/spec-phase-2.md
   ```

3. **Phase 3** — Panel menu and docs _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-stacks/spec-phase-3.md
   ```

4. **Phase 4** — All stacks in VR _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-stacks/spec-phase-4.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
