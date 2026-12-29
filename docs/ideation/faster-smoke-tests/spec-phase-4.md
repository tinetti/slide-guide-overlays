# Implementation Spec: Faster Smoke Tests - Phase 4: Use the clock and set the limit

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Uses `Skip-Time` and `Wait-Skipping` from phase 3 in the other cases that wait for laps, filled graphs or expiry, and measures after each. Then a full run over 300 s fails, and three full runs in a row prove the goal of 180 s.

Only waiting changes. Every assertion, tolerance and threshold stays.

**Main changed after this plan was approved.** Where this section and the rest differ, this section counts:

- There are 24 cases. `reference` was rewritten and takes about 94 s, `drivers` is new and takes about 48 s. A full run took 477 s after phase 1, and `lineup` is 33 s faster since phase 3. So 180 s may be out of reach.
- **All listed cases are converted**, also `stacks` and `graphs`, and `drivers` right after `reference`. Go by what each wait is for: waiting for driving (laps, history that fills or scrolls out, expiry) skips time; waiting for the app, its window, a file, the mouse or a drawn frame stays real. Waits that prove that nothing happens stay real unless they are about driving time.
- `reference` drives a lap with an incident on purpose. If `Skip-Time` reports a lap that doesn't count, find out whether it is that one. Allow only that reason, only in that case, never lost laps in general.
- The checks in `reference` and `drivers` that a lap counts between 2.4 and 4.5 s after the line need short skips (0.25 s or less) near the line. Don't widen them.
- **No more cuts.** The section "If they aren't under 180 s" is not carried out: phase 2 showed that cuts save little, and John decides about lost checks. If a full run isn't under 180 s with everything converted, that is a result to report with the time of each case, not a failure of this phase and no reason to weaken a check.
- The limit stays at 300 s if one full run takes at most 270 s. If it takes longer, build the limit anyway, but report it: then the number is John's decision.
- The builder makes one full run and notes its times. The three full runs in a row come after the review and the commit, outside this phase's build.

## Decisions Considered and Rejected

- **Keep every case in the full run** — rejected: separate quick and slow sets.
- **Convert `stacks` and `graphs` last, only if needed** — rejected: convert all at once. They have the shortest waits, and parts of them must stay real.
- **The held-back cuts are the fallback of this phase** — rejected: list them as stretch. The main goal may need them. (Not carried out any more, see above.)
- **This phase saves the output of the three full runs, and the acceptance check reads it** — rejected: the check runs the suite three times. The verifier stops a command after 120 s.
- **The output is named after a hash of the tested files** — rejected: after the commit. The runs come before the phase is committed.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke <the case that was changed>`

**Playground**: the Sim PC, through `tests/sim-pc.sh`.

**Why this approach**: each case can be run and timed alone.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `tests/smoke.ps1` | The cases below use the clock |
| `tests/sim-pc.ps1` | `-LimitSeconds` |
| `tests/sim-pc.sh` | The limit for a full run, and `SMOKE_LIMIT` |
| `CLAUDE.md` | How the smoke tests work now |

## Implementation Details

### Cases, in this order

1. **reference**: the first stretch, `my first complete lap is kept as the best` and `Wait-Stretch` use `Wait-Skipping`. The 1.5 s of sample data in Move & resize: `Skip-Time`. `Get-Laps` reads the folder, which the app writes in the same step, so nothing else is needed.
2. **gear**: the 9 s for a whole panel, 1.5 s and 1.2 s with flat curves: `Skip-Time`. The loop of captures counts skipped time instead of a stopwatch: `Skip-Time 0.3` between two captures, still at most 16 s, at least 3 s, and until all gears and colors were seen. `the marked stretch is in both panels`: `Wait-Skipping`.
3. **share**: after `Waiting for Pauly` is shown, `Skip-Time 10`, then the `Not received` text. Still 9 attempts and over 150 packets. The 1.5 s after the second share: `Skip-Time`. The short waits that prove that nothing is offered stay real.
4. **metrics**: after each `Swing`, `Skip-Time 1.2` so that the values before have scrolled out, then the checks as they are. The 1.5 s with a steady slip: `Skip-Time`. `Get-MovingGraphs` and `Get-MovingRows` stay real.

Then run everything. Only if the total isn't under 170 s (a margin of 10 s):

5. **stacks**: the sleeps that let histories fill, and the teammate who stops. `Get-Rate` stays real: it measures 20 packets a second.
6. **graphs**: the sleeps that let values scroll out or in.

Never use the clock in `menu`: its 3 s prove that the app keeps running while a menu is open.

**Feedback loop**: after each case run it three times in a row, and once with `SMOKE_FORCE_FAIL=1`.

### The limit

- `tests/sim-pc.sh`: a full run is one with every name in `smoke_cases`, whether it was started with `all`, with all names, or by `tests/check.sh`. It gets `-LimitSeconds 300`. `SMOKE_LIMIT` (a whole number above 0, anything else ends with the usage text) sets the limit of any run instead.
- `tests/sim-pc.ps1`: `[int]$LimitSeconds = 0`, 0 = none. With a limit the line is `== TOTAL 170 s, limit 300 s`. If the total is higher, `== OVER LIMIT` with the two numbers follows, and the run fails. The error at the end names the failed cases, the limit, or both. All cases still run.
- Sync, build and the wait for the Sim PC don't count.

**Feedback loop**: `SMOKE_LIMIT=1 tests/sim-pc.sh smoke vrlayer` fails with `== PASS vrlayer` and `== OVER LIMIT`; `SMOKE_LIMIT=100` passes; without it there is no limit; `SMOKE_LIMIT=x` prints the usage text.

### CLAUDE.md

In the part on the smoke tests: the limit and `SMOKE_LIMIT`, `== TOTAL`, the clock (`Clock.h/.cpp`, `SLIDE_GUIDE_TEST_CLOCK`, dev builds only, which clocks stay real), `Skip-Time` and `Wait-Skipping`, and when a wait must stay real. Tell authors of new cases to skip time instead of sleeping. Short, in the style of the file.

### Three full runs

When everything else is finished and reviewed, because any later change of code makes them invalid. From the project folder:

```bash
bash -c '
set -o pipefail
hash=$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16)
out="x64/smoke-full-$hash.txt"
mkdir -p x64 && : > "$out"
tests/sim-pc.sh smoke all | tee -a "$out" &&
tests/sim-pc.sh smoke all | tee -a "$out" &&
tests/check.sh $(tests/sim-pc.sh cases) | tee -a "$out"'
```

If a run fails or takes 180 s or more, find the reason, then do all three again. Never edit the file, and never put together runs of different code. In a shell that stops commands after 10 minutes, start it in the background.

### If they aren't under 180 s

Make these cuts one after the other, measuring after each, and add each to the table of what is lost in the pull request:

1. The front color checks in `metrics` for graphs that the five-metric step checks too (slip, speed, throttle). Background colors stay.
2. The third start in `reference`. Its check of the settings folder stays.
3. The second line-up proof in `lineup`, after pit road. The check of the label stays.
4. The `Not received` step in `share`.

If that isn't enough, stop and report the measured times: the user decides then. Don't raise the 180 s, and don't move cases out of the full run.

## Testing Requirements

- [ ] Each converted case passes three times in a row
- [ ] One full run passes, with its times in the notes (the three in a row come after the commit)
- [ ] The four tries of the limit

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Converted case | Passes without waiting | The state from before is still there | An empty check | Keep the order: change, skip, check; force a failure once |
| Limit | Never applies | Tied to the word `all` | A slow run passes | Compare with `smoke_cases` |
| Limit | Fails on a busy PC | A Windows update runs | A red run without a bug | It says that the limit was the reason |
| Saved runs | Of older code | A change after the runs | A wrong proof | The hash of the tested files |

## Validation Commands

```bash
tests/sim-pc.sh unit
SMOKE_LIMIT=1 tests/sim-pc.sh smoke vrlayer    # must fail, with "== OVER LIMIT"
bash tests/check-test.sh
tests/sim-pc.sh smoke all                      # in the background: it may take longer than 10 minutes with the wait for the PC
```
