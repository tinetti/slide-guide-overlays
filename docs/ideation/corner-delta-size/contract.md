# Corner Delta Size Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

While driving in iRacing, John reads the corner delta strip at the top of a panel, but it is too low and its text too small to read at a glance. It is 14% of the panel's height and never more than 20 pixels, so making the panel higher stops helping at about 143 pixels, and there is no setting for it.

## Goals

1. A slider in Settings makes the corner delta strip 100 to 300% as high as today, on monitors, in VR and in the window's preview, at once and saved for this PC. At 100%, the default, everything looks as it does today.
2. The text in the strip grows with it. In a corner that is too narrow for it the text gets smaller, but not smaller than at 100%, before the time is left out as today. So no corner shows less than it does today.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests in a new suite pass: the strip's height at 100, 200 and 300% in low, usual and high rows, equal to today's at 100% and never more than half of a row that can be saved; the size of the text when it fits, when it has to shrink, and when even today's size doesn't fit; the limits of a setting edited by hand; and the page's command with good and bad values — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-size: ok'` → exits 0
- [ ] In the real app with a simulated session: moving the slider to 300% is saved, makes the strip three times as high with higher text, and the curves start right below it; the gear strip keeps its height; the strip in the window's preview gets higher too; and 100% brings back today's strip — check: `out=$(tests/sim-pc.sh smoke corners) || exit 1; for t in saved strip text gears preview back; do printf '%s\n' "$out" | grep -q "ok: corner size $t:" || exit 1; done` → exits 0
- [ ] Everything else still works: all 25 smoke cases pass, and the whole smoke run stays within its limit of 300 s. The run on the final code is saved in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; LC_ALL=C tr -d "\r" < "$f" | LC_ALL=C awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS [a-z]+ \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==25 && !bad)}"'` → exits 0
- [ ] John can read the strip at a glance while driving, on the monitor and in the VR headset, and the changing text size of the current corner doesn't distract — judgment call: John drives a few laps with a reference lap at the size he likes, on the monitor and in VR

## Scope Boundaries

### In Scope

- Setting General.corner_delta_size, 100 to 300%, default 100%, with a slider and a number field in Settings — John's request; the same form as the opacities
- The strip's height follows it, on monitors and in VR — John's request; the 14% of the row and the 20 pixels scale, the smallest height of 4 pixels doesn't
- Text that grows with the strip and shrinks in narrow corners, not below today's size — John's request and his choice
- The preview of the panels in the window shows the strip at that size — The preview already follows the gear mismatch and the slip angle settings, and shows the effect without driving
- Unit tests, the corners smoke case, CLAUDE.md and README.md — Repo rules

### Out of Scope

- A strip lower than today's — John asked for a taller one, and below 9 pixels the strip has no text
- Size of the gear and driver strips — Not asked for
- Corner list and corner marker — Their windows can already be resized
- Separate sizes for monitors and VR — John chose one slider
- A size per panel or in layouts — The other settings for the look of panels are for the whole PC
- A hotkey — Not asked for

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Text shrinks in a corner that is too narrow, but not below its size at 100%** — rejected: One text size everywhere, leaving out the time where it doesn't fit. John's choice; a higher strip would show fewer times
- **One slider for monitors and VR** — rejected: Two, like the text size and the zoom. John's choice
- **Percent of today's height, 100% by default** — rejected: Percent of the panel's height, or pixels. Nobody's panels change with the update, and pixels would mean different sizes on monitors and in VR
- **The slider starts at 100%** — rejected: 50 to 300%, as first planned. Critics: at 50% the strip of a usual panel is under 9 pixels, where all of its text disappears
- **Only the 14% of the row and the 20 pixels scale, not the smallest height of 4 pixels** — rejected: Scaling the finished height, with an extra limit of half the row. Critic: the limit was only needed because the smallest height grew too

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Size of the corner delta strip
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/corner-delta-size/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Corner Delta Size contract (corner-delta-size) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/corner-delta-size/contract.md`. All commits belong on branch feat/corner-delta-size — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/corner-delta-size/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Size of the corner delta strip

   ```bash
   /ideation:execute-spec docs/ideation/corner-delta-size/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
