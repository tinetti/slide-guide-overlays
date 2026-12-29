# Implementation Spec: AI Coach - Phase 3: The button

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

The button "Help me get faster" starts one job. The main thread first copies everything the job needs: the folder of the sessions, the choice of the reference, the corner rules, the key and the request file. A detached thread then reads the latest session, loads the reference for its track and car, calculates the facts, sends one HTTPS request and checks the answer. `tick()` in the main loop takes the result and puts it in the page's state. This is the pattern of `Updater` and `LapImport`.

It works without iRacing, because track and car come from the session file and the reference from a `LapStore` of its own.

## Rules for this phase

- Work only in the worktree of the branch `ideation/ai-coach`. Read `CLAUDE.md` first.
- Tests first. Match the existing code style.
- The key: never in the page's state, a log line, an error text or a test's output. The smoke case uses a made-up one.
- No automated test in the app calls the real API.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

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

## Feedback Strategy

**Inner-loop command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite coach'`

**Playground**: `ui/panel.html` in a normal browser with sample state for the cards; the smoke case `coach` with a simulated API for the rest.

**Why this approach**: the page can be judged without Windows, and the errors are pure code.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `CoachJob.h`, `CoachJob.cpp` | The job, the HTTPS request, the errors |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Coach.h`, `Coach.cpp` | What phase 3 adds to the pure part: error texts, where to send |
| `ReferenceLap.h`, `ReferenceLap.cpp` | The chosen lap for any track and car, without the session |
| `SessionLog.h`, `SessionLog.cpp` | Write what is still in the queue before the latest session is read |
| `main.cpp` | The commands, `tick()`, the state |
| `ControlPanel.h`, `ControlPanel.cpp` | Load the embedded request file |
| `PanelMessages.h`, `PanelMessages.cpp` | Commands `coach` and `coachKey`, the state, `loggedCommand()` |
| `ui/panel.html` | The button and the cards; the key in Settings |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suite `coach-errors`, and the rest of `coach-facts` and `coach-answer` |
| `tests/smoke.ps1` | `FakeCoachServer`, and the second part of the case `coach` |
| `README.md`, `CLAUDE.md` | How to use the coach, what is sent, the test address |

## Implementation Details

### 1. The reference for a session

**Pattern to follow**: `LapStore::load()`, `choose()` and `reference()` (`ReferenceLap.cpp`)

```cpp
// The lap that the user has chosen (General.reference), for any track and car. Empty track: `why` says why there is none.
Lap laps_chosenFor( const std::string& preset, const std::wstring& folder, const std::string& track, const std::string& car, int session, std::string& why );
```

- Uses a `LapStore` of its own, so any thread can call it. Pass the recorded session number, or the session presets aren't read. Without a choice, the app's own default applies (the saved lap if there is one, otherwise the best).
- If the store would show another lap than the chosen one, that is an error ("Your reference, Team best, isn't available after a restart. Choose another one."), never the other lap.
- If iRacing runs with the same track and car and the chosen lap is one that is only in memory, the main thread copies that lap into the job instead.
- A best lap from this very session is a valid reference; its corners then show no loss.

### 2. The job

**Pattern to follow**: `Update.cpp` (`Job`, `request()`, `tick()`), `LapImport.cpp`

- One at a time: a click while it runs is ignored. Steps for the user: "Reading your session...", "Asking the coach...".
- Ask the session writer to write its queue first (at most 2 s), so the last corner counts.
- POST with WinHTTP to `https://api.anthropic.com/v1/messages`, headers `x-api-key`, `anthropic-version: 2026-10-21`, `content-type: application/json`. Connect timeout 10 s, receive timeout 90 s, answer at most 1 MB, no redirects. `download()` in `Update.cpp` is GET only and drops the body of errors, so write this one beside it; share only what is really the same.
- Status 401 or 403 = refused key; 400 or 402 with "credit" in the error's message = no credit; 429 and 5xx = the service is busy; no connection; timeout. Show texts of our own, and log the status and the API's `error.type`, never the body or headers.
- The key lives in the job only as long as the request takes.
- **Test address**: `SLIDE_GUIDE_TEST_COACH_URL` (may be `http`) counts only in a `dev` build, decided by a pure function with the version and the environment passed in, like `updateSource()`. Anywhere else it would send the user's key to a stranger. `SLIDE_GUIDE_TEST_COACH_TIMEOUT` in ms, the same way.

### 3. Errors

One function gives the text for each case, so the suite `coach-errors` can check that all are there, differ and say what to do:

| Case | Text |
| --- | --- |
| No key | Enter your Anthropic API key in Settings first |
| No session | There is no recorded session yet. Switch on "Record sessions" in Settings and drive. |
| No reference | There is no reference lap for this track and car. Choose or import one. |
| The chosen reference isn't available | as in component 1 |
| Reference without times | This reference lap has no times. Import or save it again. |
| Too few clean passes | Not enough clean laps yet: a corner needs 3 passes without an incident |
| No connection, timeout, busy | The coach can't be reached, The coach took too long, The coach is busy; each with "Try again." |
| Refused key, no credit | Your API key was refused. Check it in Settings., Your Anthropic account has no credit left. |
| Unusable answer | The coach's answer couldn't be used. Try again. |

With an error, no corners show, also not those from before. No loss in any corner isn't an error: "You're as fast as your reference in every corner."

### 4. The key

**Pattern to follow**: `teamKey` (`ui/panel.html`, `PanelMessages.cpp`, `main.cpp`)

- `General.coach_key`, plain text in `config.json` like the team key. Command `{"cmd":"coachKey","key":"..."}`: 20 to 200 printable ASCII characters without spaces, or empty to remove it. The state only says `"coachSetUp":true`.
- `loggedCommand()` hides every command with "coachKey" in it, also malformed ones.
- Settings, group "Coach": a password field "Anthropic API key" that saves on Enter or a button (its format isn't fixed, so don't save while typing), then "Key saved" and "Remove". Below: "Each click sends your corner times, speeds and pedals to Anthropic, never names. Costs a few cents, billed to your key."

### 5. The cards

**Pattern to follow**: `renderImport()` and `importRows()` (`ui/panel.html`)

- In the tab Panels, below the reference lap: the button, its progress, then the result: "Suzuka, 28 Dec, 17 laps, compared with Saved lap 2:00.02", and three cards.
- A card: "1. Corner 10, right, at 90% of the lap", "+0.33 s, typical of 14 clean passes", then each change: the LLM's sentence, and below it in small text the app's numbers, for example "46% brake against 14% there, off the brake 13 m later, costs 11 km/h, in 12 of 14 passes". Direction from `Corner::turn`; none for 0.
- For a corner without facts: "The loss is spread over the whole corner."
- `textContent` only. Rebuild the cards only when the result changes. The result stays until the next click or the app's exit; it isn't saved.
- State: `"coach":{"busy":"","error":"","title":"...","corners":[{"title":"...","loss":"...","changes":[{"text":"...","numbers":"..."}]}]}`. The app makes all texts with numbers.
- Sample state for the browser: a result, and by a query parameter busy and error.
- Changed settings or a new session don't change a result that is shown.

### 6. Smoke, second part of `coach`

- `FakeCoachServer`: a new class beside `FakeUpdateServer`, loopback, one POST at a time, reads the body by Content-Length, keeps headers and body, and answers as it is told: 200 with a given answer, 401.
- Session files for this part are written by the case directly or driven once with `Skip-Time` with `CornerPlan` from corner practice, whichever is faster. At least 3 clean passes of 3 corners, slower than the reference.
- Steps: start without iRacing; no request has arrived; click; busy shows; three cards with the texts from the answer, numbers, passes and the reference's name; the request has the key in its header, and no driver's name in its body; then 401 shows its error and no cards; then an answer with a digit does too. The page's state and the log don't contain the key.
- Everything else is in the unit tests. Budget for the whole case: 300 s minus the total of a full run on `main`, minus 5 s. If it doesn't fit, stop and ask John.
- At the end run all cases on the final code and save the output as the contract's criterion reads it (`x64/smoke-full-<hash>.txt`; take the hash command from there).

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite coach-errors: ok`; in `coach-facts` the newest of two sessions is analyzed and another choice of reference changes the result; in `coach-answer` a versioned build ignores the test address; commands and hidden keys |
| `tests/smoke.ps1` | Case `coach`, both parts |

### Manual Testing

- [ ] John: import the reference again if it is from before corner practice, switch recording on, drive at least 5 clean laps, click, and judge the corners and changes

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Request | The key goes to someone else | A test address in a release, a redirect | Stolen key | Only in `dev`; no redirects; test |
| Job | The app can't exit | The API doesn't answer | Hangs | Detached thread that owns its data |
| Job | Reads the config from the thread | Convenience | Rare crashes | Copy everything first |
| Reference | Advice against another lap | Silent fallback | Wrong advice | Error; the cards name the reference |
| Session | The last corner is missing | Samples still in the queue | Old data | Write the queue first |
| Page | Old cards beside a new error | State not cleared | Confusing | Clear at the click |
| Smoke | Over the 300 s limit | Too many cases in the real window | The whole run fails | Two errors only; budget |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && for s in sessions coach-facts coach-answer coach-errors; do printf '%s\n' "$out" | grep -q "suite $s: ok" || echo "missing: $s"; done
tests/sim-pc.sh smoke coach settings
tests/sim-pc.sh smoke all
bun test tests/panel-rules.test.js
```

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
