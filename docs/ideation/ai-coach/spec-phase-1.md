# Implementation Spec: AI Coach - Phase 1: Record sessions

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

The app writes the user's own driving to one file per session: a log of fixed-size samples that only grows. A new module `SessionLog.h/.cpp` has the format, the choice of the file, the deletion above the limit (all testable without iRacing and config), and a small runtime part, `sessions_tick()`, called in the main loop right after `laps_tick()` (`main.cpp`).

The folder can be on a slow, sleeping or missing drive, so the main loop never touches it. It puts samples in a queue, and one writer thread does everything with files: create, append, measure, delete. Unlike the app's detached jobs, this thread is told to finish at exit and gets at most 2 seconds.

Nothing reads sessions for the user yet; the reader is written and tested here because the file format needs it. Recording is off by default.

## Rules for this phase

- Work only in the worktree of the branch `ideation/ai-coach`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first. Match the existing code style. No abstractions for one use.
- Windows is only reachable through `tests/sim-pc.sh`; never build or start anything else on that PC.
- Update `CLAUDE.md` where this phase changes what it describes, including the list of smoke cases.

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

**Inner-loop command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite sessions'`

**Playground**: the unit tests for format, choice of file and limit; `ui/panel.html` in a normal browser for the settings; the smoke case `coach` for the real app.

**Why this approach**: nearly all rules are pure code on files in a temporary folder.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `SessionLog.h` | Format, reader, choice of file, limit, `sessions_*` |
| `SessionLog.cpp` | Their implementation and the writer thread |

### Modified Files

| File Path | Changes |
| --- | --- |
| `main.cpp` | `sessions_tick()` after `laps_tick()`, shutdown, the commands, the state |
| `ControlPanel.h`, `ControlPanel.cpp` | A folder picker: a new `PickFor`, `FOS_PICKFOLDERS` in `chooseFile()` |
| `PanelMessages.h`, `PanelMessages.cpp` | Commands and state for the switch, the folder and the limit |
| `ui/panel.html` | Group "Sessions" in Settings |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suite `sessions` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | A session folder of its own for every simulated case, and the new case `coach` |
| `CLAUDE.md` | Sessions, the settings, the new case |

## Implementation Details

### 1. File format

**Pattern to follow**: `ReferenceLap.cpp` (`parseLap()`: magic, bounds checks, nothing trusted)

```cpp
struct SessionInfo
{
    std::string track, car;             // as in laps: WeekendInfo:TrackName and CarPath
    std::string trackName, carName;     // display names, for the user
    int         session = 0;            // SubSessionID; 0 = none
    int64_t     started = 0;            // UTC, seconds
    SlipGeom    geom;
};

struct SessionSample
{
    double  t;                          // SessionTime
    LapPos  pos;                        // track and car from the info
    RowData row;                        // without delta
    int     sessionNum;                 // practice, qualifying, race
};
```

- File: "SGS1", the info, then records of a fixed 28 bytes: time in ms (4), pct as float (4), incidents (2, -1 = unknown), vx, vy, yaw rate, steering, throttle, brake, lat, lon as scaled 16-bit integers (16), gear (1), and one byte with pit road, `extra` and the session number. That is about 6 MB per hour. Clamp when scaling; a test shows that a value read back is within half a step.
- Name: `<yyyy-MM-dd_HH-mm-ss>__<track>__<car>.sgsession`, with the characters of `lapFileStem()`. What counts is the header, not the name.
- `sessionRead( path, SessionInfo&, std::vector<SessionSample>& )`: a last record that is cut off is ignored; a damaged header is an error. SessionTime starts again in the next part of a session (`sessionNum`) and after a restart, so the reader adds an offset that keeps `t` increasing with a jump of at least 10 s. `DriveHistory::add()` in phase 2 sees such a jump as a break.
- Only write samples of the car on track (`localRowData()` true); pit road is marked. A gap in time is enough to show everything else.

**Feedback loop**
- **Playground**: suite `sessions` with a temporary folder
- **Experiment**: 0, 1 and 10,000 samples; the file cut at every byte of the header and of the last two records; extreme values; an Active Reset (pct jumps back, time goes on) with all samples before and after it; time that starts again
- **Check command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite sessions'`

### 2. Which file, and the limit

```cpp
// The file to continue, or empty for a new one: the newest with the same session number, track and car. Never for number 0.
std::wstring sessionToContinue( const std::wstring& folder, const SessionInfo& info );
// Deletes the oldest session files until the rest fits. maxGb 0 = no limit. Never `current`, never a file without our header.
int64_t      sessionsTrim( const std::wstring& folder, int maxGb, const std::wstring& current );   // returns the bytes left
std::wstring sessionsLatest( const std::wstring& folder );      // by the time of the last write, with the header checked
```

- Before a file is continued, cut a partial last record off, or everything after it is unreadable.
- A new file also starts when track or car changes, or iRacing's session number does. For number 0: at the first sample after the app starts or iRacing connects.
- Trim when a file is opened and each time it has grown by 50 MB.
- Only files directly in the folder, with our extension and our header, are counted and deleted. The user can pick a folder with other files in it.

**Feedback loop**
- **Playground**: the same suite, with small files and a limit passed in bytes to the inner function
- **Experiment**: limit 0; exactly at the limit; one file over it that is the current one; a foreign `.sgsession` file; a folder that doesn't exist, and a path that is a file
- **Check command**: as above

### 3. Runtime and writer thread

**Pattern to follow**: `laps_tick()` (`ReferenceLap.cpp`) for the inputs, `LapImport.cpp` for a job that owns its data

- `sessions_tick( status )`: returns at once when the switch is off. Reads the config only when it changed. Takes `localRowData()`, `team_myLapPos()` and `ir_SessionTime` as `laps_tick()` does, skips a sample with the time of the one before, and puts it in the queue under a mutex.
- The thread wakes once a second and writes what is there. If the folder can't be written, it keeps trying every 10 s, holds at most 5 minutes of samples, drops the oldest after that, and gives a reason such as "The folder for sessions can't be written". The app never writes to another folder instead.
- It never writes to the config, `ir_session` or the window: it gets a copy of the folder, the limit and the info with the samples.
- `sessions_shutdown()`: write the rest, wait at most 2 s, then leave the thread. Turning the switch off or changing the folder closes the file. Existing files aren't moved.
- Log one line when a file is opened, with its name but not the folder, and one for a new error.

### 4. Settings

- Config in `General`: `record_sessions` (false), `sessions_folder` (empty = `%LOCALAPPDATA%\SlideGuideOverlays\sessions`), `sessions_max_gb` (2; 0 to 10000, anything else counts as 2). Read them with a check of the type, as `ReferenceLap.cpp` does for the reference.
- Commands: `recordSessions` (`"on"`), `sessionsMaxGb` (`"value"`), `pickSessionsFolder` (opens the picker), `sessionsFolderDefault`. The picked folder comes back through `panel_pickedFile()`; `main.cpp` has a branch there that imports everything but layouts as a lap, so add the new `PickFor` before it. Keep `FOS_NOCHANGEDIR`.
- State: `"sessions":{"on":false,"folder":"D:\\Sessions","maxGb":2,"usedMb":153,"error":""}`. Build it from values that the thread published, never by reading the disk.
- Page, in Settings: a switch "Record sessions", the folder with "Change..." and "Use default", a select "Space for sessions" with 2, 5, 10, 20, 50, 100, 500 GB, 1 TB and "No limit", then "153 MB used" or the error. Another number from `config.json` gets an entry of its own. Below the switch: "Saves your own driving, about 6 MB per hour."

### 5. Smoke

- Every case with `FakeSim` needs `sessions_folder` in a scratch folder, best through the string that already holds the laps folder (`$LapsSetting`, `smoke.ps1`), and the real sessions folder must be the same before and after a run.
- Case `coach`, first part: switch recording on in the page, drive part of a lap with `Skip-Time`, see a file with samples; restart the app and see that it is still there and continued (the session has a number); change the limit and the folder, and find both in `config.json`. Drive the folder dialog as the `layoutfile` case drives its dialogs.
- Register it in the `ValidateSet` and the `switch` of `smoke.ps1`, and in `smoke_cases` of `tests/sim-pc.sh`.
- The case has little time: a full run has a limit of 300 s. Print how long it took.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `sessions`: all of the second success criterion in the contract, printed as `suite sessions: ok` like the others and only if all of it passed; commands with wrong types and values are refused |
| `tests/smoke.ps1` | Case `coach`, the part for recording |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Limit | Deletes something of the user's | A folder with other files | Lost data | Extension and header must match; only directly in the folder; test |
| Limit | Deletes John's real sessions | A smoke case without a folder of its own | Lost data | Shared config string, and a check before and after |
| Writer | Overlays stall | Sleeping or slow drive | Stutter while driving | All file work on the thread |
| Writer | Drive is gone | Unplugged, network drive | Lost samples | 5 minutes in memory, error in the window |
| Format | Everything after a crash is unreadable | Partial record in the middle | Half a session lost | Cut it off before continuing |
| Runtime | Two sessions in one file | Number 0 in offline testing | Wrong analysis later | A new file for each app start or connection |
| Exit | The app hangs | A write that never returns | Can't close | At most 2 s, then leave the thread |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite sessions: ok'
tests/sim-pc.sh smoke coach settings reference import layoutfile
bun test tests/panel-rules.test.js
```

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
