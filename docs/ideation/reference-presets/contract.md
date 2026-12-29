# Reference Presets Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: contract-2026-12-28.html

## Problem Statement

John and his teammates follow a reference lap to copy its slip angles and inputs. It is their best lap or one saved lap, and every such lap has corners that were driven better on another lap.

Those better corners are lost: a lap slower than the best is thrown away when it ends. Teammates' laps can only be used by saving their most recent one by hand, during the session.

iRacing's own optimal lap joins fixed sectors, which contain several corners, and gives only a time and not the inputs to copy.

## Goals

1. In the Slide Guide window and in every panel's menu, the user can pick a preset for the reference: my best lap, saved lap, session best lap, session optimum and all-time optimum (MVP); team best lap, team session optimum and one teammate's optimum (Full).
2. After each clean lap, every corner in which that lap was faster than the optimum replaces the optimum's corner, so the optimum's total time never goes up. When a new best lap moves the borders, corners from earlier laps are not looked at again.
3. A lap that this version records with an incident never enters an optimum or a best lap.
4. The chosen preset, the all-time optimum and the user's own session laps survive a restart of the app. Session laps start again in a new iRacing session, and in offline testing also when iRacing or the app closes.
5. While the team optimum is the reference, every panel that shows the reference also shows whose corner is quickest: a strip with a color per driver, and the driver's short name in a box beside the panel (Full).

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for corners and joining pass: borders lie 0.5 s before the lift that ends a full-throttle stretch of the best lap, and the straight after the line is a part of its own; short lifts and short full-throttle blips make no border; a lap without full throttle is one corner; a faster corner replaces the optimum's, also from a lap that is slower overall; the total equals the sum of the corners and never goes up, also when the borders move; and every piece keeps its own driver and car geometry — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite optimum: ok'` → exits 0
- [ ] Unit tests for recording pass: the time at each position agrees with the lap time within 0.05 s at 60 and 20 samples a second; a lap is marked clean, not clean or unknown, and only clean ones enter best laps and optimums; an incident just before the line belongs to the lap that ended; and imported laps and 'use last lap' work as before, whatever the mark — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite cleanlaps: ok'` → exits 0
- [ ] Unit tests for presets pass: each preset gives the right lap; an empty one falls back to session optimum and then to the best lap; without a choice yet the saved lap is shown if there is one, otherwise the best; a new store reads session best, session optimum and all-time optimum back from files for the same session number, and starts the session presets empty for another number or none; another track or car empties them; the team optimum takes only cars like the user's, team best and one teammate's optimum any car; and a best lap file of an older version still loads and gives borders — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite presets: ok'` → exits 0
- [ ] Unit tests for team packets pass: car and incident count arrive as sent, malformed ones are ignored, packets without them stay valid but their laps don't count in the new presets, and the largest packet, with a car name of 64 characters, still fits in 1200 bytes — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite teamlaps: ok'` → exits 0
- [ ] In the real app, with simulated laps that each have a different fastest corner: every own preset can be picked from the window and from a panel's menu, the reference row changes with it, the label names the lap shown, the optimum's time is lower than every single lap's, a faster lap with an incident changes nothing, an empty preset shows its substitute, changes come only at the finish line, picking another preset keeps the saved lap, and choice, session laps and all-time optimum are back after a restart — check: `out=$(tests/sim-pc.sh smoke reference) && printf '%s\n' "$out" | grep -q 'suite reference-presets: ok'` → exits 0
- [ ] In the real app, team best lap, team session optimum and one teammate's optimum can be picked and show laps received through the simulated relay, and a teammate in another car is left out of the team optimum only — check: `out=$(tests/sim-pc.sh smoke reference) && printf '%s\n' "$out" | grep -q 'suite reference-team: ok'` → exits 0
- [ ] Importing a lap saves it and selects the saved lap, also when another preset was chosen — check: `out=$(tests/sim-pc.sh smoke import) && printf '%s\n' "$out" | grep -q 'suite import-presets: ok'` → exits 0
- [ ] The panel menu still does everything else it did — check: `tests/sim-pc.sh smoke menu` → exits 0
- [ ] Lined-up teammates still work with the new packets — check: `tests/sim-pc.sh smoke lineup` → exits 0
- [ ] The page's rules for dropping a metric still agree with the app's — check: `bun test tests/panel-rules.test.js` → exits 0
- [ ] Unit tests for the driver strip pass: every driver keeps one color, the user's is always the same, short names are cut by characters and told apart where possible, and an optimum with corners of three drivers gives the right sections — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite drivers: ok'` → exits 0
- [ ] In the real app, the strip and the box show the driver of each corner while the team optimum is shown, and disappear with any other preset or a substitute; they appear with the first team lap without a click; and the curves and the saved placement stay as they are — check: `tests/sim-pc.sh smoke drivers` → exits 0
- [ ] Gear and the VR panels still work with the driver strip — check: `tests/sim-pc.sh smoke gear vrstacks` → exits 0
- [ ] In a live session no corner that John drives separately is missing or merged with another, and he can follow the curves through each join — judgment call: John drives about 10 laps on a track he knows with session optimum selected, compares the corner borders in the app's log (in % of the lap) with the track, and watches the Reference panel

## Scope Boundaries

### In Scope

- Record the time at each position, and save it with laps — Corner times can't be compared without it
- Split a lap into corners by the full-throttle stretches of the user's best lap — This is the definition John asked for, with the same borders for every lap
- Join the fastest corners into an optimum, and update it at the finish line — The core of the request
- Leave out laps with an incident — A cut corner would otherwise stay in the optimum for good
- Session best, session optimum and all-time optimum — The presets that need only the user's own laps
- One app-wide choice of preset, in the window and in the panel menu, saved in the settings, with the substitute rule and a label that names the lap shown — How presets are used
- Keep the user's session best and session optimum on disk for the current iRacing session — John wants a restart not to lose them
- 'Use my last lap', 'use a teammate's last lap' and import stay, and select the saved lap — They are how the saved-lap preset gets its lap
- Send car and incident count to teammates — Needed to tell clean laps and matching cars
- Team best lap, team session optimum and one teammate's optimum, for any teammate heard in this session — John asked for team presets; they build on the first tier
- A strip and a short name for the driver of each corner, on every panel with the reference while the team optimum is shown — John wants to see whose corner is quickest; it reuses the strip and box of the gear metric

### Out of Scope

- Time lost per corner against the reference — John wants a target to copy, not numbers
- A preset per panel — John chose one choice for the whole app
- Team optimum from mixed cars — The fastest car would win nearly every corner
- Smoothing the speed where two pieces meet — It would show values nobody drove

### Future Considerations

- Team all-time optimum (teammates' corners would have to be saved on each PC)
- Fill the all-time optimum from .ibt files (it needs a way to keep other drivers' files out)

## Decisions Considered and Rejected

- **One preset for the whole app** — rejected: A preset per Reference panel. John's choice; simpler, although two presets can't be seen together
- **A session is one iRacing session (its SubSessionID); without a number, as in offline testing, it ends when iRacing or the app closes** — rejected: Separate practice, qualifying and race, or since the app started. Sessions of one event belong together and a restart shouldn't lose laps
- **Leave out the whole lap after an incident** — rejected: Leave out only that corner. John's choice; stricter and simpler
- **The incident rule also applies to 'my best lap' from now on; the file already there stays** — rejected: Only the new presets. John asked for the simplest of the two: one rule in the recorder
- **Borders come from the user's best lap** — rejected: Where all laps are at full throttle, or iRacing's sectors. One careless lap would merge corners, and sectors are too coarse. Without a best lap yet, laps are compared whole
- **Team optimum only from cars like the user's; team best and one teammate's optimum from any car** — rejected: Any car everywhere. John wants to compare cars, which works with one driver's lap but not with a mix
- **An empty preset shows session optimum, then my best lap** — rejected: A flat panel. There is always something to follow, and the label says what it is
- **An optimum is stored as an ordinary lap with a time at each position** — rejected: Keep every lap and calculate again. It can be improved corner by corner, also with new borders, without a growing store of laps
- **Teammates' laps count whichever iRacing session they are in, from what this PC received in the user's session** — rejected: Only teammates in the same iRacing session. Teammates often practise in separate sessions
- **When the borders move, the optimum keeps its lap and only later laps are compared at the new borders** — rejected: Promise that every corner is always the fastest ever driven (the wording before review). That promise needs every lap to be kept or the borders to be frozen; the total still never goes up
- **The smoke checks look for their own result line and use laps that differ per corner** — rejected: Only running the existing reference case (before review). That case passes today, so it would prove nothing about presets
- **A best lap from an older version gives borders, but doesn't enter the all-time optimum, which starts empty** — rejected: Estimate its corner times from speed. The file has no times, and an estimate could keep a wrong corner for good. At first the all-time optimum can be slower than my best lap
- **Picking a preset no longer deletes the saved lap** — rejected: Today's rule that 'My best lap' deletes it. The saved lap is now one of the presets
- **Build after the gear metric, and use SGL3 for lap files** — rejected: SGL2, and building right after the saved layouts. The gear metric takes SGL2, and this plan reuses its strip and box. All three formats can be read, and an optimum keeps the gear of each corner
- **The driver strip appears by itself on every panel with the reference, while the team optimum is shown** — rejected: A metric of its own in the palette, or only on the first such panel of a stack. John's choice
- **The driver's name is in the box, shortened to three letters** — rejected: In the panel's title, or only inside the strip. John's choice; it works like the gear's number
- **Drivers are not blue and green next to each other** — rejected: The first mockup's colors. John finds those two hard to tell apart

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Corners and optimum laps
  └── Own presets and choosing them  (blocked by Corners and optimum laps)
        └── Team presets  (blocked by Own presets and choosing them)
              └── Whose corner is quickest  (blocked by Team presets)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/reference-presets/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Reference Presets contract (reference-presets) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/reference-presets/contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/reference-presets/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Corners and optimum laps _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-presets/spec-phase-1.md
   ```

2. **Phase 2** — Own presets and choosing them _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-presets/spec-phase-2.md
   ```

3. **Phase 3** — Team presets _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-presets/spec-phase-3.md
   ```

4. **Phase 4** — Whose corner is quickest _(blocked by Team presets)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-presets/spec-phase-4.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
