# Layout auto-save Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

John edits a layout and then has to remember to press Save. Until then a dot marks it as unsaved, and switching to another layout stops at a question about saving or discarding. The app already writes every edit to its settings at once, so Save is an extra step that only copies the panels on screen into the named layout.

Sharing has two mechanisms, a file and sending over the relay, and both are hidden in the "..." menu. The relay one needs everyone online at the same time and has its own packets, codes, offers and tests.

## Goals

1. Every change to the open layout (a metric, a panel, a stack's place on screen or in VR) is part of that layout without any action. There is no Save, Reset, dot, or question about unsaved changes, and switching always takes one click.
2. An Undo button takes back the latest change to the open layout, one step per click, up to 50 steps since it was opened.
3. Export and Import are buttons on the bar of the Panels tab, and a .sglayout file is the only way to share a layout.
4. After the update everyone has the same layouts and the same panels on screen as before it.

## Success Criteria

- [ ] The app builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for auto-save and undo pass, in a new suite "autosave": a change is kept in the open layout and in no other; undo returns the exact state before each change, in reverse order, for at most 50 steps; a change that ends where it began makes no step; key presses less than a second apart are one step; opening another layout empties the steps, renaming doesn't; settings from an older version with unsaved changes keep the panels in use; the removed commands are rejected; damaged settings never overwrite a good layout: without a usable open layout the panels in use become a layout of their own, and without usable panels the saved copy is opened — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite autosave: ok'` → exits 0
- [ ] In the real window: a changed panel, a dragged stack and a VR nudge are each still there after switching away and back, without a question, and after a restart; Undo takes back each of them on screen, in VR and in config.json, and is disabled when there is nothing to undo; New and Duplicate don't ask, and Delete does; and a config.json from the older version with unsaved changes starts with the panels in use on screen, keeps them in the open layout after switching away and back, and leaves the other layouts as they were; a change and a switch sent right after each other lose nothing; and after Undo of a VR nudge the same stack is still the selected one, and the curves go on — check: `tests/sim-pc.sh smoke layouts` → exits 0
- [ ] Export and Import work from their buttons, with the real file dialogs; both buttons are visible outside the "..." menu while it is closed, which the case asserts; and an imported layout is added without opening it — check: `tests/sim-pc.sh smoke layoutfile` → exits 0
- [ ] Nothing of sharing over the relay is left in the app, its page, its tests or the user's documentation — check: `test ! -e LayoutShare.h && test ! -e LayoutShare.cpp && ! tests/sim-pc.sh cases | grep -qx share && { grep -nEi 'LayoutShare|ShareSender|ShareInbox|ShareAnswer|encodeShare|sendShare|shareLayout|addShared|dismissShared|team_share|cantShare|canShare|Share with teammates|teammate shares a layout' *.cpp *.h *.vcxproj *.filters ui/panel.html tests/*.cpp tests/*.ps1 tests/*.sh tests/*.vcxproj README.md installer/README.txt CLAUDE.md; test $? -eq 1; }` → exits 0, with no lines
- [ ] The page has no Save, Reset, Discard or mark for unsaved changes, and has Undo — check: `grep -q 'id="undoLayout"' ui/panel.html && { grep -nE 'id="(saveLayout|resetLayout|askDiscard)"|unsaved' ui/panel.html; test $? -eq 1; }` → exits 0, with no lines
- [ ] All unit tests pass, team telemetry included — check: `tests/sim-pc.sh unit` → exits 0
- [ ] Every smoke case passed in one full run of exactly these files, within the limit of 300 s. Phase 2 runs it and saves its output in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; LC_ALL=C tr -d "\r" < "$f" | LC_ALL=C awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && !bad)}"'` → exits 0
- [ ] In a headset, a stack that was moved with the keys goes back with one click on Undo — judgment call: John, once after the merge, in Move & resize with iRacing running

## Scope Boundaries

### In Scope

- Every change goes into the open layout by itself, from the page, a panel's menu, a drag or the VR keys — The request
- Save, Reset, the dot and the Save/Discard question go, in the page and in the commands — They have no meaning any more; Delete still asks, because it can't be undone
- An Undo button on the bar: one step per change, a drag is one step, key presses less than a second apart are one step; in memory only, emptied when another layout is opened — Auto-save would otherwise overwrite a good layout with one mistake; John's choice
- The bar has the layouts, Undo, Export, Import and "..." with New, Duplicate, Rename and Delete — John's choice
- Sharing over the relay goes: button, offers, packets, codes, unit tests and the smoke case. Also the "shares" flag in telemetry — John chose files only. Known effect: a teammate on an older version who shares is told that yours "needs a newer version of Slide Guide", until they update too
- When settings are loaded, the panels on screen win over the saved copy of the open layout, but only if both can be read. Otherwise the readable one is kept, and no other layout is touched — Nobody's screen changes with the update, and a damaged file can't overwrite a good layout
- README, installer README and CLAUDE.md — They describe Save, Reset and sharing over the relay

### Out of Scope

- Redo, ctrl-Z and a global hotkey for Undo — John chose a button; global hotkeys take keys from other programs
- Undo after a restart, after switching layouts, or of Delete — Steps are in memory for the open layout only; Delete asks first
- Undo for the teammates, zoom, text size and other settings — They aren't part of a layout
- Changes to config.json's structure or the .sglayout format — Both already hold everything, and older files must keep working
- Changes to the relay — It passes packets on without reading them, and teammates on older versions still share through it
- Publishing a release — Only when John asks for one
- Writing VR key moves to the file before Move & resize ends — As today: they are saved when the mode or the app ends, not on every key press

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Every change is saved in the open layout by itself** — rejected: Changes kept only by Save, with a dot and Reset. John's request; it replaces his earlier choice in panel-layouts
- **Sharing by file only** — rejected: Keeping Share with teammates next to it. John's choice: one way to share, and much less code
- **Undo one step at a time** — rejected: Undoing everything since the layout was opened, or no undo. John's choice; one mistake shouldn't cost the good changes
- **Export and Import on the bar, the rest in the "..." menu** — rejected: Everything on the bar, or everything in the menu. John's choice
- **Layout.stacks stays beside the saved copy in config.json** — rejected: Keeping the panels only in the saved layout. Everything reads the panels there, and an older version can still read the file
- **The full smoke run is checked from its saved output** — rejected: Starting the full run as the check. Critic blocker: a check is stopped after 120 s, and the full run takes about 267 s
- **Changes are kept right after each command, and always before another layout is opened** — rejected: Once in each pass of the main loop. Critic finding: a change and a switch can arrive in one pass, and the change would be lost
- **Undo keeps the windows, their curves and the selected stack** — rejected: Making all windows new, as Reset does. Critic finding: after Undo the VR keys would move the first stack instead of the one being placed
- **Stop sending the "shares" flag** — rejected: Keep sending it for older versions. They would wait for an answer that never comes

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Remove sharing over the relay
  └── Auto-save, Undo and the bar  (blocked by Remove sharing over the relay)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/layout-autosave/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Layout auto-save contract (layout-autosave) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/layout-autosave/contract.md`. All commits belong on branch feat/layout-autosave — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/layout-autosave/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Remove sharing over the relay _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/layout-autosave/spec-phase-1.md
   ```

2. **Phase 2** — Auto-save, Undo and the bar _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/layout-autosave/spec-phase-2.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
