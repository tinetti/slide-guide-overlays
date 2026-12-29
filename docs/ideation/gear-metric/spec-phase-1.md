# Implementation Spec: Gear Metric - Phase 1: Gear in laps, packets and imports

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Every sample (`RowData`) gets the gear. It then goes wherever samples already go: recorded laps, lap files, team packets and imports. Nothing is drawn yet; phase 2 does that.

Gear is a whole number, so it is never averaged between two samples. Unknown is a value of its own, because laps, packets and files from before this version don't have a gear. The real value is kept everywhere, also the short neutral during a shift. Only drawing hides that (phase 2).

Start from `main` after `feat/panel-layouts` (PR #39) is merged. Functions are named here instead of line numbers, because that branch moves them.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Lap files with gear use the format SGL2, and the presets plan moves on to SGL3** — rejected: wait for the presets plan's SGL2. Two different formats must not share one name. PR #42 has to start after gear, read all three formats and keep the gear in joined laps.
- **Build gear before the reference presets** — rejected: presets first, or both together. Gear is useful alone, and the presets can build on it.
- **Start building after PR #39 is merged** — rejected: start from main now. Both change the overlay, the page and the smoke tests.
- **A neutral shorter than half a second is drawn as the gear before it; laps and packets keep the real value** — rejected: draw every neutral.
- **Gear for laps saved before this version** (out of scope) — the files don't contain it.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: `tests/telemetry_tests.cpp`, which already makes laps, packets, `.ibt` and Garage 61 files.

**Why this approach**: it is all pure code apart from reading `ir_Gear`.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `RowData::gear`, `GEAR_UNKNOWN`, `validGear()` |
| `LapTrace.h` | `between()` takes the gear of the earlier sample |
| `ReferenceLap.cpp` | File format `SGL2`; still reads `SGL1` |
| `TeamTelemetry.cpp` | `gear` in the packet's `inputs`; `localRowData()`; `sampleRowData()` |
| `IbtFile.cpp` | Optional variable `Gear` |
| `Garage61File.cpp` | Optional column `Gear` |
| `tests/telemetry_tests.cpp` | Suite `gear-data`; `--ibt` and `--csv` also list the gears of each lap |
| `CLAUDE.md`, `README.md` | Gear in packets and files, the file format |

## Implementation Details

### The value

```cpp
static const int GEAR_UNKNOWN = -128;   // from before there was one, or not in the file
inline bool validGear( double g ) { return g >= -1 && g <= 15 && g == floor( g ); }    // -1 = reverse, 0 = neutral

struct RowData { /* ... */ int gear = GEAR_UNKNOWN; };
```

`extra` doesn't cover it: teammates on today's version send the other values but no gear.

### Laps

1. `LapTrace::between()` copies `a.gear`. The car was in that gear until the next sample, and an average of 2 and 4 would be a gear nobody used.
2. `lapWrite()` writes only `SGL2`: the content of `SGL1` in the same order, then one signed byte per bin with the gear.
3. `parseLap()` accepts both. With `SGL1` every gear is unknown. In `SGL2` a byte that is neither valid nor `GEAR_UNKNOWN` makes the file damaged, like other bad values. The exact size check depends on the format. Update `MAX_FILE`.

**Feedback loop**:

- **Playground**: `test_lap_files()` and `test_lap_trace()`
- **Experiment**: write and read a lap with R, N, 1 to 8 and unknown; an `SGL1` file made by a helper with the old layout; a file cut off by one byte; a bad gear byte
- **Check command**: `tests/sim-pc.sh unit`

### Packets

**Pattern to follow**: `delta` in `encodeBody()` and `decodePacket()`

1. `inputs` gets `"gear": 3`, only when it is known.
2. `decodePacket()` takes it if `validGear()`. Anything else counts as not sent, and neither the packet nor `extra` changes.
3. `localRowData()` reads `ir_Gear` if `isValid()`.
4. `sampleRowData()` steps through gears 2 to 5, one every 1.5 s, for Move & resize.

**Feedback loop**:

- **Playground**: `test_packet_rows()` and `test_largest_packet()`
- **Experiment**: gears -1, 0, 8; missing; `2.5`, `99`, `"3"`, `null`
- **Check command**: `tests/sim-pc.sh unit`

### Imports

1. `ibtReadLaps()`: `{ "Gear", false }`, like `LapDeltaToBestLap`. A value that isn't valid is unknown.
2. `garage61ReadLap()`: find the column, but don't require it. A cell that isn't a number still makes the file unreadable, as in the other columns, and a number that isn't a gear is unknown.
3. A test today says that a file without the `Gear` column still loads. Keep that.

**Feedback loop**:

- **Playground**: `test_ibt_file()` and `test_garage61_file()`
- **Experiment**: with gear, without gear, gear 99
- **Check command**: `tests/sim-pc.sh unit`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Prints `suite gear-data: ok` only if none of its checks failed, like `suite laps: ok` |

**Key test cases**:

- A lap written and read back has the same gear in every bin
- An `SGL1` file loads with its other values intact and every gear unknown
- Positions filled in between a sample in 2nd and one in 4th are in 2nd
- Packets with, without and with a malformed gear are valid and keep `extra`
- The largest packet, with a gear, fits in 1200 bytes with no dropped variables
- `.ibt` and Garage 61 laps have the file's gears, or unknown ones

### Regression

- `tests/sim-pc.sh smoke reference import lineup`

### Manual Testing

- [ ] `telemetry-tests.exe --ibt` and `--csv` on real files on the Sim PC (read only; never copy or commit one) list plausible gears

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Lap files | An older app ignores `SGL2` | Going back to an older version | It starts a new best lap over it | Accepted; mention in the PR |
| Lap files | Best lap keeps no gear | It was saved before this version and is never beaten | The reference shows no gear | Phase 2 says why in the title; README explains it |
| Packets | Fewer extra variables fit | Many `team_vars` | Some aren't sent | The existing log line |
| Imports | Gear stored in another form | Garage 61 changes its export | Gear is unknown, the lap still loads | The manual check with real files |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite gear-data: ok'
tests/sim-pc.sh smoke reference import lineup
```
