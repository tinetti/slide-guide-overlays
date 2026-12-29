# AI Coach Contract

**Created**: 2026-12-29
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

After a session, John doesn't know which corners to work on first, or what to do differently there. Working it out means comparing curves for every corner by hand. At Suzuka on 2026-12-28 his best lap was 2:01.063 against a reference of 2:00.023, and three of the ten corners held 0.77 s of the 1.04 s.

The laps to answer it with are also gone after driving. The app keeps only the best, optimum and saved laps, and iRacing's own recording was off. One lap can't tell a habit from a single mistake.

A trial on that lap showed what an LLM can and can't do here. Four fresh runs chose the same three corners, so ranking is arithmetic the app can do. All four also said to brake harder at the chicane, although the speeds were equal until about 60 m before the slowest point and the time went in the late release. So the app has to measure where the speed is lost, and the LLM should only choose from such facts and put them into words.

## Goals

1. With "Record sessions" switched on in Settings, the app records all of the user's own driving, including corners repeated with Active Reset, in one file per session, without iRacing's telemetry recording. A session continues its file after a restart of the app if iRacing gives it a number; otherwise a new file starts. The files stay until their total size passes a limit; the folder and the limit (2 GB by default, 0 = none) are set in the window.
2. One click on "Help me get faster" analyzes the latest session against the reference lap that is chosen now for its track and car, also when iRacing isn't running, and shows the 3 corners with the largest typical loss. The typical loss is the median over all clean passes, and a corner needs at least 3 of them. The cards say which lap was the reference; if the chosen one isn't available, there is an error instead of another lap.
3. Each of the 3 corners shows 1 or 2 changes as short sentences, each with the measured numbers behind it and in how many of the passes it shows. The LLM chooses the changes from the facts that the app measured; every number on the screen comes from the app.
4. The advice names the change that costs the time: for the Suzuka lap, whose facts the app's own code measured, the first change at the chicane is to release the brake sooner, not to brake harder, in 5 of 5 runs.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for session files pass: what is written is read back; samples before and after an Active Reset are all in the file; a file cut off anywhere gives everything before the cut; a new track, car or iRacing session starts a new file; a session with a number continues its file after a restart of the app, and one without starts a new one; driving on pit road and off track is marked; nothing is recorded while the switch is off, which is the default; without a setting the limit is 2 GB; above the limit the oldest files go first, never the one being written and never a file that isn't a session; 0 deletes nothing; and a folder that can't be written gives a reason and doesn't stop the app — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite sessions: ok'` → exits 0
- [ ] Unit tests for the facts pass, with made-up laps whose answer is known: the 3 corners with the largest median loss, in order; one very slow pass doesn't change them; a corner driven cleanly several times with Active Reset in between counts once per clean pass, and only the pass that the reset cuts is left out; passes with an incident or on pit road don't count; a corner with 2 clean passes isn't ranked; fewer than 3 corners with a loss gives fewer; each fact says in how many of the passes it shows; for a late brake release, a missed peak, an early lift, a brake where the reference only lifts, and late throttle, the fact for that cause has the largest speed loss; in a chicane like Suzuka's (lower brake peak, equal speeds until 60 m before the slowest point, then a late release) that is the release and not the peak; and the newest session file is the one analyzed, against the reference that is chosen now — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite coach-facts: ok'` → exits 0
- [ ] Unit tests for request and answer pass: the request holds no name of a driver, no file path and no key; a versioned build ignores the test address for the API; and an answer is refused as a whole in the cases of testdata/coach_answers.json: it isn't the expected JSON, stopped early, names a corner that wasn't sent or a cause that isn't among its facts, has no or more than 2 changes for a corner, or has a digit in a sentence — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite coach-answer: ok'` → exits 0
- [ ] Unit tests for the errors pass, each with its own text for the user: no key, no session, no reference, the chosen reference isn't available, a reference without times by position (import it again), too few clean passes, no connection, a timeout, a refused key, no credit, and an unusable answer — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite coach-errors: ok'` → exits 0
- [ ] From facts to advice, with the real model: 5 of 5 answers for the Suzuka facts pass the app's rules for answers, and the first change for the chicane is the late brake release. The request comes from the same file that the app embeds, and the rules are checked with testdata/coach_answers.json too. The five requests run at the same time; fewer than 5, a missing ANTHROPIC_API_KEY or a failed request is a failure — check: `bun tests/coach-eval.js` → exits 0
- [ ] In the real app with a simulated session and a simulated API: laps are recorded in the case's own folder and are still there after a restart of the app; the button works without iRacing, shows that it is busy and then 3 corners with the changes, the app's numbers, the number of passes and the name of the reference; nothing is sent without a click; one refused key and one unusable answer each show one error and no corners; the key is neither in the page's state nor in the log; and the switch, the folder and the limit can be changed and are saved — check: `tests/sim-pc.sh smoke coach` → exits 0
- [ ] Everything else still works, and the whole smoke run with the new case stays within its limit of 300 s. Phase 3 runs it on the final code and saves the output in x64/ (ignored by git) under a hash of the tested files — check: `bash -c 'f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"; tr -d "\r" < "$f" | awk "/^== TOTAL [0-9]+ s, limit 300 s\$/{n++} /^PASS: smoke /{p++} /^== PASS coach \(/{c++} /^(== )?FAIL/{bad=1} END{exit !(n==1 && p==1 && c==1 && !bad)}"'` → exits 0
- [ ] After one real session, John agrees with the three corners and would act on the changes — judgment call: John imports the reference again if it is from before corner practice, drives a session of at least 5 clean laps with it, clicks the button and judges the three corners and their changes

## Scope Boundaries

### In Scope

- Record the user's own driving, one file per session, with a switch that is off by default — Habits need all passes; the app keeps only a few laps today. Teammates who update don't get files they can't use
- Settings for the folder of the session files and for the space they may use, up to no limit — John keeps them on a large drive
- The ranking by median loss, and the facts per corner: where the speed is lost, and what differs there from the reference — Without where the speed is lost, the trial's advice named the wrong cause. Passes, clean marks and reference times come from Corners.h
- One request to Claude per click, with the user's own API key from Settings — John is the only user for now, and the public installer can't hold a key
- Three cards in the window with corner, loss, changes and numbers, or one error — John's choice; it is read between runs
- A repeatable test with the Suzuka lap against the real model — Shows whether a change to the prompt or the model makes the advice worse

### Out of Scope

- Choosing an older session — John chose the latest only for now; the files are kept, so a list can come later
- An overlay or VR for the advice — John chose the window only
- The ranking without tips when the LLM can't answer — John chose to show only an error
- Teammates using the button — Needs a server that holds the key, or a key for each of them
- Moving existing session files when the folder changes — They can be moved by hand, and moving many GB inside the app needs progress and recovery
- Coaching while driving, and chat — Not asked for; the button is for between runs
- Reading sessions from .ibt files — John chose that the app records by itself

### Future Considerations

- A list of older sessions, and progress in a corner across sessions
- Teammates, through the relay's server
- The advice in the corner list or in VR

## Decisions Considered and Rejected

- **The app ranks the corners and measures the facts; the LLM only chooses among them and words the changes** — rejected: Sending raw samples and letting the LLM find everything. The ranking is arithmetic, and in the trial all four runs, with facts or raw samples, repeated a cause that the data didn't support
- **Rank by the median loss to the reference over all clean passes** — rejected: The best lap's loss, or the distance to the user's own best pass. John's choice; one bad or lucky lap doesn't change it
- **The app records every session itself** — rejected: iRacing's .ibt files, or the best lap only. John's choice; nothing to switch on, and .ibt files reach 292 MB
- **Every session is kept, in a folder and up to a size that John sets** — rejected: Only the latest session, or a fixed limit. John's choice; he has a large drive for them
- **Session files are a log of samples that only grows** — rejected: One lap file per lap, as for the reference laps. Corners repeated with Active Reset aren't laps; about 7 MB per hour is smaller; a crash loses only the last seconds; and corners can be cut again by other rules
- **Always the latest session** — rejected: A list to choose from. John's choice for now
- **Compare with the reference that is chosen now** — rejected: The one that was used while driving. John's choice; all sessions are measured the same way
- **Without an answer from the LLM the button shows only an error** — rejected: Showing the three corners without tips. John's choice
- **John's own API key in Settings, stored and hidden like the team key** — rejected: A server that holds the key, or a key for each teammate. John's choice; no server needed
- **Corners, passes, clean marks and reference times come from Corners.h of the corner practice work: the session file is replayed through its DriveHistory** — rejected: A corner finder and rules for clean passes of its own, or cornerBorders(). John asked for the same corners; two definitions would show different numbers for the same corner
- **Claude Opus 5.6 through one plain HTTPS request with a fixed JSON format** — rejected: A smaller model, or an agent. There is no official C++ SDK, and one click costs an estimated 5 to 10 cents, so price doesn't decide. Requests are kept by Anthropic for 30 days, which is why no names are sent
- **The test case in the repository holds only facts per corner, rounded and without the reference driver's name** — rejected: Committing the two laps. The reference lap is another driver's data. They stay on John's Mac in ~/.local/share/slide-guide/ai-coach, and the app's own code exports the facts from them (critic: a fixture typed by hand would only test the prompt)
- **Recording is off until the user switches it on** — rejected: On for everyone. Critic: teammates who update would get up to 2 GB of files without a use for them. Corner practice decided the same for its new windows
- **The Suzuka case has one pass per corner and says so (1 of 1); the minimum of 3 passes is a parameter that only this export lowers** — rejected: Waiting for a new recorded session, or inventing more passes. Critic: one lap can't give a median. The case tests the step from facts to advice; the median has its own unit tests
- **The instructions and the JSON format are in one file, coach/request.json, that the app embeds and the Mac test reads; accept and refuse cases are shared in testdata** — rejected: A copy of the prompt in the test. Critic: a copy can drift, and the test would stay green while the app's prompt breaks
- **The Mac test takes its key from ANTHROPIC_API_KEY, which John sets before phase 2; it is never printed or stored in the repository** — rejected: Reading the key from the app's settings. Critic: the plan needed a key on the Mac without saying so
- **Most error cases are unit tests, and the smoke case checks two** — rejected: All of them in the real window. Critic: after corner practice about 8 to 22 s of the 300 s limit are left
- **If the chosen reference isn't available, the button says so** — rejected: The app's usual fallback to another lap. Critic: the advice would silently compare with a lap that John didn't choose. Team presets are only in memory, so this happens after each restart

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Record sessions
  └── Corner practice is on main, and the API key is set  (blocked by Record sessions)
        └── Facts and the coach's request  (blocked by Corner practice is on main, and the API key is set)
              └── The button  (blocked by Facts and the coach's request)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/ai-coach/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the AI Coach contract (ai-coach) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/ai-coach/contract.md`. All commits belong on branch ideation/ai-coach — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/ai-coach/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=3/3 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Record sessions _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/ai-coach/spec-phase-1.md
   ```

2. **Phase 2** — Corner practice is on main, and the API key is set _(blocked by Record sessions)_

   ```bash
   # Review: Corner practice is on main, and the API key is set
   ```

3. **Phase 3** — Facts and the coach's request _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/ai-coach/spec-phase-2.md
   ```

4. **Phase 4** — The button _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/ai-coach/spec-phase-3.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
