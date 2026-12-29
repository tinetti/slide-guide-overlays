# Faster Smoke Tests Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

A full smoke run on the Sim PC takes about 413 s (sum of the median of the last five recorded passes of each of the 23 cases). All sessions share that one PC and its desktop, so each run also holds up the others.

The unit tests are not the cause: the whole unit command, with sync and build, has finished in 3 s. The time goes to simulated 8-second laps, graphs that fill in real time, fixed sleeps, real mouse actions, about 50 app starts and a new connection for every page call.

Estimated savings, from reading the code and old logs and not measured: test script 75-110 s, virtual clock 100-130 s, removed duplicate steps about 25-35 s. They overlap, so under 180 s is likely but not certain.

## Goals

1. The full smoke run (all 23 cases, without sync, build and waiting for the Sim PC) takes under 180 s, down from about 413 s
2. A full smoke run that takes over 300 s fails, however it was started, so that it can't slowly become that long again
3. The run stays trustworthy: every case is still in the full run, and the rules for laps, gaps and expiry keep their real thresholds

## Success Criteria

- [ ] Three full smoke runs in a row pass, each under 180 s and with the 300 s limit on, one of them started with tests/check.sh. Phase 4 runs them and saves their output in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; tr -d "\r" < "$f" | awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++; if (\$3+0 >= 180) bad=1} /^PASS: smoke /{p++} /^(== )?FAIL/{bad=1} END{exit !(n==3 && p==3 && !bad)}"'` → exits 0
- [ ] Each of those runs passed all of today's 23 cases — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; for c in toggles status window settings move palette stacks graphs gear metrics lineup menu choices reference vrlayer vrstacks zoom layouts layoutfile share import update updateinstall; do test "$(grep -c "^== PASS $c (" "$f")" = 3 || exit 1; done'` → exits 0
- [ ] A run over its limit fails and says so, although its cases passed — check: `bash -c 'out=$(SMOKE_LIMIT=1 tests/sim-pc.sh smoke vrlayer 2>&1) && exit 1; grep -q "^== PASS vrlayer" <<<"$out" && grep -q "^== OVER LIMIT" <<<"$out"'` → exits 0
- [ ] A failed assertion in a case that uses the clock is still reported — check: `bash -c 'out=$(SMOKE_FORCE_FAIL=1 tests/sim-pc.sh smoke lineup 2>&1) && exit 1; grep -q "^== FAIL lineup" <<<"$out" && grep -qF "(forced to fail)" <<<"$out"'` → exits 0
- [ ] New unit tests pass: only a dev build accepts the test clock, and without it the clock is plain real time — check: `bash -c 'out=$(tests/sim-pc.sh unit) && grep -q "suite test-clock: ok" <<<"$out"'` → exits 0
- [ ] The lap gap, lap speed and share expiry thresholds are unchanged — check: `grep -qF 'dt <= 0.25 && step / dt <= 0.15' LapTrace.h && grep -q 'SHARE_SECONDS *= 10;' LayoutShare.h` → exits 0
- [ ] Every removed step is listed in the PR with what still covers it, or with the coverage that is lost — judgment call: John reads the table of removed steps in the pull request

## Scope Boundaries

### In Scope

- Print the total time of a smoke run as '== TOTAL 170 s', also when a case failed — Every later step is measured with it
- Faster test script: one lasting page connection that reconnects after a restart, shorter mouse and polling waits, C# compiled once and kept under x64/ until its source changes, faster pixel reading — Estimated 75-110 s, without changing what is tested; a part that measures as saving almost nothing is dropped
- Remove duplicate steps: about half of the palette drags (one stays for each kind of drop target), repeated menu combinations, two app starts and most graph changes in choices, the last restart in metrics and in stacks — Estimated 25-35 s; the phase 2 spec names each step, what covers it and what is lost
- Virtual clock for dev builds: real time plus an offset that a test advances in steps of 1/60 s. In each step the simulated iRacing and relay send their data and the app processes and confirms it, without drawing — Estimated 100-130 s; the lap, gap and expiry rules see normal driving
- Use the clock in lineup, reference, gear, share and metrics, then in stacks and graphs if the run isn't under 180 s yet — These wait for laps, filled graphs or expiry; stacks and graphs have the shortest waits
- Limit of 300 s for every run with all cases, also through tests/check.sh; SMOKE_LIMIT sets a limit for any run — Keeps the run under 5 minutes; the variable is how the check itself is tested
- If three runs still aren't under 180 s: make the held-back cuts (color checks in metrics that graphs can do, third start in reference, second line-up proof, expiry in share), then measure again. If that isn't enough, John decides — Without it the main goal would have no planned way forward
- Update CLAUDE.md — It describes the smoke tests, the test variables and how to write a case

### Out of Scope

- Deleting unit tests — They take under 3 s together and cover damaged files, forged updates and bad packets
- Running smoke cases at the same time — One desktop and mouse, one iRacing shared memory and a single-instance app
- One app or PowerShell process for all cases — A failed case would affect the next ones, for an estimated 8-20 s
- The VR layer, installer and Defender checks — They aren't part of the smoke run

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Cut time from the smoke tests** — rejected: Delete unit tests that happy path smoke tests cover. All unit tests take under 3 s of a run of about 7 minutes
- **Build the virtual clock for sure** — rejected: Build it only if cuts and a faster script aren't enough. John's choice; the estimates later showed that the script and cuts alone miss 180 s
- **A clock that tests advance in steps of 1/60 s** — rejected: Run everything 10 times faster. At 10x the gaps between samples break the lap rules, a short stall drops a lap, and gear changes get too few samples
- **Cut only steps that the clock can't make cheap** — rejected: Make all proposed cuts now. The line-up and share expiry checks in the real window become cheap with the clock
- **Keep every case in the full run** — rejected: Separate quick and slow sets. The everyday run would no longer cover everything
- **Convert metrics to the clock and hold back its color cut** — rejected: Remove the metrics color checks first. Critic: graphs doesn't check background colors, and those waits are ones the clock makes cheap
- **Phase 4 saves the output of the three full runs, and the acceptance check reads it** — rejected: The check runs the full suite three times. Critic: the verifier stops a command after 120 s, so that check could never pass
- **The new clock tests print their own suite line, which the check looks for** — rejected: Only check that the unit tests pass. Critic: that would pass even if the new tests were never written
- **The held-back cuts are the planned fallback in phase 4** — rejected: List them as stretch. Critic: no phase owned them, although the main goal may need them
- **Saved runs are named after a hash of the tested files** — rejected: After the commit. The runs come before the phase is committed, so its commit isn't known yet

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Faster test script
  └── Remove duplicate steps  (blocked by Faster test script)
        └── Virtual clock  (blocked by Remove duplicate steps)
              └── Use the clock and set the limit  (blocked by Virtual clock)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/faster-smoke-tests/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Faster Smoke Tests contract (faster-smoke-tests) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/faster-smoke-tests/contract.md`. All commits belong on branch ideation/faster-smoke-tests — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/faster-smoke-tests/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Faster test script _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/faster-smoke-tests/spec-phase-1.md
   ```

2. **Phase 2** — Remove duplicate steps _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/faster-smoke-tests/spec-phase-2.md
   ```

3. **Phase 3** — Virtual clock _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/faster-smoke-tests/spec-phase-3.md
   ```

4. **Phase 4** — Use the clock and set the limit _(blocked by Virtual clock)_

   ```bash
   /ideation:execute-spec docs/ideation/faster-smoke-tests/spec-phase-4.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
