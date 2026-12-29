# Implementation Spec: Reference Presets - Phase 2: Own presets and choosing them

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

`LapStore` grows from two laps to five: best, saved, session best, session optimum and all-time optimum. A setting says which one the user picked, and the store says which one is shown, using the substitute rule. Everything else (window, menu, Reference panels) asks for the shown lap, as today.

The choice used to be "the saved lap if its file exists". It now is a setting, so picking another preset keeps the saved lap. Without a choice yet, the old rule applies, and nobody sees a different lap after the update.

Laps are merged when the recorder delivers them, shortly after the line. Nothing changes in mid-lap.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **One preset for the whole app** — rejected: a preset per Reference panel. John's choice; simpler.
- **A session is one iRacing session (its SubSessionID); without a number, as in offline testing, it ends when iRacing or the app closes** — rejected: separate practice, qualifying and race, or since the app started. Sessions of one event belong together.
- **An empty preset shows session optimum, then my best lap** — rejected: a flat panel. There is always something to follow, and the label says what it is. A reviewer suggested only the best lap; John had chosen this order.
- **Picking a preset no longer deletes the saved lap** — rejected: today's rule that "My best lap" deletes it. The saved lap is now a preset.
- **The smoke checks look for their own result line and use laps that differ per corner** — rejected: only running the existing case, which passes without any presets.
- **When the borders move, the optimum keeps its lap** — rejected: a promise that needs every lap to be kept.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for the store and commands; `ui/panel.html` in a normal browser for the page (it has sample state); `tests/sim-pc.sh smoke reference` for the whole.

**Why this approach**: the rules are in the store, which needs no window, and the page can be tried without a build.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `ReferenceLap.h`, `ReferenceLap.cpp` | Presets, sessions and versions in `LapStore`; the `laps_*` functions |
| `iracing.cpp` | Set `ir_session.subsessionId` to 0 before it is parsed, so a session without a number doesn't keep the last one |
| `PanelMessages.h`, `PanelMessages.cpp` | Command `reference`; `useLap` without `"best"`; `preset` and `presets` in the state |
| `main.cpp` | Handles the command; saving or importing a lap selects "saved"; state |
| `OverlaySlipAngleFrontRear.h` | `referenceMenu()`; geometry by position; the note on a substitute |
| `ui/panel.html` | A dropdown beside the reference text, and its sample state |
| `tests/telemetry_tests.cpp` | Suite `presets`; changed `useLap` tests |
| `tests/smoke.ps1` | Laps that differ per corner; steps in `Test-Reference` and `Test-Import` |
| `CLAUDE.md`, `README.md` | Presets, settings, files, sessions; the smoke case |

## Implementation Details

### Store

**Pattern to follow**: `LapStore::offerBest()` and `load()`

```cpp
// The ids are in config.json and in commands
static const char* const PRESETS[] = { "best", "saved", "sessionBest", "sessionOptimum", "optimum" };

void        load( const std::wstring& folder, const std::string& track, const std::string& car, int session );
void        setSession( int session );      // another number empties the session laps, then reads that session's files
void        endSession();                   // iRacing closed: empties them if the session has no number
bool        offer( Lap lap );               // a finished lap: updates every preset it improves
void        choose( const std::string& preset );    // "" = no choice yet
const Lap*  preset( const std::string& id ) const;  // or null
const Lap*  reference() const;              // the lap to show, after the substitute rule
std::string shown() const;                  // id of that lap's preset
```

**Key decisions**:

- Files, beside the two of today: `.session-best.lap`, `.session-optimum.lap`, `.optimum.lap`. Session files hold their session number and are used only if it is the current one. Without a number nothing is read or written for the session.
- `offer()` does the best lap first, so the borders are those of the newest best lap, then both optimums and the session best.
- `version()` changes when another lap is shown (a pick, another track, a new best or saved lap, a substitute that is replaced), but not when the shown optimum improves. Otherwise the curve would be blanked after nearly every early lap.
- `offer()` logs the corner borders in % of the lap when they change. John's live check uses that line.

**Implementation steps**:

1. No choice: saved if there is one, otherwise best.
2. A choice without a lap: session optimum, then best, then nothing.
3. In `laps_tick()`: call `endSession()` when the status becomes DISCONNECTED, `setSession()` when connected and the number differs, then offer finished laps.
4. A write that fails keeps the lap in memory and logs it, as now.

**Feedback loop**:

- **Playground**: `test_lap_store()` with a scratch folder
- **Experiment**: every preset empty and filled; same, other and no session number; a second store on the same folder (a restart); another car
- **Check command**: `tests/sim-pc.sh unit`

### Setting and commands

**Pattern to follow**: the setting commands in `parsePanelCommand()` and their handling in `main.cpp`

```
{"cmd":"reference","preset":"sessionOptimum"}     one of PRESETS
{"cmd":"useLap","from":"mine"}                    or "teammate" with a name; "best" is gone
```

1. `reference` sets `General.reference`, saves, and does what other setting commands do. The value is read at startup and passed to `choose()`. An unknown value in the file counts as no choice.
2. When `laps_useLast()` or an import succeeds, `General.reference` becomes `saved` and is saved. If it fails, the choice stays.
3. The state gets `preset` (the effective choice) and `presets`: id, label and time text of each. `reference` stays the label of the lap that is shown.

### Menu, window and panel

**Pattern to follow**: `referenceMenu()`; the seconds or teammate controls in `ui/panel.html`

1. The menu lists the five presets as radio entries with their time or "none yet", the chosen one checked, then a separator and the "Use ... last lap" entries. An empty preset can be picked.
2. The page has a dropdown with the same presets. It isn't rebuilt while it has focus. Use `textContent` only.
3. Names: "My best lap", "Saved lap", "Session best lap", "Session optimum", "All-time optimum". The saved lap also shows whose it is.
4. With a substitute, the page says for example "Reference lap: My best lap 1:47.2 (no Session optimum yet)", and the panel's label gets the shown lap's name as a note.
5. `drawPanel()` takes the geometry from `lapSourceAt()` at the user's position.
6. For "Lap Delta" with an optimum, the note is "not for an optimum" instead of "no best lap yet".

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser
- **Experiment**: long teammate name; every preset empty; a change from the app while the dropdown is open
- **Check command**: `tests/sim-pc.sh smoke reference`

### Simulated laps

`Lap` in `smoke.ps1` drives identical laps at one speed. Add an optional plan that only `Test-Reference` uses, so the other cases stay as they are:

- Laps of about 10 s, because `LapTrace` accepts at most 0.15 laps a second. Two full-throttle stretches of at least 1.5 s make three corners.
- Three laps in turn, each fastest in another corner, then a faster lap with an incident. `Last()` gives each lap's own time.
- The marked stretch sits at a different place in each lap, so the row shows which lap a corner came from.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite presets: ok` |

**Key test cases**:

- The right lap for each preset and each step of the substitute rule
- No choice yet: saved lap first, otherwise the best; an unknown value counts as no choice
- Restart with the same session number, another number and none; another track and car
- A lap with an incident changes nothing
- `version()` changes and stays the same as described
- Commands: every preset id; wrong, missing and extra values are rejected

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1`, `Test-Reference` | Logs `suite reference-presets: ok` after the new steps |
| `tests/smoke.ps1`, `Test-Import` | Logs `suite import-presets: ok` after importing with another preset chosen |

**Key scenarios** (`reference`):

- Each preset picked once from the window and once from a menu, with the right row and label
- The optimum's time is lower than every lap's, and the lap with an incident changes nothing
- Session optimum chosen before the first lap: the substitute under its own name, then the preset after the line and not before
- Picking "My best lap" keeps the saved file. This replaces the check that it is deleted
- After a restart: the choice, session laps and all-time optimum

### Manual Testing

- [ ] John drives about 10 laps with session optimum, compares the borders in the log with the track, and follows the curves through the joins
- [ ] An off-track just before the line doesn't enter the optimum

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Store | Laps of an old session | Files left from last time | Wrong session optimum | The number in the file is checked |
| Store | Session laps mixed | No number, iRacing closed and opened again | Two sessions in one optimum | `endSession()` on disconnect |
| Store | A hitch at the line | Up to four files of about 330 KB written in one frame | One slow frame | Measure it on the Sim PC and put the number in the notes. Over 5 ms, write one file per frame |
| Setting | Choice lost | Import fails | The user's preset changes for nothing | Change it only after success |
| Page | Dropdown jumps | State arrives while it is open | Wrong pick | The existing focus rule |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke reference import menu
bun test tests/panel-rules.test.js
```
