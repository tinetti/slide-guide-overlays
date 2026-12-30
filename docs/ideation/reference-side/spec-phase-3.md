# Implementation Spec: Reference Side - Phase 3: Teammates' laps

**Contract**: ./contract.md
**Estimated Effort**: S

## Technical Approach

Teammates' packets get the heading. `peerAccept()` already feeds each peer's `LapRecorder`, so their laps get a path by themselves (phase 1), and the team presets work without more code. The prototype had the right side 100% of the time with 20 samples a second and 15% of them lost.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-reference-side`, never in the main checkout, on the branch `ideation/reference-side`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `e687db7`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments. John asked for the least code complexity.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- Never copy, commit or print the contents of John's recordings. Never change or delete them.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Estimate the position from heading, speed and LapDistPct**: rejected: Read latitude and longitude. iRacing writes them only to .ibt files
- **Store the heading in laps**: rejected: Work it out from the yaw rate in existing laps. In the prototype this was off by up to 3 m typically, with the wrong side up to 43% of the time
- **Continue the path over the line without a correction**: rejected: Treat the reference's start and end as the same spot. They are up to 3 m apart sideways; the prototype had the wrong side in 12% of a Monza case until this was fixed
- **Bar colored by closing in or moving away, with chevrons from the middle (C6c)**: rejected: Lit halves, a small car, leaning lines and arrows, two rows, solid arrows, marks at the bar's end. John's choice from the mockups
- **Chevrons up to 100% of half the panel, at 12 degrees**: rejected: 45% or 80% at 6 degrees. John's choice
- **Chevrons show John's heading**: rejected: The reference's heading. They point into the bar while he closes in and away from it while he moves away
- **Inside the panel at the top**: rejected: Outside, above the panel. Outside it would cover the panel above, and windows and the VR image would have to grow
- **An own size slider**: rejected: Sharing the corner delta's, or a fixed size. John's choice
- **At least 95% correct side**: rejected: 99%. John's choice; stricter would hide the bar more often
- **Old best and saved laps stay; an old optimum starts again from new clean laps**: rejected: Keep optimums that are partly without a path, or keep a second set of laps. John asked for the least code complexity. Critic: the plan had promised that a new lap or import is enough, which isn't true for best laps and optimums
- **Everything is one tier**: rejected: MVP and Full. John chose all presets, and the checks need them; critic: an MVP couldn't have been accepted on its own
- **Accuracy is also measured with a reference sent through packets**: rejected: Only .ibt recordings. Critic: teammates' laps arrive at 20 samples a second with losses. The prototype still had the right side 100% of the time with 15% lost

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests for packets, the smoke case `side` with `FakeRelay`.

**Why this approach**: the only new logic is one optional number in a packet.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `TeamTelemetry.h/.cpp` | `heading` in `inputs`, optional, as `gear` |
| `tests/telemetry_tests.cpp` | Suite `side-packets`; `--side` sends the teammates' cases through packets |
| `tests/smoke.ps1` | `FakeRelay` drives `SidePlan` for a teammate; `side team:` |
| `CLAUDE.md`, `README.md` | The field; teammates need this version |

## Implementation Details

### Packet

`inputs.heading`: `YawNorth` in rad, only while driving and when known. Read it as valid if it is a finite number from -7 to 7. A missing or malformed one is NAN and changes neither `extra` nor the rest of the packet, exactly as a malformed gear. Don't use the names `share` and `got`. The relay passes the body on unchanged and checks only what `verify()` in `relay/src/lib.rs` checks: confirm that it needs no change, and that a packet with the longest name, track and car stays within `TEAM_MAX_DATAGRAM`.

### Older teammates

Their laps have no path. As the team's best, the strip is gray with `"needs the new version"`. A corner of theirs in the team optimum empties the path of that optimum (phase 1), which has the same note.

**Feedback loop**:
- **Playground**: suite `side-packets`.
- **Experiment**: heading 0, -pi, 6.2, missing, text, 1e300, null; the longest packet; a lap received at 20 Hz with gaps gets a path; one packet without heading empties it.
- **Check command**: `tests/sim-pc.sh unit`

### Smoke

`FakeRelay` drives a clean lap of `SidePlan` 2 m to one side, with car and incidents. With `teamBest` as reference the bar is on that side: `side team:`. End with `Assert-Relay`.

### The final run

After the last change of code, run all smoke cases once and save the output for the acceptance check. The hash is over the tested files, so any later change of code needs a new run:

```bash
f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"
mkdir -p x64 && tests/sim-pc.sh smoke all > "$f" 2>&1; tail -3 "$f"
```

## Failure Modes

| Component | Failure | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Packet | Too long | Long names and the new field | Not sent at all | Unit test with the longest one |
| Team lap | One packet without heading | iRacing has no value for a moment | That lap has no path | Gray, the next lap works |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit    # suite side-packets: ok
tests/sim-pc.sh side
tests/sim-pc.sh smoke all
```
