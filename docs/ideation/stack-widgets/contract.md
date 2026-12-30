# Stack Widgets Contract

**Created**: 2026-12-30
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

While driving in iRacing, John reads gear and corner delta from strips inside the graph panels. He can't put them where he wants: gear is always at the bottom of a panel and corner delta always at the top. They also take height from the curves, more with each strip.

The corner marker and corner list can be placed freely, but they are windows of their own that know nothing about the stacks, layouts or zoom. Reference Side, which is being built now, again has a fixed place inside a panel.

When a corner is over, its time difference is only a small number in a moving strip or one row of a list. There is no way to put just that number where he looks.

## Goals

1. Gear and corner delta are strips outside a panel's border, above or below it as John chooses, still lined up with the curves. The drivers' strip is outside too, always below. The curves get the panel's whole height, and the stack gets taller instead.
2. A stack holds panels and live widgets in any order, each with its own height. Corner list, left and right corner marker, Reference Side and corner time are live widgets: they stick by being in a stack with panels, and float by having a stack of their own.
3. Corner time is a new live widget: the current corner's number and its difference to the reference, live.
4. Live widgets are part of the layout, so switching, Undo, Duplicate, Export and Import include them, on monitors and in VR. Settings and layout files from before are converted by themselves: nothing that was on is lost, and floating widgets stay where they were.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests pass in five new suites. strip-place: strips above and below, their heights, and the anchor row that stays put, for the window, zoom and VR and back. stack-items: panels and live widgets of different heights, adding, moving and removing them, the limits (4 stacks with panels, and every live widget floating), reading and writing. widget-convert: layouts with strips inside panels, and the old sections of the corner list and marker, on and off, in every saved layout, also with 4 stacks, the list and both markers. widget-file: export and import with widgets, and files of the old form. vrslots-nine: nine slots, and mappings with eight and four. — check: `out=$(tests/sim-pc.sh unit) || { printf '%s\n' "$out" | tail -30; exit 1; }; for t in strip-place stack-items widget-convert widget-file vrslots-nine; do printf '%s\n' "$out" | grep -q "suite $t: ok" || { echo "missing: $t"; exit 1; }; done` → exits 0
- [ ] In the real app with a simulated session: strips above and below a panel, the drivers' strip below, the same space for curves with and without strips, a live widget between two panels, the same one floating, all five live widgets with what they show, dragging one with the mouse from the palette to between two panels, adding and removing a strip and a widget in the panel's menu, zoom only in a stack with panels, layouts with different widgets, Undo, conversion of old settings (after which the old sections change nothing), VR slots for floating and sticking widgets, the bell with only the right marker, and the message to restart iRacing when a slot is missing — check: `out=$(tests/sim-pc.sh smoke widgets) || { printf '%s\n' "$out" | tail -30; exit 1; }; for t in above below drivers height between float contents drag menu zoom layouts undo convert vr bell restart; do printf '%s\n' "$out" | grep -q "ok: widgets $t:" || { echo "missing: $t"; exit 1; }; done` → exits 0
- [ ] The page's rules for dropping a metric match the app's, with cases for strips: gear above, gear below, and a curve refused as a strip — check: `f=testdata/metric_drops.json; grep -qE '"graph":"gear".*"at":"stripAbove".*"result":"Done"' $f && grep -qE '"graph":"gear".*"at":"stripBelow".*"result":"Done"' $f && grep -qE '"graph":"(slip|speed|throttle|brake)".*"at":"strip(Above|Below)".*"result":"Invalid"' $f && bun test tests/panel-rules.test.js` → exits 0
- [ ] Corner list and corner marker are no longer overlays of their own — check: `! grep -nE 'class +OverlayCorner(List|Marker)' *.h && ! grep -nE 'new +OverlayCorner(List|Marker)' main.cpp` → exits 0
- [ ] Everything else still works: all smoke cases pass within the limit of 300 s. The run on the final code is saved in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; LC_ALL=C tr -d "\r" < "$f" | LC_ALL=C awk -v want="$(tests/sim-pc.sh cases | wc -l)" "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS [a-z]+ \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==want+0 && !bad)}"'` → exits 0
- [ ] John can read strips and live widgets at a glance while driving, and arranging them in the window is clear without help — judgment call: John drives a few laps on the monitor and in VR with strips above and below, one widget between panels and one floating

## Scope Boundaries

### In Scope

- Strips for gear and corner delta above or below a panel, outside its border; several on each side — The core of John's request
- The drivers' strip moves outside too, below its panel, still by itself — Otherwise one strip stays inside and the curves still lose height
- Stacks of panels and live widgets with their own heights, sharing one abstraction — John's idea; it makes sticking and floating the same thing
- Corner list and corner marker (left, right) as live widgets — John's choice
- Reference Side as a live widget, instead of a strip inside the panel — John's choice, after that project is merged
- Corner time, a new live widget — John's choice
- Palette, drag and drop, and the panel's menu for strips and live widgets — John chose the window and menu over snapping
- One conversion of old settings and saved layouts at the start; old layout files are converted on import — Teammates update without setting everything up again
- A ninth VR slot, with the message to restart iRacing when it is missing — Only needed because of corner time: slot 7 goes to Reference Side, and then all are taken
- Unit tests, one new smoke case, CLAUDE.md and README.md — Repo rules

### Out of Scope

- Sticking to the left or right of a panel — John: vertical only. A floating widget can still be placed there by hand
- Snapping while dragging on screen — John chose the window and the menu
- Floating gear or corner delta strips — John: strips that scroll always belong to a graph
- A floating number for the current gear — Not chosen; the box beside the strip stays
- The same live widget twice in a layout — Each has one VR slot, and nobody asked for it

### Future Considerations

- Live widgets beside a stack — If placing the corner list by hand turns out to be annoying
- Current gear as a live widget — The model would make it small

## Decisions Considered and Rejected

- **Scrolling strips always belong to a panel; live widgets look the same everywhere** — rejected: A strip when attached and a value when floating, or strips or values everywhere. John's choice. A strip only makes sense lined up with curves
- **Strips are only outside the panel; old layouts are converted, corner delta above and gear below** — rejected: Inside and outside as a choice, or inside at the top or bottom. John's choice; one way to do it, and the curves get their height back
- **The stack gets taller by its strips and widgets** — rejected: Same height with lower graphs. John's choice
- **A stack is a list of panels and live widgets that share an abstraction** — rejected: Widgets as windows that stick to a panel's edge, only at a stack's outer edges. John's idea; then Undo, Export, zoom and VR work without code of their own
- **A floating live widget is a stack with one item** — rejected: Windows with their own sections in the config, as now. Follows from John's model and removes the second way to place things
- **Vertical only** — rejected: Sticking to the sides as well. John's choice; sides make the geometry much more complex
- **Placed in the window and the menu** — rejected: Snapping to an edge while dragging. John's choice
- **Live widgets belong to the layout** — rejected: One place for all layouts. John's choice. The current list and marker are copied into every saved layout
- **A live widget keeps its own size in a stack, centered; only the zoom applies there. It is resized while it floats** — rejected: Taking the panel's width, or a size setting for each. John chose its own size. Resizing while floating needs no new setting
- **Start after Reference Side is merged** — rejected: Stopping that project after phase 1. John's choice; he can use it sooner
- **Whether a live widget is on is whether it is in the layout; the switches in Settings go** — rejected: Keeping the switches next to the layout. Two switches for one thing would contradict each other. A removed widget comes back at its default place, or with Undo
- **The form of layout files goes up to 2** — rejected: Keeping 1. An older version would import the panels and leave out strips and widgets without a word
- **At most 4 stacks with panels, plus one for each floating live widget. Stacks with panels use VR slots 0 to 3; one with only live widgets uses the fixed slot of its first widget by slot number. Dropping a panel on a floating widget is refused while there are 4 stacks with panels. If a stack's last panel goes, its widgets stay** — rejected: One limit of 4 for all stacks. Critic (blocker): with 4 stacks, the list and both markers, the conversion would have lost widgets
- **No release until all phases are done. One conversion, from what is on main after Reference Side; layout form 2 means only the final form** — rejected: Releases between the phases, each with its own conversion. Critic: that would be three migrations through forms nobody needs
- **Reference Side stays as it is, inside the panel at the top, until phase 3** — rejected: Moving it outside as a strip in phase 1 first. Critic: that work would be thrown away in phase 3
- **The bell rings and flashes are logged once for the layout, whichever marker is in it** — rejected: Only the left marker rings, as now. Critic: with only the right marker, the bell would be silent
- **Clicks go through a corner marker only in a stack without panels** — rejected: Letting clicks through in every stack. Critic: this works per window, and panels need clicks for their menu
- **The new smoke case gets at most 20 s, with time saved by moving the list and marker steps out of the case corners** — rejected: Raising the limit of 300 s. Critic: a full run took up to 284 s, before Reference Side added a case
- **Corner time stays in the first release** — rejected: Leaving it for later, which would also save the ninth VR slot. John's choice; critic: it needed a reason of its own, which the problem now states

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Reference Side is merged
  └── Strips outside the panels  (blocked by Reference Side is merged)
        └── Live widgets in stacks  (blocked by Strips outside the panels)
              └── Reference Side and corner time  (blocked by Live widgets in stacks)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/stack-widgets/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Stack Widgets contract (stack-widgets) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/stack-widgets/contract.md`. All commits belong on branch ideation/stack-widgets — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/stack-widgets/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=3/3 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Reference Side is merged _(blocking)_

   ```bash
   # Review: Reference Side is merged
   ```

2. **Phase 2** — Strips outside the panels _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/stack-widgets/spec-phase-1.md
   ```

3. **Phase 3** — Live widgets in stacks _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/stack-widgets/spec-phase-2.md
   ```

4. **Phase 4** — Reference Side and corner time _(blocked by Live widgets in stacks)_

   ```bash
   /ideation:execute-spec docs/ideation/stack-widgets/spec-phase-3.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
