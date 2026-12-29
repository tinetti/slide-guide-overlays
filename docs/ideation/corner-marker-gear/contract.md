# Corner Marker Gear Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

In iRacing, John's corner marker flashes the number of the upcoming corner three times before the reference lap lifts, large on the side the corner turns to and smaller on the other. At that moment he needs to know which gear to take, and the marker doesn't say. Between flashes it is empty, so for most of the lap he can't see which corner he is at.

## Goals

1. While the user drives on track with a reference lap that has corners, a small corner number always shows at the top of both sides of the marker: green on the side the corner turns to, gray on the other.
2. The number changes to the next corner at twice the distance 'Corner starts before the lift' before that corner's lift (60 m by default), but not before the full-throttle straight that leads to it begins, or at the corner's first flash if that comes earlier.
3. The three flashes show the lowest forward gear that the reference uses in the corner, large and white below the number, only on the side the corner turns to. When an optimum that is the reference improves, its gears are used at once.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests in a new suite pass: the lowest gear of a corner, also across the line, with neutral, reverse and unknown gears left out, and '-' as the text if the reference has none; an optimum that improves while it is the reference updates the gears and places; the corner whose number shows, at the 2x distance, with a distance of 0, across the line, not before the corner's own straight, and with a first flash that comes earlier; the colors and the flashing side for left, right and no direction; and the room for the number and the gear in square, flat and tiny windows — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite marker-gear: ok'` → exits 0
- [ ] In the real app with a simulated session whose reference has other gears at the lift than its lowest in each corner: the small number shows on both sides between flashes, green on the turn's side and gray on the other; it changes at 2x the distance, also after that setting changed; the reference's lowest gear flashes only on the turn's side, for a left and a right corner; nothing shows without a reference or on pit road; Move & resize without driving shows a made-up number and gear; and flash places, bell, switches, moving and VR slots work as before — check: `for t in 'marker colors:' 'marker change:' 'marker gear:' 'marker side:' 'marker hidden:' 'marker sample:'; do grep -q "$t" tests/smoke.ps1 || exit 1; done; tests/sim-pc.sh smoke corners` → exits 0
- [ ] Everything else still works, and the whole smoke run stays within its limit of 300 s. The run on the final code is saved in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; LC_ALL=C tr -d "\r" < "$f" | LC_ALL=C awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS corners \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==1 && !bad)}"'` → exits 0
- [ ] On track, John reads the gear without looking away from the road, and the small number doesn't distract, on the monitor and in the VR headset — judgment call: John drives a few laps with a reference lap, on the monitor and in VR

## Scope Boundaries

### In Scope

- Corner number that always shows, small, on both sides, green or gray — John's request, and his choice of colors
- The number changes at 2x the corner's start distance, not before its straight, or at an earlier first flash — John's choice; the straight limits today's corner start the same way, and the flash rule keeps a gear from flashing under the wrong number
- The reference's lowest gear flashes on the turn's side only — John's request
- '-' flashes if the reference has no gear; without a direction both sides flash and both numbers are gray — Laps saved by old versions and some imports have no gear, and a corner number there could be taken for a gear
- Made-up number and gear in Move & resize, unit tests, the corners smoke case, CLAUDE.md and README.md — The marker must be visible to be placed, and the docs describe today's look

### Out of Scope

- A switch back to the flashing corner number — John said 'instead of'; one look is less to maintain
- New settings for size, colors or the distance — The distance follows the existing corner setting, and the windows can be resized
- When and how often it flashes, the bell, and the VR layer — Not part of the request
- Warning if the user is in another gear than the reference — Not asked for

### Future Considerations

- None.

## Decisions Considered and Rejected

- **The gear is the lowest one the reference uses in the corner** — rejected: The gear at its slowest point, or after the first downshifts. John's choice. A short or mistaken downshift in the reference counts too
- **The small number shows on both sides, green where the corner turns to and gray on the other** — rejected: Only on the turn's side. John's choice; nothing jumps, and the color gives the direction before the flashes
- **The number changes at 2x the corner's start distance before the lift** — rejected: At the exit of the corner before, at the corner list's own border, or right after the last flash. John's choice
- **If the first flash comes before that place, the number changes with it** — rejected: Always at 2x the distance. At very high speed or with long times between flashes, a gear would flash under the number of the corner before
- **An unknown gear flashes as '-'** — rejected: Flashing the corner number, or nothing. A corner number could be taken for a gear, and the moment to lift is still useful
- **Gears and places are calculated again whenever the reference's time changes** — rejected: Only when another lap is the reference, like the corners. Critic: an optimum improves in place, so the marker would keep flashing an old gear
- **The simulated laps get gears that change within each corner** — rejected: Keeping the simulator's constant gear 3. Critic: any gear in the corner would pass as the lowest

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Corner number and gear in the marker
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/corner-marker-gear/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Corner Marker Gear contract (corner-marker-gear) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/corner-marker-gear/contract.md`. All commits belong on branch ideation/corner-marker-gear — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/corner-marker-gear/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Corner number and gear in the marker

   ```bash
   /ideation:execute-spec docs/ideation/corner-marker-gear/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
