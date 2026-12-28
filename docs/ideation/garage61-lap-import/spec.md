# Implementation Spec: Garage 61 Lap Import

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

A new reader, `Garage61File.h/.cpp`, turns one Garage 61 CSV into the same result the `.ibt` reader gives (`IbtLaps`), with one lap. `LapImport` picks the reader by file extension, so its thread, progress, cancel, list and "Use" stay as they are.

The file has only display names, so its lap has no `track` or `car` until "Use". The main loop then fills in the session's internal names and saves it with `laps_saveImported()`. For the comparison in the window, `iracing.cpp` also reads iRacing's display names.

No new settings and no new stored files. Work test first.

## The file

Read from a real export on 2026-12-28. Don't commit a real one: it is another driver's data and the repository is public.

**Name:** `Garage 61 - <driver> - <car> - <track> - <mm.ss.mmm> - <lap id>.csv`, with a 26-character id of digits and capitals. The track is `<name> (<layout>)`. Example: `Garage 61 - Jörg Müller - Mercedes-AMG GT3 2020 - Road America (Full Course) - 02.00.159 - 01ABCDEFGHJKMNPQRSTVWXYZ00.csv`

**Content:** a header row, then one row per sample, comma separated, no quotes, no time column. 60 rows a second: 7210 rows for a lap of 120.159 s. The first row is just past the line. The last one is just past it again, so `LapDistPct` falls from 0.99998 to 0.00015 once, at the end.

| Column | Goes to | Unit, and range in the real file |
| --- | --- | --- |
| `LapDistPct` | position | 0 to 1 |
| `VelocityX`, `VelocityY` | `slip.vx`, `slip.vy` | m/s, 26.6 to 73.9 and -2.65 to 2.55, in steps of 0.05 |
| `YawRate` | `slip.yawRate` | rad/s, -0.93 to 0.80 |
| `SteeringWheelAngle` | `slip.steer` | rad, -1.58 to 1.69 |
| `Throttle`, `Brake` | same | 0 to 1, but as low as -9e-9 and up to 1.0000001: clamp |
| `LatAccel`, `LongAccel` | `lat`, `lon` | m/s², ±29.6 and -22.0 to 10.4 |
| `PositionType` | pit check | 0 unknown, 1 pit lane, 2 pit stop, 3 on track, 4 off track (Garage 61's API documentation) |

The names are irsdk's and the ranges fit its units. That the signs are the same too is assumed; the live check confirms it. There is no lap delta: `delta` stays `NAN`. About 50 other columns are ignored, and they differ by car.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Ship the CSV button first and the API as a follow-up** — rejected: waiting for the API only. It needs Garage 61's approval and by default reaches only the user's own and teammates' laps.
- **The current session decides the track and car** — rejected: remembering which display names belong to which internal names. One more stored file and more code, only to import without iRacing running.
- **A name mismatch warns but doesn't block** — rejected: blocking until the names match. A spelling difference would make a track or car impossible to import.
- **A separate "Import Garage61 CSV" button** — rejected: one button for both kinds. John asked for it, and the picker can then start in Downloads.
- **Rename "Import lap..." to "Import iRacing IBT"** — rejected: keeping the old name. John wants the two buttons to match.
- **The reader fills the lap directly** — rejected: `LapRecorder`. It needs the line crossed before and after the lap and a lap time published later; a one-lap file has neither.
- **"Use" needs a connected session and is refused if its track or car is no longer the one shown** — rejected: trusting the last known names, which stay after iRacing closes.
- **The command checks also look for the new tests** — rejected: running only the existing suites, which pass before anything is built.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests on the Sim PC, and `ui/panel.html` in a normal browser (it shows sample state) for the page.

**Why this approach**: most of the work is a pure reader and name matching, which only build on Windows. The run includes a build, so batch edits; the page needs no build.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Garage61File.h` | `garage61ReadLap()` and `garage61SameName()` |
| `Garage61File.cpp` | The reader: file name, columns, checks |

### Modified Files

| File Path | Changes |
| --- | --- |
| `LapImport.h/.cpp` | Choose the reader by extension; set `PanelImport::garage61` |
| `iracing.h/.cpp` | `trackDisplayName`, `trackConfigName`, `carScreenName` in `Session` |
| `TeamTelemetry.h/.cpp` | Split the uncut CP-1252 to UTF-8 conversion out of `teamWireName()`, which cuts to 32 characters |
| `PanelMessages.h/.cpp` | `ImportGarage61` command, `session` in `UseImported`, new `PanelImport` fields |
| `ControlPanel.h/.cpp` | `panel_pickFile( bool garage61 )`: filter, title and start folder |
| `main.cpp` | Session names for the page, and "Use" for a Garage 61 lap |
| `ui/panel.html` | Both buttons, names side by side, warning, sample state |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files (the projects don't glob) |
| `tests/telemetry_tests.cpp` | Reader, names, messages, `--csv` |
| `tests/smoke.ps1` | `Test-Import`, and display names in `FakeSim` |
| `README.md`, `CLAUDE.md` | The new button, the renamed one, the reader |

## Implementation Details

### Reader (`Garage61File`)

**Pattern to follow**: `IbtFile.h/.cpp`, including its comments on threads and errors.

```cpp
// One lap, without track and car: `track` and `car` in the result are the display names from the file name.
IbtLaps garage61ReadLap( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress );

// Whether both name the same track or car. Compares letters and digits only, without case. False if either is empty.
bool    garage61SameName( const std::string& a, const std::string& b );
```

**File name**: drop the extension, a trailing ` (n)` that a browser added, and the `Garage 61 - ` prefix. Split at ` - `. The last part must be the id and the one before it the time. The first is the driver, the second the car, and all that is left is the track (it may contain ` - `). If the name doesn't fit, the driver is `Garage 61`, the track and car are empty, and the time is rows / 60. An empty driver would mean the user's own lap. Limit the driver to `MAX_DRIVER_NAME` bytes, at a character boundary.

**Rows**: find the columns by header name; a UTF-8 BOM and CRLF are fine. Parse numbers with `std::from_chars`, so no locale matters. Feed `LapTrace::add()` with row / 60.0 as the time. Sum up nothing else; `extra` is true.

**Refused**, each with a message for the user:

| Case | Message |
| --- | --- |
| Can't be opened | This file can't be opened |
| A column is missing, a value is missing or not finite, or it is over 64 MB | This isn't a Garage 61 lap, or it is damaged |
| `PositionType` 1 or 2 anywhere | This lap goes through the pit lane |
| `add()` returns false after the first row, the line is crossed more than once, `lapComplete()` is false, or the time in the name differs by more than 0.5 s from rows / 60 | This file doesn't hold one complete lap |
| `progress` returns false | Stopped |

**Implementation steps**:

1. Write a `TestCsv` struct in `tests/telemetry_tests.cpp`, like `TestIbt`: a synthetic lap with the columns above, some others, and settable faults.
2. Write failing tests for a good file, then the reader.
3. Add the name cases and the refusals the same way.
4. Add `--csv <file>...` beside `--ibt`: names, time, positions known, and the lowest and highest value of each stored channel.

**Feedback loop**:

- **Playground**: `test_garage61_file()` with `TestCsv`
- **Experiment**: names plain, with ` (1)`, with ` - ` in the track, with `ü`, and renamed to `lap.csv`; columns in another order; 0 rows, half a lap, two laps, a backwards step, a pit row, `nan`, an empty cell, a last line cut off
- **Check command**: `tests/sim-pc.sh unit`

### Session names (`iracing`, `TeamTelemetry`)

Parse `WeekendInfo:TrackDisplayName`, `WeekendInfo:TrackConfigName` and the user's `CarScreenName` where `trackName` and `carPath` are parsed. Clear each first. Convert to UTF-8 without a length limit, and remove quotes around a value as `yamlText()` does. The session's track is `<name> (<layout>)`, or only the name without a layout.

The three keys are from iRacing's documented session string and haven't been seen in one from this PC. A Debug build writes it to `sessionYaml.txt`. If a key is wrong, the only effect is a warning on every import.

### Messages and main loop

**Pattern to follow**: the existing `ImportLap` and `UseImported`.

```cpp
// PanelImport, new
bool        garage61 = false;           // a Garage 61 file: saved for the session's track and car
std::string session;                    // lapFileStem() of those; empty = not in a session
std::string sessionTrack, sessionCar;   // as iRacing shows them, UTF-8
bool        sameTrack = false, sameCar = false;

//   {"cmd":"importGarage61"}
//   {"cmd":"useImported","import":1,"lap":0,"session":"..."}      session: only for a Garage 61 file
```

- `LapImport` sets `garage61`; `buildPanelState()` fills in the other fields.
- `session` is empty while `status` is `DISCONNECTED`, or `trackName` or `carPath` is empty.
- For a Garage 61 lap, "Use" is ignored and logged unless the command's `session` is the current one and not empty. Otherwise a copy of the lap gets `trackName` and `carPath` and goes to `laps_saveImported()`.
- `.ibt` laps need no `session` and work as before.
- `lapImport.start()` stays the only entry: `.csv` (any case) goes to the new reader, all else to `ibtReadLaps()`.

**Feedback loop**:

- **Playground**: `test_lap_import()` and the command tests
- **Experiment**: `useImported` with and without `session`, `session` of the wrong type, `.CSV` in capitals, a close while reading
- **Check command**: `tests/sim-pc.sh unit`

### Picker (`ControlPanel`)

`panel_pickFile( bool garage61 )` passes the kind in the message's `wParam`. For Garage 61: the title "Import a Garage 61 lap", the filter `*.csv`, and `FOLDERID_Downloads` as the folder each time. Keep `FOS_NOCHANGEDIR`: `config.json` is read from the working directory. Still only one picker at a time.

### Page (`ui/panel.html`)

- `importLap` keeps its id and reads **Import iRacing IBT**. The new button, `importGarage61`, reads **Import Garage61 CSV**. Put both in a row of their own, under the reference lap's text.
- For a Garage 61 file, show the driver, then "File:" and "Session:" with track and car, one line each. Names go in with `textContent` only.
- The status, first that applies:
  1. Saved or not saved: the existing texts
  2. No session: "Join a session with this track and car to use the lap." and "Use" is disabled
  3. The file has no names: "The file name doesn't say which track and car this lap is from. It will be saved for the session's."
  4. A name differs: "This lap looks like it is from another track." (or "another car", or "another track and car") and the button reads "Use anyway"
  5. The existing help text
- `renderImport()` rebuilds the list only when its key changes, to keep the focus. Update the button's `disabled` and text without a rebuild, and send the `session` that is shown at the click.

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser
- **Experiment**: sample state with no session, matching names, another track, another car, no names, and names of 100 characters
- **Check command**: `open ui/panel.html`

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`)

- A good file: the time from the name, the driver, both names, every stored channel at a few positions, `delta` is `NAN`, `extra` is true, at least 95% of the positions known
- All the experiments above, with the right message for each refusal
- `garage61SameName()`: case, punctuation, `ü`, another layout, empty
- The UTF-8 conversion: over 32 characters, and `ü`; `teamWireName()` still cuts
- Imported, saved with session names, then read back with `LapStore` for that track and car

### Smoke Tests (`tests/smoke.ps1 import`)

Add display names to `FakeSim`'s session string. After the `.ibt` part of `Test-Import`:

1. Both buttons have the right names
2. Without a session a CSV is listed and "Use" is disabled
3. With `FakeSim` and a file for its track and car: no warning. "Use" writes `smoke_track__smokecar_gt3.saved.lap`, and `reference` shows the driver and time
4. A file for another track warns, and "Use anyway" saves it
5. After the simulated session ends, "Use" is disabled again

### Manual Testing

- [ ] The implementer runs `telemetry-tests.exe --csv` on the real export on the Sim PC: one complete lap, the time and driver of its file name, values in the units above
- [ ] John, in a session at the file's track with its car: the picker opens in Downloads, no false warning, and each reference graph but Lap delta has the same signs and a similar size as his own in the same corners

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Reader | Format changed | Garage 61 renames a column | Import refused | Clear message; columns are found by name, so added ones do no harm |
| Reader | Other sample rate | A lap not at 60 Hz | Wrong time | The 0.5 s check refuses it |
| Reader | Slow file | OneDrive or network | Reading hangs | Already on a detached thread that can be cancelled |
| Reader | Coarse sideways speed | `VelocityY` comes in steps of 0.05 m/s | Slip angle in steps of about 0.1° at 100 km/h | Accept; the graph already smooths over 0.1 s |
| Session names | False warning | Garage 61 and iRacing spell a name differently | A warning on a good lap | "Use anyway" |
| Session names | Track version | Two versions of a track share a display name | A lap from the old version is saved for the new one without a warning | Accept; the file can't tell them apart |
| Use | Session changed | Another track or car between showing and clicking | Lap saved in the wrong place | The command names the session it was shown for |
| Lap file | Overwrites the saved lap | "Use" with a saved lap there | The earlier one is gone | As with `.ibt`; the help text says so |

## Validation Commands

```bash
grep -q garage61ReadLap tests/telemetry_tests.cpp && tests/sim-pc.sh unit
grep -q importGarage61 tests/smoke.ps1 && tests/sim-pc.sh smoke import
tests/sim-pc.sh smoke reference window   # both use what this changes
```

There is no linter in this repository.

## Rollout Considerations

Ships with the next release; only John publishes one. No feature flag. To undo it, revert the PR: lap files keep their format.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
