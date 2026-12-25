# Stacked Teammates Contract

**Created**: 2026-12-24
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

Drivers who want to compare their slip trace with a teammate's have to line up two separate windows by hand. The Teammate overlay moves and resizes on its own, never appears in VR, and shows whoever is driving instead of the teammate the user wants.

Nothing on the overlay itself lets the user change this. Today it takes an edit to config.json.

## Goals

1. From a menu button in the lower left corner of the user's own graph, the user can set each teammate, or their own relayed data, to Off, Above or Below in one trip through the menu.
2. Stacked teammates are drawn in the same window as the user's own graph, so they move, resize and appear in VR together.
3. Several teammates can be stacked at once, choices survive a restart, and a teammate can still be watched after leaving the car.
4. The management window offers the same choices, and the separate Teammate overlay no longer exists.
5. Overlays and telemetry keep running while the menu is open.

## Success Criteria

- [ ] The current commit builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests pass: each row gets its own teammate's data; the menu lists teammates heard from, saved ones and the user; bad stack commands are rejected; saved lists read back with no blank entries; and for any stack, the user's own row keeps its place and size on the desktop and in VR, with VR height automatic or fixed, tilted and turned — check: `tests/sim-pc.sh unit` → exits 0
- [ ] With a simulated iRacing session on track and test packets from two teammates, stacking one above and one below makes the overlay three rows tall without moving the user's own row; each row's picture changes only when its own data does; turning both off restores the original size and position; and with someone stacked the overlay stays up when the session changes from on track to connected — check: `tests/sim-pc.sh smoke stack` → exits 0
- [ ] In the same simulated session, a real mouse click on the menu button opens the menu; choosing Below for a teammate saves it in config.json and it survives a restart; while the menu stays open, packets keep reaching the fake relay and a stacked row's picture keeps changing — check: `tests/sim-pc.sh smoke menu` → exits 0
- [ ] Choosing Off, Above or Below in the management window changes config.json, and a choice made elsewhere shows up in the window — check: `tests/sim-pc.sh smoke choices` → exits 0
- [ ] The management window's existing checks still pass — check: `tests/sim-pc.sh smoke toggles && tests/sim-pc.sh smoke status && tests/sim-pc.sh smoke window && tests/sim-pc.sh installer` → exits 0
- [ ] No code, project, installer or test file mentions the removed Teammate overlay — check: `grep -rn OverlaySlipAngleRemote . --include='*.cpp' --include='*.h' --include='*.vcxproj' --include='*.filters' --include='*.html' --include='*.json' --include='*.ps1' --include='*.txt' --include='*.md' --exclude-dir=docs --exclude-dir=.worktrees; test $? -eq 1` → exits 0
- [ ] The user docs describe stacking and no longer mention a separate Teammate overlay or its switch — judgment call: John reads README.md and installer/README.txt
- [ ] On track with a teammate online, John stacks them from the overlay menu, sees both rows on the desktop and in VR with his own graph in the same place and at the same size as before, and still sees the teammate after leaving the car — judgment call: John does this walkthrough on the Sim PC with the headset on

## Scope Boundaries

### In Scope

- Stacked rows inside the user's own overlay, each with the teammate's name, computed with that teammate's car geometry — The core request
- Each row is as tall as the user's graph is today; the window and VR panel grow so the user's own graph doesn't move or shrink, and saved position and size always describe the user's own row — Changing the stack mid-session must not disturb the graph the driver relies on
- Menu button in the lower left of the user's own row, dimmed until the mouse is over it, opening a native menu with Off, Above and Below per teammate — The control the user asked for
- The menu lists teammates heard from this session, saved ones, and the user's own relayed data — Names aren't hardcoded, an offline teammate can still be turned off, and the user kept own data as a connection check
- Idle or offline teammates keep their row, with a dimmed name and a flat line — User choice: the overlay never changes size by itself
- While someone is stacked, the overlay stays up whenever iRacing is connected — Keeps the ability to watch a teammate's stint from outside the car
- Same Off, Above and Below choices in the management window, replacing the Teammate switch — Works before the user is on track, when there is no overlay to click
- Remove the separate Teammate overlay from the app, the per-person installers and the docs — This feature replaces it
- Fix Config::getStringVec, which returns a blank entry for every real one — Small existing bug found on the way; it also puts blank names in General.team_vars
- Update the management window's phase 2 plan where it refers to the removed overlay — That phase is built next and would otherwise bring it back
- Simulated iRacing session in the smoke tests, with window capture and real mouse clicks — The test runner won't run beside iRacing, and without a session there is no overlay to test

### Out of Scope

- Using the menu inside VR — The VR panel is a picture with no input; choices made on the desktop do show there
- Drawing teammates over the user's own graph — The request is stacking
- Different sizes, colors or scroll speeds per row — Not requested; matching rows are easier to compare
- Relay or packet format changes — The relay already sends every teammate's data to everyone
- Carrying over the old Teammate overlay's on/off setting — It never named a teammate, so there is nobody to stack; the user picks once from the menu
- Moving the overlay when a row above would run off the top of the screen — The user's own graph must not move by itself; the user can drag the overlay down or choose Below, and the README says so

### Future Considerations

- Hotkeys for changing the stack, only if people need to change it with the headset on

## Decisions Considered and Rejected

- **Draw stacked teammates in the user's own overlay window** — rejected: Two windows snapped together. Only one overlay can publish to VR, and one window can't drift apart
- **Several teammates, each with their own setting** — rejected: One teammate at a time. User choice, matching the per-name menu in the request
- **Keep the overlay up outside the car while someone is stacked** — rejected: Hide it with the user's own graph. Would remove the ability to watch a teammate's stint
- **Build between the management window's phases 1 and 2** — rejected: After it is finished, or before it. Reuses its test runner and window without building phase 2 features for an overlay that is going away
- **Idle teammates keep a flat row** — rejected: Shrink the overlay until they drive. The overlay shouldn't change size by itself during a race
- **Keep the user's own relayed data as a menu entry** — rejected: Drop it. User wants to check the connection without a teammate online
- **Same choices in the management window** — rejected: Remove the Teammate switch and offer nothing there. The overlay isn't on screen until the user is on track
- **Menu button always visible, dimmed** — rejected: Only on mouse-over. Easier for a new user to find; the cost is a faint icon in VR
- **Save one position per teammate, with rows in name order** — rejected: Separate above and below lists. Critic: two lists allow a teammate to be in both, and need extra rules to prevent it
- **Tests simulate an iRacing session through its shared memory, proven before anything else is built** — rejected: Assume an overlay is on screen during tests, or add a test-only switch to the app. Critic blocker: no overlay exists with iRacing closed; a switch in the app would skip the real rules
- **Remove the separate overlay in phase 2, together with its switch** — rejected: Remove it in phase 1. Critic: phase 1 would leave a switch that does nothing and break existing checks
- **Open the menu on the management window's thread and send the choice back through its command queue** — rejected: Open it from the main loop. Critic: a native menu blocks the thread it runs on, which would freeze overlays and telemetry
- **Stack offsets are calculated from the user's own row and never saved** — rejected: Save the full window size as today. Critic: a stacked height would be saved as the base size, and a fixed VR height would squash the graph

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Management window phase 1 is committed
  └── Stacked rows  (blocked by Management window phase 1 is committed)
        └── Menu and window controls  (blocked by Stacked rows)
              └── John's walkthrough  (blocked by Menu and window controls)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/stacked-teammates/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Stacked Teammates contract (stacked-teammates) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/stacked-teammates/contract.md`. All commits belong on branch feat/stacked-teammates — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/stacked-teammates/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Management window phase 1 is committed _(blocking)_

   ```bash
   # Review: Management window phase 1 is committed
   ```

2. **Phase 2** — Stacked rows _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/stacked-teammates/spec-phase-1.md
   ```

3. **Phase 3** — Menu and window controls _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/stacked-teammates/spec-phase-2.md
   ```

4. **Phase 4** — John's walkthrough _(blocked by Menu and window controls)_

   ```bash
   # Review: John's walkthrough
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
