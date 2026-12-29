# Implementation Spec: AI Coach - Phase 2: Facts and the coach's request

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

`CoachFacts.h/.cpp` turns a session (phase 1) and a reference lap into the three corners with the largest typical loss, and for each into a few facts: what the user does differently, and how much speed is lost exactly there. `Coach.h/.cpp` turns the facts into a request for Claude and checks the answer. All of it is pure code without network, config or iRacing.

The central idea comes from the trial in the interview. Four LLM runs were given peak brake and release point, and all four said to brake harder at Suzuka's chicane. But the speeds were equal until about 60 m before the slowest point; the time went where the user still braked at 46% and the reference at 14%. So each fact has the speed that is lost **over the stretch where the inputs differ**, and a difference that loses no speed isn't a fact.

The LLM gets the facts and returns, for each corner, 1 or 2 of their causes, each with one sentence. It never writes numbers.

**Before starting**: corner practice is merged into this branch (`Corners.h`, `Corners.cpp` exist), and `ANTHROPIC_API_KEY` is set. If either isn't true, stop and say so.

## Rules for this phase

- Work only in the worktree of the branch `ideation/ai-coach`. Read `CLAUDE.md` first.
- Tests first. Match the existing code style.
- Never print, log or store the API key. Never commit a lap or a CSV file, or the name of the reference's driver.
- Each run of `tests/coach-eval.js` costs real money (estimated 25 to 50 cents). Run it when the request changed, not in a loop.
- Windows is only reachable through `tests/sim-pc.sh`, except for the export in component 5.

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
- **The request has no fallback to another model for a refused answer** — rejected: the beta parameter `fallbacks`. A refusal of driving data is unlikely, and it shows as an unusable answer

## Feedback Strategy

**Inner-loop command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite coach'`

**Playground**: made-up laps in the unit tests, where the cause of the loss is known because the test put it there.

**Why this approach**: only made-up laps have a known right answer; the real lap then shows that it holds outside the tests.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `CoachFacts.h`, `CoachFacts.cpp` | Ranking and facts |
| `Coach.h`, `Coach.cpp` | Request and rules for the answer |
| `coach/request.json` | The request without the facts: model, limits, instructions, format. The only copy |
| `testdata/coach_suzuka.json` | Facts of the Suzuka lap, exported by the app's code |
| `testdata/coach_answers.json` | Answers to accept and to refuse, for C++ and JavaScript |
| `tests/coach-eval.js` | Five real requests, and the check of the answers |

### Modified Files

| File Path | Changes |
| --- | --- |
| `app.rc` | Embeds `coach/request.json` |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suites `coach-facts` and `coach-answer`; the option `--coach` |
| `CLAUDE.md` | How the coach works, the export, the real-model test |

## Implementation Details

### 1. Passes and ranking

**Pattern to follow**: `Corners.h` (`findCorners()`, `DriveHistory`), `Corners.cpp` (`CornerBoard`) for the reference's times

```cpp
struct CoachInput
{
    const std::vector<SessionSample>& samples;
    const Lap&  reference;              // with times by position
    CornerRules rules;                  // the user's
    int         leastPasses = 3;        // only the export for the test lowers it
};

struct CoachCorner
{
    int    number;                      // from 1, as in the corner list
    float  pct;                         // where the reference lifts, in % of the lap
    int    turn;                        // as Corner::turn
    float  loss;                        // seconds, median
    int    passes;                      // clean ones
    std::vector<CoachFact> facts;       // most speed lost first
};

struct CoachFacts { std::string error; std::vector<CoachCorner> corners; };     // the 3 with the largest loss
CoachFacts coachFacts( const CoachInput& in );
```

- Corners come from `findCorners( reference, rules )`. Replay the samples through `DriveHistory::add()`; `passes( start, end )` gives times and clean marks. Write no second rule for either.
- `DriveHistory` keeps a limited number of pieces (see its constant). If a session has more, the oldest are lost: that is fine, but log it.
- Loss of a pass = its time minus the reference's time for the corner. The corner's loss is the median (of an even number: the mean of the middle two). Corners with a loss of 0.02 s or less, or with fewer than `leastPasses` clean passes, aren't ranked.
- **Typical pass**: the clean pass whose time is the median (the slower of the middle two). The facts are measured on this real pass, because medians of single samples would mix passes that braked at different places. Find its samples through `Pass::end` and `Pass::time`.
- Errors here: the reference has no times by position; no corner has enough clean passes (say how many are needed). No loss anywhere isn't an error: no corners.

### 2. Facts

Resample the typical pass and the reference by lap bin, in steps of 2 m or less. `gap` = the reference's speed minus the user's. A stretch is a run of bins in which one input differs in one direction; join stretches that are less than 10 m apart, and ignore those under 5 m. Its cost is the growth of `gap` from its start to its end.

| Cause | Stretch |
| --- | --- |
| `late_brake_release` | User's brake over the reference's by more than 5 points, up to where the user releases it, while the reference is past its brake peak |
| `too_much_brake` | The same difference, before the reference's brake peak or around it |
| `brake_instead_of_lift` | User brakes at 5% or more for at least 0.1 s; the reference never does in this corner |
| `low_brake_peak` | User's brake under the reference's by more than 5 points around the reference's peak |
| `early_lift` | User under 95% throttle before the reference lifts |
| `late_throttle` | After the slowest point, user's throttle under the reference's by more than 10 points |

- Only stretches with a growth of at least 2 km/h become facts; at most 4 per corner, the largest first. A cause comes at most once per corner: keep the costlier stretch.
- A corner that is ranked but has no fact keeps an empty list. It is still sent, and the LLM must return it without changes; the card then says that the difference is spread over the corner.

```cpp
struct CoachFact
{
    std::string cause;                  // from the table
    float from, to;                     // metres from the corner's start
    float speedLost;                    // km/h over the stretch
    float you, reference;               // average input over it, in %
    float youEnd, referenceEnd;         // where the input ends (or begins, for throttle), metres
    int   shows;                        // in how many of the clean passes the same cause loses at least 2 km/h
};
```

**Feedback loop**
- **Playground**: a small builder in the tests that drives a lap from a list of throttle and brake events with simple physics (a fixed deceleration per brake %, a fixed acceleration), so that inputs decide the speeds
- **Experiment**: one lap per cause in the table, with the cause expected first; the Suzuka-like chicane (lower peak, equal speeds until 60 m before the slowest point, then a late release), where `low_brake_peak` must not be a fact; one very slow pass among five; Active Reset between three clean repeats; 2 and 3 clean passes; a corner across the line
- **Check command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite coach-facts'`

### 3. Request

`coach/request.json` holds everything but the facts:

- `model`: `claude-opus-5-6`; `max_tokens`: 16000; `output_config.effort`: `medium`; `output_config.format`: a JSON schema. No sampling parameters and no `thinking` field. Look the request up in the current docs before writing it.
- Schema: `corners`, an array of `{ corner: integer, changes: [ { cause: one of the six, text: string } ] }`, `additionalProperties: false`, all required.
- `system`: the coach's instructions. Who reads it (a sim racer between runs), what each fact means, choose 1 or 2 causes per corner that cost the most speed, the costliest first; two causes only if both matter; for a corner without facts return no changes; one sentence each, at most 100 characters, saying what to do with feet or hands and where; no digits, no numbers in words, no causes that aren't in the facts. Plain words, no praise.

```cpp
std::string coachRequest( const std::string& requestJson, const CoachFacts& facts, const std::string& track, const std::string& car );
```

It adds one user message whose text is the facts as JSON. `picojson` writes 2 decimals, which is enough. It must not contain a driver's name, a path or a key; the function doesn't get any.

### 4. Rules for the answer

```cpp
struct CoachChange { std::string cause, text; };
struct CoachAnswer { std::string error; std::vector<std::vector<CoachChange>> changes; };   // by position in facts.corners
CoachAnswer coachAnswer( const std::string& responseBody, const CoachFacts& facts );
```

- `stop_reason` must be `end_turn`; everything else (`max_tokens`, `refusal`, `schema_enforcement_failed`) is an unusable answer. Read the last `text` block.
- Refuse as a whole, as the contract lists: not the expected JSON; a corner that wasn't sent, is missing or comes twice; a cause that isn't among that corner's facts, or twice; no change for a corner with facts, or more than 2; an empty text; a digit in a text. A long sentence isn't refused.
- `testdata/coach_answers.json`: a list of `{ name, facts, response, ok }`, at least one per rule and two that are accepted. The C++ suite `coach-answer` and `tests/coach-eval.js` both run all of them.

### 5. The Suzuka facts

- `telemetry-tests.exe --coach <driver.lap> <reference.csv>` prints the facts as JSON, rounded to 1 decimal (losses to 2) and without names. It reads the lap with `lapRead()`, the CSV with `garage61ReadLap()`, makes the lap's bins into samples of one pass (`Lap::at` has the times), and sets `leastPasses` to 1.
- The files are on the Mac in `~/.local/share/slide-guide/ai-coach` (`driver.lap` and one CSV whose name follows Garage 61's pattern). Copy them with `scp` to a temporary folder on the Sim PC, run the exe that `tests/sim-pc.sh` built, save the output as `testdata/coach_suzuka.json`, and delete the copies.
- Expect: 10 corners with the default rules, the largest losses in 10, 4 and 6 (about 0.33, 0.28 and 0.16 s), and `late_brake_release` as the first fact of corner 10. `brake_instead_of_lift` is expected for corner 4. If it comes out differently, find out why before changing the expectation; the code is more likely wrong than the lap.

### 6. The test against the real model

`tests/coach-eval.js`, run with `bun`, no dependencies:

1. Run `testdata/coach_answers.json` through its rules. Exit 1 on a difference.
2. Exit 1 with a clear message if `ANTHROPIC_API_KEY` is missing.
3. Send five requests at the same time to `https://api.anthropic.com/v1/messages` (headers `x-api-key`, `anthropic-version: 2026-10-21`, `content-type`), each with a timeout of 90 s, built from `coach/request.json` and `testdata/coach_suzuka.json`.
4. Each answer must pass the rules, and the first change of the chicane (corner 10) must have the cause `late_brake_release`.
5. Print the answers, the tokens used and `5 of 5`; exit 1 for fewer. Never print the key or the headers.

If it fails because of the instructions, improve them for all corners. Never mention Suzuka, a chicane or the expected cause there.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite coach-facts: ok` and `suite coach-answer: ok`: the contract's criteria for both, except the choice of the newest session and of the reference, and the test address, which come in phase 3. Leave those out of this phase and say so in the notes |
| `tests/coach-eval.js` | From facts to advice, with the real model |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Facts | The right corner, the wrong cause | A difference without a loss of speed | Bad advice that sounds sure | Cost over the stretch; the chicane test |
| Facts | A cause from one odd pass | The typical pass isn't typical in its inputs | Misleading | `shows` counts it in all passes and is on the card |
| Facts | Noise as a cause | Small speed differences, slipstream | Useless tips | At least 2 km/h; no fact is allowed |
| Reference | No times by position | Imported before corner practice | No loss can be calculated | An error that says to import it again |
| Request | The prompt in the test differs from the app's | Two copies | A green test, bad advice | One file |
| Answer | Invented numbers | The model writes digits | Wrong numbers on the card | Refused; the app writes all numbers |
| Real model | Fails later without a change here | The model changes | The check fails | Intended: it is why the test exists |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite coach-facts: ok' && printf '%s\n' "$out" | grep -q 'suite coach-answer: ok'
bun tests/coach-eval.js
```

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
