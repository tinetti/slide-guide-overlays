# Reference Side Contract

**Created**: 2026-12-30
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

While driving in iRacing, John compares his driving with a reference lap, but nothing shows him where his car is from left to right compared with it. So he can't see that he turned in too early or missed the reference's apex or exit, and correct it in the same corner or on the next lap.

iRacing writes the position on the track only to .ibt files, not to the live data. It does give the exact heading, speed and distance around the lap live. In a prototype on 8 of John's .ibt files from 4 tracks (3 of them with complete laps to compare with), these were enough: adding up both paths, and requiring that both cars are level at the same LapDistPct, gives the sideways distance with a typical error of at most 9 cm.

## Goals

1. A new metric, Reference Side, shows a strip at the top of a panel, now and not as a history: a bar from the middle toward the side the reference is on, full at 3 m; green while John closes in on its line, red while he moves away, orange when about parallel; and white chevrons from the middle that show John's heading compared with the reference's, up to 100% of half the panel at 12 degrees.
2. Whenever the bar shows and John is over 1 m from the reference's line, the side is right at least 95% of the time in every tested recording, and the bar shows for at least 75% of the driving in each. When the position isn't certain, there is no bar. After an Active Reset to a spot driven before, the bar is back at once.
3. It works with every reference preset, for laps driven with this version, imported .ibt files and teammates on this version. A lap without a heading shows a gray strip, and the title says why.
4. A slider in Settings makes the strip 100 to 300% high, on monitors, in VR and in the window's preview.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests in four new suites pass. side-estimate: made-up tracks with known paths, also over the line, after a reset and against a stitched optimum. side-laps: files with and without heading, an old best that stays while a slower lap with heading is driven, an old optimum that starts again. side-strip: bar, colors and chevrons at the limits, the strip's height for the window and for VR, the setting and the page's command. side-packets: a good, missing and malformed heading, and a full packet within 1200 bytes — check: `out=$(tests/sim-pc.sh unit) || exit 1; for t in estimate laps strip packets; do printf '%s\n' "$out" | grep -q "suite side-$t: ok" || exit 1; done` → exits 0
- [ ] On John's real .ibt files on the Sim PC, the app's own code has the right side at least 95% of the time when the bar shows and he is over 1 m away, and shows the bar for at least 75% of the driving, in each of at least 5 pairs (reference and driving from different recordings), 3 stitched optimums and 5 pairs whose reference went through packets at 20 a second with 5% lost. A case with less than 30 s over 1 m away, or a listed recording that is missing, is a failure — check: `out=$(tests/sim-pc.sh side) && printf '%s\n' "$out" | grep -Eq '^PASS: side, ([5-9]|[1-9][0-9]+) pairs, ([3-9]|[1-9][0-9]+) optimums, ([5-9]|[1-9][0-9]+) teammates'` → exits 0
- [ ] In the real app with a simulated session: the strip shows the bar on the right side and in the right color, the chevrons the right way, no bar before the position is known, the bar again right after a reset, a gray strip with the reason for a lap without heading, a teammate's lap as reference, and the size from Settings in the overlay and in the window's preview — check: `out=$(tests/sim-pc.sh smoke side) || exit 1; for t in left right color heading unknown reset noheading team size preview; do printf '%s\n' "$out" | grep -q "ok: side $t:" || exit 1; done` → exits 0
- [ ] The page's rules for metrics match the app's, with cases for the new metric: allowed for the user, refused for anyone else — check: `grep -q '"drop":{"graph":"referenceSide","who":"me".*"result":"Done"' testdata/metric_drops.json && grep -q '"drop":{"graph":"referenceSide","who":"reference".*"result":"Invalid"' testdata/metric_drops.json && bun test tests/panel-rules.test.js` → exits 0
- [ ] Everything else still works: all smoke cases pass within the limit of 300 s. The run on the final code is saved in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; LC_ALL=C tr -d "\r" < "$f" | LC_ALL=C awk -v want="$(tests/sim-pc.sh cases | wc -l)" "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS [a-z]+ \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==want+0 && !bad)}"'` → exits 0
- [ ] John can read side and heading at a glance while driving, on the monitor and in VR, and the bar agrees with what he sees on the track — judgment call: John drives a few laps with a new reference lap, and once stays on purpose left and right of its line, at 100% and 300% size in the headset

## Scope Boundaries

### In Scope

- Position estimate from live heading, speed and LapDistPct, with a measure of how certain it is — The core; iRacing has no live position
- Laps with the heading, and the driven path relative to a common start, per position on the track; .ibt imports and a new lap file version; older files stay readable — Yaw rate alone was off by up to 3 m. The path is kept because parts of an optimum come from laps that were aligned to each other, which the heading alone can't give back
- Metric Reference Side, only for the user, with bar and chevrons at the top of the panel, on monitors and in VR — John's request and his choice of mockup C6c
- Another mode of telemetry-tests.exe that measures the accuracy on real .ibt files, run by tests/sim-pc.sh side — The only proof against true positions
- Optimum laps: laps are aligned to each other before parts are joined — John chose all presets; otherwise the bar jumps at each join
- Teammates' laps: packets with the heading — John's choice
- The bar back at once after an Active Reset, from the user's own path — The normal wait is typically 18 to 29 s; 19 of 22 jumps in the recordings matched a point driven before
- Size slider in Settings, 100 to 300% — John's choice
- Unit tests, a new smoke case, CLAUDE.md and README.md — Repo rules

### Out of Scope

- Distance to the track's edges — Not asked for, and iRacing gives no edges
- A history that scrolls — John wants to correct his line live
- Compared with a teammate's current driving, or shown for a teammate — Only the reference lap was asked for
- The strip with laps from before this version, and with Garage 61 files — They have no heading that the app can use. An old best lap stays the reference, with a gray strip, until John beats it; an old saved lap until he saves or imports a new one
- A strip outside the panel — John chose the top edge inside

### Future Considerations

- Garage 61 files, if they turn out to have a heading or position (not checked)

## Decisions Considered and Rejected

- **Estimate the position from heading, speed and LapDistPct** — rejected: Read latitude and longitude. iRacing writes them only to .ibt files
- **Store the heading in laps** — rejected: Work it out from the yaw rate in existing laps. In the prototype this was off by up to 3 m typically, with the wrong side up to 43% of the time
- **Continue the path over the line without a correction** — rejected: Treat the reference's start and end as the same spot. They are up to 3 m apart sideways; the prototype had the wrong side in 12% of a Monza case until this was fixed
- **Bar colored by closing in or moving away, with chevrons from the middle (C6c)** — rejected: Lit halves, a small car, leaning lines and arrows, two rows, solid arrows, marks at the bar's end. John's choice from the mockups
- **Chevrons up to 100% of half the panel, at 12 degrees** — rejected: 45% or 80% at 6 degrees. John's choice
- **Chevrons show John's heading** — rejected: The reference's heading. They point into the bar while he closes in and away from it while he moves away
- **Inside the panel at the top** — rejected: Outside, above the panel. Outside it would cover the panel above, and windows and the VR image would have to grow
- **An own size slider** — rejected: Sharing the corner delta's, or a fixed size. John's choice
- **At least 95% correct side** — rejected: 99%. John's choice; stricter would hide the bar more often
- **Old best and saved laps stay; an old optimum starts again from new clean laps** — rejected: Keep optimums that are partly without a path, or keep a second set of laps. John asked for the least code complexity. Critic: the plan had promised that a new lap or import is enough, which isn't true for best laps and optimums
- **Everything is one tier** — rejected: MVP and Full. John chose all presets, and the checks need them; critic: an MVP couldn't have been accepted on its own
- **Accuracy is also measured with a reference sent through packets** — rejected: Only .ibt recordings. Critic: teammates' laps arrive at 20 samples a second with losses. The prototype still had the right side 100% of the time with 15% lost

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Position estimate and laps with heading
  └── The strip  (blocked by Position estimate and laps with heading)
        └── Teammates' laps  (blocked by The strip)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/reference-side/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Reference Side contract (reference-side) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/reference-side/contract.md`. All commits belong on branch ideation/reference-side — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/reference-side/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=3/3 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Position estimate and laps with heading _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-side/spec-phase-1.md
   ```

2. **Phase 2** — The strip _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-side/spec-phase-2.md
   ```

3. **Phase 3** — Teammates' laps _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/reference-side/spec-phase-3.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
