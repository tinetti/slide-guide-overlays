# Always One Panel Contract

**Created**: 2026-12-27
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

The panel layout starts empty and can be emptied again. Someone who installs the app and drives sees nothing until they open the Slide Guide window and add a panel.

The empty layout also needs its own texts and behavior in the window, and has to be explained in the README and the installer's notes.

## Goals

1. Whenever the saved layout has no valid panel (new install, emptied layout, only invalid entries), the app shows exactly one stack with one panel: the user's own slip graph.
2. The only panel in the layout can't be removed: its Remove is grayed out in the window and in the panel's menu, and a remove command for it is refused and changes nothing.
3. Everything else about panels stays as it is: the last panel of a stack can still be removed while another stack exists, and the only panel's driver and graph can be changed.

## Success Criteria

- [ ] Unit tests pass, including: the starting layout is one stack with one me / slip panel and the same ids and position every time; a layout with panels is left as it is; removing the only panel is refused and changes nothing; removing the last panel of one of two stacks works — check: `tests/sim-pc.sh unit` → exits 0
- [ ] Without a config file, one overlay shows me / slip on track and Move & resize stays off. When the only panel left is a different one (another graph, moved from the starting place), its Remove is disabled in the window, a remove command sent anyway is logged as ignored, and the panel, its place and config.json stay as they were, also after a restart — check: `tests/sim-pc.sh smoke stacks` → exits 0
- [ ] The me / slip panel shows for an empty list of stacks, for a list with only invalid entries and for a Layout of the wrong type, at startup and when config.json is changed to an empty list while the app runs; its driver and graph can be changed — check: `tests/sim-pc.sh smoke choices` → exits 0
- [ ] In a panel's menu, Remove is grayed out for the only panel and works for others — check: `tests/sim-pc.sh smoke menu` → exits 0
- [ ] Without a saved layout exactly one VR slot is published in Move & resize, and removing another stack hides only that stack's slot — check: `tests/sim-pc.sh smoke vrstacks` → exits 0
- [ ] The other smoke cases still pass: graphs, window, move, toggles, status, settings, import, vrlayer, lineup and reference — check: `for c in graphs window move toggles status settings import vrlayer lineup reference; do tests/sim-pc.sh smoke $c || exit 1; done` → exits 0
- [ ] The window has no empty-layout message any more — check: `! grep -qE 'noPanels|You have no panels yet' ui/panel.html` → exits 0
- [ ] README.md, installer/README.txt and CLAUDE.md describe the starting panel and no longer say that the layout starts empty — judgment call: John reads the three changed passages in the pull request

## Scope Boundaries

### In Scope

- Starting layout of one me / slip panel whenever the saved layout has no valid panel — The core of the request; used by readLayout(), so startup and config reloads are both covered
- Refuse to remove the only panel, with Remove grayed out in the window and the panel's menu — This is what makes it "always"
- Remove the empty-layout texts from the window — They can't appear any more
- Unit and smoke tests, README.md, installer/README.txt and CLAUDE.md — The smoke cases stacks, menu, choices and vrstacks and the unit test that removes each panel (its one-panel pass) expect an empty layout, and graphs waits on a text that goes away

### Out of Scope

- At least one panel in every stack that is ever created — A second stack still goes away with its last panel
- Turning Move & resize on at the first start — John chose that the panel simply appears when driving
- Preventing that everything is hidden — The switch for all panels and its hotkey stay the way to hide them
- Writing the starting layout to config.json at startup — It is saved with the first change, like other settings

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Remove is grayed out for the only panel** — rejected: Remove resets the only panel to me / slip. John's choice; it is one more behavior to explain and does nothing visible if the panel already shows that
- **The starting panel appears when driving, with Move & resize off** — rejected: Turn Move & resize on at the first start. John's choice; nothing unexpected covers the screen
- **The starting layout is applied in readLayout()** — rejected: Write it to config.json at startup, or build it into layoutFromJson(). The first misses later reloads; the second mixes a product default into the code that only checks and reads the file
- **Everyone without a panel gets the starting one, also people who removed all of theirs** — rejected: panel-stacks: everyone starts empty, and removing every panel leaves nothing on screen. Replaced by John's request to always require a panel

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Always one panel
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Always One Panel contract (always-one-panel) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot contract.md`. All commits belong on branch ideation/always-one-panel — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Always one panel

   ```bash
   /ideation:execute-spec docs/ideation/always-one-panel/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
