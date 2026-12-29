# Corner Practice Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

John practises corners in iRacing, on full laps and by repeating one corner with Active Reset. Three things slow that down. Over a lap he can't see which corners cost him the most time against his reference lap, so he doesn't know what to practise. And after a corner he can't tell what he gained or lost there without studying the curves, so he repeats attempts without knowing which one was better. And without a cue he starts each attempt at a different place, so attempts are hard to compare.

The app already splits laps into corners, but only inside the optimum laps: the result isn't shown anywhere, and only complete laps count, so a corner repeated with Active Reset leaves no trace.

## Goals

1. When a reference lap is loaded, the app finds its corners by rules that the user can change in the window: at least 1000 ms at full throttle, then at least 300 ms off it, with the corner starting 30 m before the lift. They are numbered from 1 after the start line, and the last one runs across the line.
2. Every corner that is driven from its start to its end gets a time, on full laps and with Active Reset. The reference can be any of today's presets, also a lap imported from Garage 61.
3. A Corner delta metric shows a bar along the top of a panel with one section per corner. Its color follows the time gained or lost against the reference while the corner and its straight are driven, and is fixed at the next corner: gray within 0.05 s, green when faster, red when slower, strongest from 0.3 s.
4. A corner list of its own shows a row per corner with the reference's time, the best clean pass of this session, the last pass and its difference to the reference in the same colors, and the lap at the bottom.
5. A corner marker flashes the next corner's number three times on the left and right of the screen, larger on the side that the corner turns to. The flashes come 0.25 s apart, adjustable, and the third is where the reference lifts or, if the user chooses that, where it brakes.
6. The list and the marker can be moved, resized and switched on and off, and show in VR next to four stacks of panels.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for corners and times pass: each of the three rules moves or removes corners as described; the last corner runs across the line; a corner's lift, brake point and turn direction are right, also for a corner without braking and a chicane; a corner entered or left by a reset has no time; a repeated corner without a finished lap has one; only clean passes count as the best; a lap imported from a Garage 61 file has times by position; after another reference is loaded, best and last times are right for the new corners; an optimum that improves while it is the reference gives new reference times; and the corners of the optimum laps are the same as before — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corners: ok'` → exits 0
- [ ] Unit tests for what is shown pass: the colors at 0, 0.05, 0.3 and 1 s in both directions; the list's rows, texts and which rows show when not all fit; and the three flash positions, also across the start line, when they would fall before the previous corner's last flash, and never when the car jumps past them — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-display: ok'` → exits 0
- [ ] Unit tests for the VR slots pass: eight slots, the first four where older versions look for them, a mapping of the old size gives four slots instead of an error, and stacks get a slot before the list and the marker — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite vrslots-eight: ok'` → exits 0
- [ ] In the real app with a simulated session: without settings for them, neither the list nor the marker shows, and each comes and goes with its switch, with Hide panels and with the switch for monitors; a panel with Corner delta shows a section with the right color for a faster and a slower corner, and the section of the current corner changes color before the corner ends; the list shows the right times for a full lap and for a corner repeated with a reset; changing a corner rule in the window changes the number of corners in the list and is saved; the marker flashes the right number three times, larger on the turn's side, for a left and a right corner, and at the lift or at the brake point as chosen; the list and marker keep their place and size after they are moved, resized and the app is restarted; and with four stacks the list and both marker sides each have their own VR slot — check: `tests/sim-pc.sh smoke corners` → exits 0
- [ ] Everything else still works, and the whole smoke run with the new case stays within its limit of 300 s. Phase 4 runs it on the final code and saves the output in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; tr -d "\r" < "$f" | awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS corners \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==1 && !bad)}"'` → exits 0
- [ ] The page's rules for dropping a metric still agree with the app's, with the corner delta in the shared cases — check: `bun -e 'const t = await Bun.file("testdata/metric_drops.json").json(); process.exit(t.some(c => c.drop.graph === "cornerDelta" && c.result !== "Invalid") ? 0 : 1)' && bun test tests/panel-rules.test.js` → exits 0
- [ ] On track, John sees at a glance which corner cost the most time, how the last attempt went, and the flashes without looking away from the road, on the monitor and in the VR headset; and the corners found on his usual tracks are the ones he would count, if needed after changing the rules — judgment call: John drives full laps and repeats one corner with Active Reset, on the monitor and in VR. In VR, with the new layer installed and iRacing restarted, four stacks, the list and both marker sides all show

## Scope Boundaries

### In Scope

- Corners from the reference lap, by three rules in the window — The bar, list and marker all need the same corners
- Times of single corners, also from laps that aren't finished — John practises with Active Reset too
- Times by position for laps imported from Garage 61 — Without them such a reference has corners but no corner times. Its file has 60 rows a second, so they can be calculated
- Corner delta metric, along the top of a panel — The quick answer after a corner
- Corner list with reference, best, last and difference, and the lap — Shows which corner to practise
- Corner marker on both sides, at the lift or the brake point — John asked for it, to start each attempt at the reference's lift
- List and marker in VR, with eight slots instead of four — The list and both marker sides take three slots, so today's four leave room for only one stack

### Out of Scope

- Sounds — Not asked for; the marker is visual
- Corner names or official track maps — iRacing doesn't give them, and a table per track would have to be maintained
- Corner times for teammates — The three features are about the user against the reference; a teammate's lap can be the reference
- Choosing single corners for the marker — John left it out
- Best passes kept across sessions — John chose this session's best; stored times would also need new files
- Changing how the optimum laps are built — They keep their own fixed corner borders, so a setting for the display never changes a lap time

### Future Considerations

- None.

## Decisions Considered and Rejected

- **The app counts corners itself, by rules that the user can change, when a reference is loaded** — rejected: Correcting single numbers per track, or a table of official numbers. John's choice; the rules work on every track without maintenance
- **Colors follow the corner live and are fixed at the next corner** — rejected: Only a final color, or judging the corner without its straight. Quick, and a slow exit still counts
- **Single passes count, from full laps and Active Reset** — rejected: Only corners of complete laps. John practises both ways
- **The list shows three times and one difference** — rejected: Differences only, or columns that can be chosen. John's choice; fewer settings
- **Green and red shades by the size of the difference** — rejected: Racing colors with purple. Shows how much, not only which way
- **Flashes 0.25 s apart by default, adjustable** — rejected: 1 s, 0.5 s or fixed distances. John's choice
- **BEST is the best clean pass of this session** — rejected: Best ever, or the corners of the best lap. Shows whether today's practice works, also with Active Reset
- **The app keeps the driven times by track position for the session, and cuts them into corners again when the corners change** — rejected: Keeping one best and last time per corner. With the best lap as reference, every new best lap would otherwise empty the list
- **List and marker are overlays of their own** — rejected: A new kind of panel in a stack. Everything in a stack assumes a graph over time with rows of equal height
- **Eight VR slots, falling back to four when an older mapping is still open** — rejected: Sharing the four slots. The list or marker would silently be missing next to four stacks
- **The list and the marker are off until the user switches them on** — rejected: On by default. Teammates who update shouldn't get three new windows
- **One smoke case for all three features** — rejected: One case each. A full run takes about 267 s of the 300 s limit
- **A reference without times by position (a lap saved by an old version, or imported from Garage 61 before this) gives corners and the marker, but no times; the list says to import or save it again** — rejected: Estimating the times from the speed. The car's line is longer or shorter than the track's middle, so an estimate can be off by more than the 0.05 s that count as equal
- **The bar, list and marker use the new rules; the optimum laps keep cornerBorders() with its fixed values. Both share the search for full-throttle stretches** — rejected: The adjustable rules for the optimum laps too. Critics: the contract didn't say which; this is the smaller change, and settings for the display don't affect lap times
- **The distance before the lift is calculated from the reference's speed and times** — rejected: Reading the track's length from iRacing. Critic: the app doesn't know the length; laps already have speed
- **Corner delta is only for the user (me)** — rejected: Every driver, like all other metrics. Critic: corner times for teammates are out of scope, so it would have no meaning for them
- **Hide panels and the switches for monitors and VR also control the list and the marker** — rejected: Switches of their own for each place. Critic: new overlays would ignore them; for the user they are all panels
- **In the fallback with four slots, stacks go first, and the window says that iRacing must be restarted for the rest** — rejected: Leaving something out without a word. Critic: the list or marker would silently be missing
- **Phase 1 first checks in a recorded .ibt what Active Reset does to time, position and incident count** — rejected: Simulating it from a guess. Critic: the simulated reset could pass while the real one fails
- **The acceptance check reads the saved output of a full smoke run on the same code** — rejected: Running all cases in the check. Critic: the verifier stops a command after 120 s
- **The VR slot tests get a new suite, vrslots-eight** — rejected: Extending the suite vrslots. Critic: its line is already printed today, so the check would pass without the feature

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Corners and their times
  └── Corner delta bar  (blocked by Corners and their times)
        └── Corner list, and room in VR  (blocked by Corner delta bar)
              └── Corner marker  (blocked by Corner list, and room in VR)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/corner-practice/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Corner Practice contract (corner-practice) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/corner-practice/contract.md`. All commits belong on branch ideation/corner-practice — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/corner-practice/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Corners and their times _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/corner-practice/spec-phase-1.md
   ```

2. **Phase 2** — Corner delta bar _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/corner-practice/spec-phase-2.md
   ```

3. **Phase 3** — Corner list, and room in VR _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/corner-practice/spec-phase-3.md
   ```

4. **Phase 4** — Corner marker _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/corner-practice/spec-phase-4.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
