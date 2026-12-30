# Corner List Bars Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

The corner list shows how much longer the last pass of each corner took than the reference, in a column of boxes that all have the same size. While driving, the numbers have to be read one by one to find the corner that costs the most. BEST has no comparison at all, and one last pass says little about the usual pace.

## Goals

1. In each of the columns BEST, AVG and LAST, the corner that loses the most to REF has a full, bright red bar, and the others have shorter and darker ones in order. Corners faster than REF have green bars, ranked the same way.
2. A new column AVG shows the average of the best 3 of the last 5 clean passes of each corner.
3. The +/- column is gone, and the list keeps its size and its text size.
4. Another time column gets its bars from the same ranking function, without new code for ranking or colors.

## Success Criteria

- [ ] Both projects build — check: `tests/sim-pc.sh build` → exits 0
- [ ] Bars: ranked within the column and by direction, equal differences get equal bars, 0.05 s or less is gray, no time means no bar. While a corner runs it has no bar and no other bar changes. The LAP row has no bar, and its text is green, red or gray. White text has a contrast of at least 4.5 on every bar. The text size in the default window is the same as before — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-list-bars: ok'` → the suite passes
- [ ] AVG: best 3 of the last 5 clean passes, the average of fewer if there are only 1 or 2, a dash without any, passes with an incident skipped, Active Reset repeats counted; the LAP row uses full laps — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-average: ok'` → the suite passes
- [ ] In the running app the list logs REF, BEST, AVG and LAST in that order with the right times, with a row where AVG differs from both BEST and LAST, and gives its reason when no corners are found. Captured pixels show a full red bar on the worst corner, a shorter one on another, a green one on a faster corner and none on the current corner — check: `tests/sim-pc.sh smoke corners` → exits 0
- [ ] The list looks like mockup B in Move & resize, on screen and in the headset, and the worst corner is found at a glance — judgment call: John compares it with version B in mockup/corner-list.html (green is darker on purpose) on the Sim PC, and uses it while driving

## Scope Boundaries

### In Scope

- Ranked bars behind the times in BEST, AVG and LAST — The request
- AVG column: best 3 of the last 5 clean passes of a corner, and in the LAP row of the last 5 clean full laps — Asked for by John, takes the space of +/-
- Remove the +/- column — The bars replace it
- In the LAP row, green, red or gray text instead of bars — One lap can't be ranked against corners; the color keeps the comparison that +/- gave this row
- The corner in progress runs its time without a bar until it is finished, and the other bars stay still — Less movement while driving
- New made-up rows for Move & resize, with different differences in each column — Today's would show every BEST bar the same
- Unit tests, smoke test, README and CLAUDE.md updated — They describe the +/- column today

### Out of Scope

- Choosing columns in Settings — John: we add them in code
- Settings for how AVG is calculated — One fixed rule, easy to change in code
- The corner delta strip and the corner marker — They keep their colors and numbers

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Bars inside each time's cell** — rejected: Fully colored cells, or strips under the times. John chose B from the mockups
- **Color and rank in every time column** — rejected: One bar column in place of +/-. John wants every column, also later ones, to show how it compares
- **Green only if faster than REF** — rejected: The best of the column is always green. Green would otherwise also show on corners that lose time
- **Bar length and brightness follow the rank** — rejected: They follow the size of the difference. One big mistake would flatten all other bars
- **Best 3 of the last 5 clean passes of the corner** — rejected: The last 5 passes including incidents, or only full laps. A bad pass doesn't cost a place, and Active Reset practice counts
- **With 1 or 2 clean passes AVG is the average of those** — rejected: A dash until there are 3. John wants to see something from the first pass
- **The current corner keeps its place in the ranking by its last whole pass, but its bar is hidden while it runs** — rejected: Rank it live, or leave it out. Both would make the other bars jump
- **The bars have their own colors, all dark enough for white text; only green differs from the mockup** — rejected: The mockup's bright green, or the colors of the corner delta strip. White times on those would be hard to read, and the strip keeps its colors
- **The LAP row's AVG comes from whole laps in the drive history** — rejected: A new list of iRacing's lap times. The history already has them with clean marks; its times can differ from iRacing's by about a hundredth of a second

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Bars and AVG in the corner list
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Corner List Bars contract (corner-list-bars) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot contract.md`. All commits belong on branch feat/corner-list-bars — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Bars and AVG in the corner list _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/corner-list-bars/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
