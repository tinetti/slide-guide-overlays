# Implementation Spec: Telemetry Rows - Phase 3 (Reference lap)

**Contract**: ./contract.md
**Requires**: phase 1 (`Rows.h`, places, `lap` in packets, the generic menu) and phase 2 (`LapTrace.h`)
**Estimated Effort**: L

## Technical Approach

A recorder watches a stream of position, data and time, and produces complete, timed laps. The same class runs for the user, fed every frame from irsdk, and for every teammate, fed from packets in `peerAccept()`.

A small module, `ReferenceLap.h/.cpp`, owns the user's recorder and at most two files per track and car: the best lap and a saved lap. The reference is the saved lap if there is one, otherwise the best. That is the whole state: there is no separate setting that could disagree with the files.

The reference lap is one more driver for a place. Its row is drawn like a lined-up teammate, from `LapTrace::at( my position )`, for any graph.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The app records reference laps itself** - rejected: the comparison lap selected in iRacing. Four decoded lap files contain no steering angle, so the front slip line can't be calculated.
- **The reference lap is a driver for a place** - rejected: a separate row with its own Off, Above and Below. The four places already do that, and it then works for every kind of graph.
- **Any complete lap iRacing timed can be the best lap** - rejected: also requiring no off-tracks. A slightly wide exit shouldn't rule out the fastest lap.
- **A saved lap's presence decides the reference; "My best lap" removes it** - rejected: a separate best-or-saved setting, which could disagree with the files on disk.
- **Laps get their own folder that tests can redirect, and the uninstaller asks about it** - rejected: only saying "outside the settings folder". Tests could have written to the real laps, and uninstalling could have deleted them without asking.

## Facts measured from John's telemetry (Road America, 60 Hz `.ibt`)

- `LapLastLapTime` changes 0.20 to 0.33 s after `LapDistPct` wraps. At the wrap it still holds the lap before.
- A lap measured by session time from wrap to wrap was 129.233 s against an official 129.241 s, and 126.950 against 126.950.
- A reset goes 0.41204 -> 0.0 -> 0.04987 with `IsOnTrack` still true, and `OnPitRoad` turns true at 0.04987. A session end looked like 0.87154 -> 0.0. Neither is a finished lap; `LapTrace::add()` returning false covers both.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit test executable for the recorder, the rules and the file format; `tests/sim-pc.sh smoke reference` for the whole path.

**Why this approach**: lap validity and file handling are pure logic with many edge cases.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `ReferenceLap.h` | `Lap`, `LapRecorder`, file functions, runtime functions |
| `ReferenceLap.cpp` | Their implementation |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `who` accepts `reference` |
| `LapTrace.h` | `filled()`; access for writing and reading files |
| `TeamTelemetry.h` | `Peer::recorder`; `team_lastLaps()` |
| `TeamTelemetry.cpp` | Feed the recorder in `peerAccept()` |
| `iracing.h` | `Session::carPath` |
| `iracing.cpp` | Parse the user's `CarPath` |
| `PanelMessages.h` | `UseLap` command; reference driver and label in the state |
| `PanelMessages.cpp` | The same |
| `main.cpp` | `laps_tick()`, the command, state |
| `OverlaySlipAngleFrontRear.h` | Reference rows and menu entries |
| `ui/panel.html` | Reference lap as a driver, and which lap it is; sample state |
| `iron.vcxproj` | Add the new files |
| `iron.vcxproj.filters` | Add the new files |
| `tests/telemetry-tests.vcxproj` | Add the new files |
| `tests/telemetry_tests.cpp` | Laps suite |
| `tests/smoke.ps1` | `reference` case; simulated laps that finish; one step in `choices` |
| `tests/sim-pc.ps1` | Allow `reference` |
| `tests/sim-pc.sh` | Allow `reference` |
| `installer/uninstall.ps1` | Ask before deleting laps |
| `README.md` | The reference lap |
| `installer/README.txt` | The same, short |
| `CLAUDE.md` | The module, the laps folder, the command, the case |

### Deleted Files

None.

## Implementation Details

### LapRecorder

**Pattern to follow**: `LapTrace.h` and `peerAccept()` (pure, time passed in)

```cpp
struct Lap
{
    std::string driver;     // UTF-8; empty = the user
    std::string track, car; // car: the user's own at the time, also for a teammate's lap
    float       time = 0;   // seconds, from iRacing
    SlipGeom    geom;
    LapTrace    trace;
};

class LapRecorder
{
public:
    bool        add( const LapPos& pos, const RowData& d, const SlipGeom& geom, double t );     // true when a lap was completed; it is then in last()
    void        interrupt();            // not driving
    const Lap*  last() const;           // most recent complete lap, or null
    void        clear();                // other track or car
};
```

1. A lap starts when a continuing step (`LapTrace::add()` returned true) crosses the line, that is `pct` is lower than the previous one. A step that doesn't continue, `onPit`, an invalid position or `interrupt()` drops the lap in progress; the next one starts at the next crossing.
2. At the next continuing crossing the lap is finished and waits for its time. The new lap starts in the same call, so recording doesn't stop while waiting.
3. The finished lap is accepted when `lastLap` is over 0 and within 0.5 s of the time measured with `t`. The new `lastLap` arrives late, and until then it holds an older lap's time, which could by chance also be within 0.5 s. So first wait for `lastLap` to change from its value at the crossing; if it hasn't changed 1.5 s after the crossing, accept it only if it matches (two equal laps). Discard the lap 3 s after the crossing.
4. At least 95% of the bins must be filled, so a teammate's lap with much packet loss doesn't count.
5. A change of track clears everything.

**Feedback loop**:
- **Playground**: a `suite laps` block in `tests/telemetry_tests.cpp` with a helper that drives laps at a given rate and lap time
- **Experiment**: 20 and 60 Hz; time published 0, 0.2, 0.33 and 2 s late; two equal laps; an out lap from the pits; pit entry; reset mid-lap; not timed (`lastLap` stays or becomes -1)
- **Check command**: `tests/sim-pc.sh unit`

### Files

```cpp
bool        lapWrite( const std::wstring& path, const Lap& lap );   // temporary file beside it, then replace
bool        lapRead( const std::wstring& path, Lap& lap );          // false if missing, damaged or another version
std::string lapFileStem( const std::string& track, const std::string& car );
```

- Binary, not JSON: 8000 samples, and this repo's picojson rounds to 2 decimals by default. Layout: magic `SGL1`, `LAP_BINS`, time, geometry, three length-prefixed strings (each at most 128 bytes), one byte of flags per bin (filled, extra, delta known), then the values field by field, not the raw struct. Write 0 for an unknown delta.
- `lapRead()` checks the magic, the bin count, every length against the remaining size, the exact total size, that every float is finite and that time is over 0. Anything else returns false and logs one line. Don't delete a damaged file.
- Replace with `MoveFileExW( ..., MOVEFILE_REPLACE_EXISTING )`, so a crash can't leave half a file.
- Names: `<track>__<car>.best.lap` and `.saved.lap`, with characters outside `A-Z a-z 0-9 . _ -` and the space replaced by `_`. Both come from the user's own iRacing session, never from the network. After reading, `track` and `car` in the file must equal the current ones, because different names can become the same file name.
- Folder: `General.laps_folder` if set (tests use it), otherwise `%LOCALAPPDATA%\SlideGuideOverlays\laps`, found like `dataFolder()` in `ControlPanel.cpp`. Never the settings folder: every write there reloads the config. Create it on the first write.

### Runtime module

**Pattern to follow**: `team_tick()` (main thread only, called once per loop)

```cpp
void        laps_tick( ConnectionStatus status );   // after team_tick()
const Lap*  laps_reference();                       // saved lap, else best lap, else null; for the current track and car
const Lap*  laps_best();
const Lap*  laps_last();                            // the user's last complete lap
bool        laps_isSaved();
bool        laps_useLast( const std::string& teammate );    // empty = the user's own; writes the saved lap
void        laps_useBest();                         // deletes the saved lap
```

- `laps_tick()`: while DRIVING, feed the recorder with `team_myLapPos()`, `localRowData()` and `readSlipGeom()`; otherwise `interrupt()`. Use `SessionTime` for `t`, so a stalled loop doesn't look like a gap in driving. It must work without team sharing set up.
- When the track or car changes, clear the recorder and load both files.
- A complete lap that is faster than the best, or the first one, is written as the new best.
- `laps_useLast( name )` copies the teammate's last lap and sets `car` to the user's current car, because the car is only the file's key. It fails unless the lap's track is the current one.
- If writing fails, keep the lap in memory for this session and log one line.
- `team_lastLaps( track )` returns the names and laps of teammates with a complete lap on that track, without the user's own echo.
- Car: parse `DriverInfo:Drivers:CarIdx:{driverCarIdx}CarPath:` into `ir_session.carPath`. Clear it first. Nothing is recorded while track or car is empty.

### Reference rows

**Pattern to follow**: the lined-up teammate row from phase 2

- `who` = `reference` in a place; no `name`. The same reference can fill several places with different graphs. Always lined up: no toggle.
- `canEnableWhileNotDriving()` keeps counting **teammates only**.
- While the user is driving: `laps_reference()->trace.at( my position )` with the lap's own geometry, also on pit road. Neutral samples where there is no data. Otherwise flat and dimmed. In Move & resize without live data it shows the sample, like the other rows.
- Label: "My best lap 1:47.2 - Slip angle", "My lap 1:47.9 - Brake", "Pauly 1:46.8 - Speed ..."; "Reference lap: none yet" (dimmed) without one. Tenths, minutes only from 60 s. No network icon.
- A lap saved from an older-version teammate can't exist, because they send no position.
- Start a new history when the reference changes to another lap, so two laps are never mixed in one curve.

### Menu

- "Reference lap" as a driver in every place's submenu, after "My relayed data", with the nine graphs.
- After the four places, a separator and one more submenu, "Reference lap":

| Entry | Kind | Command |
| --- | --- | --- |
| Pauly 1:46.8 | disabled and checked, only while a lap is saved | none |
| My best lap (1:47.2) | radio, checked when no lap is saved | `{"cmd":"useLap","from":"best"}` |
| Use my last lap (1:47.9) | only when there is one | `{"cmd":"useLap","from":"mine"}` |
| Use Pauly's last lap (1:46.8) | one per teammate with one on this track | `{"cmd":"useLap","from":"teammate","name":"Pauly"}` |

- `useLap` changes no setting: no save and no `handleConfigChange()`. Saving a lap doesn't change any place.
- Validate: `from` one of the three; `name` 1 to 128 bytes, required for `teammate` only.

### Management window

- "Reference lap" in each Driver select, and one line under the places with the current reference's label, or "Finish a lap and your best one appears here".
- State: `"reference":"My best lap 1:47.2"`; `textContent` only, because names arrive over the network.
- No lap saving in the window: it needs a lap just driven, and the overlay's menu is at hand then.

### Uninstaller

`$BrowserDir` now holds laps too, and the current code deletes it without asking when there is no settings folder.

- If the settings folder or `$BrowserDir\laps` exists, ask "Also delete your settings and saved laps?". Yes deletes both folders. No deletes only `$BrowserDir\WebView2`.
- If neither exists, delete `$BrowserDir` as today.
- Correct the comment on `$BrowserDir`. Keep the script ASCII-only.

### Smoke test

**Pattern to follow**: `Test-LineUp` from phase 2

- `FakeSim` publishes `LapLastLapTime` 0.25 s after the wrap, and has a `Drivers` entry with `UserName` and `CarPath` in its YAML (within 768 bytes). `FakeRelay.DriveLap()` sends `last` the same way. Laps stay at 8 s. `SessionTime` (double, irsdk type 5) advances in real time.
- `Test-Reference`, with `General.laps_folder` pointing to a new folder under `$RunDir` and the reference lap's slip and brake in two places:
  1. No laps: both rows are flat.
  2. After the first complete lap, `*.best.lap` exists in the folder, and the marked stretch in both rows is within 8 px of the one in the user's row.
  3. A teammate with a marked stretch at another position: "Use <name>'s last lap" from the real menu creates `*.saved.lap` and the stretch moves.
  4. After a restart the saved lap is still shown. "My best lap" deletes `*.saved.lap` and the first picture is back. After another restart the best lap is still there.
  5. "Use my last lap" creates `*.saved.lap` again.
  6. The settings folder contains only `config.json`, as `Test-Toggles` checks.
- The first lap counts only after two crossings, about 20 s. The acceptance check gives the command 120 s including sync and build, so aim for 80 s: do step 5 before the first restart, and don't wait for full laps where a menu entry already proves the lap.

**Feedback loop**: `tests/sim-pc.sh smoke reference`

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`)

Print `suite laps: ok` only if none of its checks failed. The acceptance command looks for exactly that text.

- Recorder: every experiment listed above, plus 90% and 97% filled, and a track change mid-lap
- The accepted time is the new one, never the previous lap's, also when they differ by 0.1 s
- Best: first lap taken, faster replaces, slower and equal don't
- Reference: saved wins over a faster best; after `laps_useBest()` the best is back
- A lap for one track, layout or car is never returned for another, also when the file names collide
- Files: round trip including unknown deltas; missing; empty; cut off at every section; wrong magic; wrong bin count; a string length beyond the file; NAN; trailing bytes
- Commands: every valid form, each invalid `from`, `teammate` without a name; `place` with `reference`
- Time format: 59.9, 60.0, 107.25 and 119.96 (which must not become "1:60.0")

To test the best and saved rules without iRacing, keep them in functions that take the folder, track and car as parameters; `laps_tick()` only supplies them.

### Integration Tests

`tests/sim-pc.sh smoke reference`, all earlier cases and `installer`.

### Manual Testing

- [ ] John: at least three laps on track with the headset on while a teammate drives (contract)
- [ ] John: reads README.md and installer/README.txt (contract)
- [ ] The uninstaller's question. No test runs the uninstaller; the installer check only proves that it parses.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Laps folder can't be created or written | Keep the lap in memory, log one line |
| Damaged lap file | Ignore it, log one line, leave the file; a new best replaces it |
| Teammate's lap gone or on another track when chosen | Nothing changes, log one line |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| LapRecorder | Wrong time on a lap | Time published after the line | Wrong best lap | Wait for the change, compare with the measured time |
| LapRecorder | Reset counted as a lap | Position jumps to 0 | False best lap | Only a continuing step crosses the line |
| Menu | A newer lap is saved than the one shown | A lap finishes while the menu is open | Different lap than expected | Accepted; the row's label shows the saved time |
| Best lap | Disk write in the main loop | New best at the line | At most a frame, about 300 KB | Accepted |
| Reference row | Old geometry | Geometry setting changed later | Slip computed with the old values | Accepted; each lap keeps its own geometry |
| Uninstaller | Laps deleted silently | No settings folder | Lost laps | Ask when laps exist |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit | grep 'suite laps: ok'
tests/sim-pc.sh smoke reference
for c in places graphs lineup menu choices toggles status window settings move; do tests/sim-pc.sh smoke $c || break; done
tests/sim-pc.sh installer
```

The smoke cases need John logged in on the Sim PC, with iRacing and the app closed. If they refuse to start, report that; never stop a process the tests didn't start.

## Rollout Considerations

- John builds and hands out new installers with the team key file; teammates' new graphs and lining up work once they have updated.
- Rollback: reinstall the previous version. It ignores the laps folder and the places.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
