# Panel Layouts Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

John and his teammates use Slide Guide for practice, races, sim nights and watching a teammate in an enduro, and want other panels for each. The app keeps exactly one layout and saves every change over it, so each change of occasion means building the panels again by hand, and the previous arrangement is lost.

A good layout can't be passed on either: every teammate has to rebuild it panel by panel, and it may not fit their screen.

## Goals

1. Any number of named layouts up to 20, each with its panels, stacks and places on screen and in VR. Switching takes one click in the Slide Guide window, or two with unsaved changes, and shows within a second.
2. Changes show at once but only Save keeps them: a dot marks a layout with unsaved changes, Reset goes back to the last save, and nothing that would lose changes happens without asking. Unsaved changes survive a restart.
3. A layout goes to a teammate as a file, or to every teammate online with Share with teammates. They choose Add or Dismiss; nothing on their screen changes until they switch to it. The sender sees who received it and who didn't.
4. One zoom for the screen and one for VR, 25% to 200%, make every layout fit this PC, without changing or sharing the layouts themselves.
5. The panels that someone has before the update are there after it, as the layout "My layout".

## Success Criteria

- [ ] The app builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for layouts pass: layouts read back as written; a config.json without them, in the panel format of the metrics palette or the older one with a graph per panel, becomes "My layout" with the same panels and no unsaved changes; a damaged layout is left out without losing the others; new, duplicate, rename, delete, save, reset and switch follow the rules (unique names of 1 to 32 characters, at most 20, never none); whether there are unsaved changes is right after a change, after undoing it by hand, and after writing and reading the file; bad commands are rejected — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite layouts: ok'` → exits 0
- [ ] In the real window: switching shows the other layout's panels at their own places within a second, also in VR (read from the shared memory, where stacks that are gone no longer show), with new curves, also between a layout and its duplicate; a changed panel, a moved stack and a VR nudge each set the dot, and Save and Reset clear it; switching, New, Duplicate, Import and Delete ask when changes would be lost, and Save, Discard and Cancel do what they say; everything, unsaved changes included, is the same after a restart; and a config.json in either older format opens as "My layout" without the dot — check: `tests/sim-pc.sh smoke layouts` → exits 0
- [ ] Unit tests for layout files pass: a layout written to a file reads back the same; it holds no teammates, team key or other settings; it is centered on another screen size; a name that exists gets a number; damaged, huge and foreign files are refused with a reason — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite layoutfile: ok'` → exits 0
- [ ] With the real window and file dialogs, a layout is exported, imported and used; a wrong file shows why it was refused; and config.json is still saved in the same place — check: `tests/sim-pc.sh smoke layoutfile` → exits 0
- [ ] Unit tests for sharing pass: the largest possible layout (4 stacks of 5 full panels) with the longest names fits in one packet of at most 1200 bytes and reads back the same; damaged and oversized ones are dropped; a packet with a layout isn't taken for telemetry; every repeat and answer has a higher seq from the same counter as telemetry, as the relay requires — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite sharing: ok'` → exits 0
- [ ] With a simulated teammate, behind a simulated relay with the real one's rules (tag, v, name, at most 1200 bytes, seq strictly rising per name) that also drops packets: sharing sends the layout and shows who received it, and after 10 seconds who didn't, counting only teammates heard from in the last 10 seconds, and naming those whose version can't receive it; telemetry goes on; a received layout is offered once, also when it is sent again; Add adds it without switching, Dismiss drops it; and the panels on screen don't change meanwhile — check: `tests/sim-pc.sh smoke share` → exits 0
- [ ] Unit tests for zoom pass: sizes, places and the space between stacks scale around the middle of the screen, and in VR around the default place; zooming out and back in changes no saved number; a drag at any zoom saves where the stack really is, within a pixel on screen, and leaves its saved size alone, also for a row 100 pixels high at 25% — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite zoom: ok'` → exits 0
- [ ] With the real window: the zoom keys work only in Move & resize mode; VR zoom changes the size and place in the shared memory and screen zoom doesn't, each within its limits; zooming out and back in leaves every saved number as it was; every layout uses them; neither sets the dot; they are there after a restart; and a stack dragged at 50% stays where it was dropped — check: `tests/sim-pc.sh smoke zoom` → exits 0
- [ ] Every smoke case passes, old and new — check: `tests/sim-pc.sh smoke all` → exits 0
- [ ] The installer still builds and passes its checks — check: `tests/sim-pc.sh installer` → exits 0
- [ ] In the headset, VR zoom makes all stacks smaller or bigger together, and switching layouts leaves no old panel behind — judgment call: John zooms and switches between two layouts with other stacks while iRacing runs in VR
- [ ] The window works like the try-out — judgment call: John makes a practice, a race, a sim night and an enduro layout, switches between them, and finds every action of the bar and the "..." menu in mockup/panel-layouts.html in the same place, or accepts the difference by name
- [ ] The docs explain layouts, sharing and zoom, and none still says there is one layout or that panel changes are kept without Save — judgment call: John reads README.md (which says "Every change is saved right away") and installer/README.txt; the reviewer checks CLAUDE.md for how layouts are stored, the commands, the packet, the zoom keys and the smoke cases

## Scope Boundaries

### In Scope

- Named layouts in config.json. The working panels stay in Layout.stacks, as today; the saved layouts and which one is open are stored beside them — The core; everything that reads the panels today keeps working, and unsaved changes survive a restart for free
- The bar on the Panels tab: a button per layout, a dot for unsaved changes, Save, Reset, and a "..." menu with New, Duplicate, Rename, Delete, Export to file and Import file — The design John chose in the try-out
- Asking Save, Discard or Cancel before anything that would lose changes, and before Delete, inside the page — John's choice; a browser dialog would block the window
- The existing panels become "My layout"; New starts with one panel with the user's slip angle; there is always a layout — Nobody starts over after the update
- Teammate 1 and 2 stay one setting for all layouts, and are never in a shared one — The receiver may be the sender's Teammate 1
- Export and import of a layout as a file, centered on the receiver's screen — Works for anyone, at any time, for example in Discord. Fitting it to a smaller screen without resizing by hand comes with the zoom
- Updated README, installer README and CLAUDE.md, with each part — They describe one layout that saves itself
- Share with teammates: the open layout as it is on screen, in one compact packet over the relay, repeated until received, for at most 10 seconds, with "Received by Austin" or who didn't get it — The quickest way when the team is online; needs no change to the relay
- Received layouts wait in the window with Add and Dismiss until the app exits, the latest per teammate — John's choice; a layout must never change the screen of someone who is driving
- Screen zoom and VR zoom, 25% to 200% in steps of 5%, with keys in Move & resize mode (ctrl-plus and ctrl-minus for the screen, with shift for VR) and in Settings; the minimum row height counts for the saved size, so a zoomed row can be lower — Makes a shared layout fit another screen or headset; the text keeps its size on screen, so it stays readable

### Out of Scope

- A hotkey, tray menu or panel menu to switch layouts — John dropped the hotkey and didn't choose the others
- Switching by itself with the session — iRacing can't tell a sim night or watching an enduro from the rest
- Keeping shared layouts in step — A teammate gets a copy, and may change it
- Keeping layouts on the relay for teammates who are offline — The relay stores nothing; a file does this
- Choosing who gets a shared layout — John chose Add or Dismiss for everyone online
- Other settings per layout, such as scroll speed, or monitors and VR on or off — They stay the same for all layouts; stated to John as an assumption, without an objection
- Fitting a received layout to the screen automatically — John chose the zoom instead

### Future Considerations

- A hotkey to switch layouts, if a need shows while driving

## Decisions Considered and Rejected

- **Changes are kept only by Save, with a marker and Reset** — rejected: Saving every change right away with a reset point. John's later choice, replacing the first answer
- **Ask Save, Discard or Cancel when switching with unsaved changes** — rejected: Keeping unsaved changes per layout, or discarding them. John's choice
- **Switching only in the Slide Guide window** — rejected: A hotkey, the panel menu or the tray menu. John dropped the hotkey when choosing to be asked about unsaved changes, and didn't pick the others
- **Sharing by file and through the app** — rejected: A code to copy and paste. John's choice
- **Teammates choose Add or Dismiss** — rejected: Adding it to their list without asking, or picking one receiver. John's choice; nothing changes while someone drives
- **One zoom per PC, separate for screen and VR** — rejected: Fitting received layouts automatically, or resizing the open layout. John's choice; saved places are never recalculated, so nothing drifts
- **Zoom keys only in Move & resize mode** — rejected: Always. Global keys are taken from every other program, also zooming in a browser
- **Layouts as buttons on one line with Save, Reset and "...", and Share in that menu** — rejected: A drop-down list, or the actions on a line of their own. John's choice after trying both
- **John alone does the real checks, and sharing is tested with a simulated teammate** — rejected: A real test with Austin or Pauly. John's choice
- **A shared layout travels in packets of its own** — rejected: An extra field in telemetry packets. Older versions drop such packets whole, and telemetry keeps its size and rate
- **Built after feat/metrics-palette is merged** — rejected: Building on the format of today. That branch replaces the panel format, and its Teammate 1 and 2 are what makes a layout work for someone else
- **A shared layout is one packet with short codes for metrics** — rejected: Splitting it into numbered parts. Critic finding: there are only 36 metrics, so the largest layout is estimated at 900 of 1200 bytes. Measured first in that phase; if it doesn't fit, John decides.
- **The simulated relay in the smoke tests gets the real relay's rules** — rejected: Counting packets, as it does today. Critic blocker: sharing could pass every test and still be dropped by the real relay, and John tests without a teammate
- **Layout files have a smoke case of their own** — rejected: Part of the layouts case. Critic finding: a case is stopped after 120 seconds

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Metrics palette is merged
  └── Layouts, Save and Reset  (blocked by Metrics palette is merged)
        ├── Layout files  (blocked by Layouts, Save and Reset)
              └── Share with teammates  (blocked by Layout files)
        └── Zoom  (blocked by Layouts, Save and Reset)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/panel-layouts/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Panel Layouts contract (panel-layouts) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/panel-layouts/contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/panel-layouts/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Metrics palette is merged _(blocking)_

   ```bash
   # Review: Metrics palette is merged
   ```

2. **Phase 2** — Layouts, Save and Reset _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layouts/spec-phase-1.md
   ```

3. **Phase 3** — Layout files _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layouts/spec-phase-2.md
   ```

4. **Phase 4** — Share with teammates _(blocked by Layout files)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layouts/spec-phase-3.md
   ```

5. **Phase 5** — Zoom _(blocked by Layouts, Save and Reset)_

   ```bash
   /ideation:execute-spec docs/ideation/panel-layouts/spec-phase-4.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
