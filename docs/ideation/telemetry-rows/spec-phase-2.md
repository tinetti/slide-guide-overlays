# Implementation Spec: Telemetry Rows - Phase 2 (Lined up)

**Contract**: ./contract.md
**Requires**: phase 1 (`Rows.h`, places, `lap` in packets, the generic menu)
**Estimated Effort**: M

## Technical Approach

Rows scroll by time: every frame each row gets one sample. To line a teammate up with the user, the drawing doesn't change. What changes is which sample is added: instead of the teammate's latest packet, look up what the teammate did at the user's **current track position**. Both rows then get a sample for the same spot in the same frame, so every column is the same spot on track.

Each `Peer` keeps a table of `RowData` by track position, always overwritten by the most recent pass, so every kind of graph can be lined up. A pure function picks between lined-up and live data and says why.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Line up by the teammate's latest pass at the user's current spot; the row scrolls as it does now** - rejected: a separate graph with track position along the bottom, a fixed time shift, or a shift reset at each corner. Shifts drift or need corner locations for every track.
- **A Lined up toggle per row, on to begin with** - rejected: one rule for all teammates, or keeping carried-over rows live. John asked for a toggle.
- **Go live while the user is off track** - rejected: lining up on the first teammate who is driving. More rules to build and explain.
- **New behavior gets new test cases, one command per check** - rejected: extending existing cases, which pass today.

## Facts measured from John's telemetry (Road America, 60 Hz `.ibt`)

- `LapDistPct` rises at most 0.00019 per frame while driving and wraps 0.99985 -> 0.00002 at the line.
- A reset or tow goes 0.41204 -> 0.0 -> 0.04987 in consecutive frames **without `IsOnTrack` turning false**. A rule like "steps under 0.05 are driving" would accept it. Use the rate, not the step.
- `WeekendInfo:TrackName` includes the layout, so comparing it covers track and layout.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit test executable for `LapTrace.h` and the source rule; `tests/sim-pc.sh smoke lineup` for the real window.

**Why this approach**: nearly all the logic is pure and fails in ways a picture wouldn't explain.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `LapTrace.h` | `LapTrace`: `RowData` by track position, and the step rule |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `Place::linedUp` |
| `TeamTelemetry.h` | `Peer::trace`; `RowSource`, `rowSource()`; `team_row()` takes the user's position and the toggle |
| `TeamTelemetry.cpp` | Feed the trace in `peerAccept()`; the functions above |
| `PanelMessages.h` | `LineUp` command; `linedUp` per place in the state |
| `PanelMessages.cpp` | The same |
| `main.cpp` | `LineUp` command; reset on a new driver |
| `OverlaySlipAngleFrontRear.h` | Lined-up rows, labels, menu entry |
| `ui/panel.html` | "Lined up" checkbox per teammate place; sample state |
| `iron.vcxproj` | Add `LapTrace.h` |
| `iron.vcxproj.filters` | Add `LapTrace.h` |
| `tests/telemetry-tests.vcxproj` | Add `LapTrace.h` |
| `tests/telemetry_tests.cpp` | Lineup suite |
| `tests/smoke.ps1` | Simulated laps; `lineup` case; one step each in `menu` and `choices` |
| `tests/sim-pc.ps1` | Allow `lineup` |
| `tests/sim-pc.sh` | Allow `lineup` |
| `README.md` | Lined up, the reasons for live, and that teammates must update |
| `installer/README.txt` | The same, short |
| `CLAUDE.md` | `LapTrace.h`, the source rule, the setting, the case |

### Deleted Files

None.

## Implementation Details

### LapTrace.h

**Pattern to follow**: `StackLayout.h` (header-only, no dependencies, tested)

```cpp
static const int LAP_BINS = 8000;   // 3 m on the Nordschleife with 24h layout, under 1 m on most tracks

// Samples by track position. Each pass overwrites the one before, so a lookup returns the most recent one.
class LapTrace
{
public:
    // `t` in seconds, any clock that only moves forward. Returns whether this continues the previous
    // sample (normal driving forward); if so, the positions in between are filled in.
    bool add( float pct, const RowData& d, double t );
    bool at( float pct, RowData& out ) const;   // false where the car hasn't been
    void clear();
};
```

- Step from the previous sample: `d = pct - prev`, moved into (-0.5, 0.5] so it wraps at the line. It *continues* when `0 <= d`, `0 < dt <= 0.25` and `d / dt <= 0.15` laps per second. The quickest real laps take over 10 s, so this leaves room; 0.25 s bridges four lost packets at 20 Hz.
- When it continues, fill every bin after the previous sample's up to and including this one by linear interpolation. Otherwise write only this sample's own bin. Nothing is made up across a tow, reset, long loss or driving backwards.
- Interpolating a `delta` or `extra` between a known and an unknown value gives the unknown one.
- Bin index: `min( LAP_BINS - 1, (int)( pct * LAP_BINS ) )`. `add()` and `at()` return false for anything outside `0 <= pct < 1`, NAN included.
- Allocate on the first `add()`. A trace is about 300 KB; peers without positions cost nothing.
- `at()` returns the bin's value without interpolation: a bin is at most 3 m.

**Feedback loop**:
- **Playground**: a `suite lineup` block in `tests/telemetry_tests.cpp` with one failing check
- **Experiment**: 20 and 60 Hz laps; wrap at the line; the measured reset at 1/60 s and 1/20 s; gaps of 0.2 and 0.3 s; standing still; reversing
- **Check command**: `tests/sim-pc.sh unit`

### Feeding the trace

- `peerAccept()` updates the trace when the accepted packet is driving and `lap.valid`: clear it first if the track differs from the previous valid one, then `add( pct, data, ts / 1e6 )`. Use the **sender's** `ts`, not the arrival time, so network jitter doesn't matter. It can jump back when the sender restarts; `dt <= 0` simply doesn't continue.
- Keep the trace when the teammate stops driving. `Peer` is copied in a few places: make sure the trace isn't copied every frame.

### Choosing the row's data

```cpp
enum class RowSource
{
    None,           // not driving, or not heard from within the last second
    Live,           // Lined up is off, or this is the user's own relayed data
    LinedUp,
    NotHereYet,     // lined up, but the teammate hasn't been at this spot
    LiveNoSpot,     // the user is on pit road, out of the car, or has no position; or the teammate's packets have `inputs` but no `lap`
    LiveOtherTrack,
    LiveOldVersion  // the teammate sends neither `inputs` nor `lap`
};
RowSource rowSource( const Peer* p, const LapPos& mine, bool linedUp, RowData& out, SlipGeom& geom );   // pure
```

- `mine` is `team_myLapPos()` while the user is on track, otherwise invalid. **On pit road it counts as no spot**: in the pit stall the position doesn't change, so a lined-up row would freeze.
- For a teammate on pit road nothing changes: their trace holds what they did there.
- Geometry is always the peer's latest.
- The user's own name ignores the toggle: "my relayed data" is a connection check and always live.
- Places with `who` = `me` always read the current local data.

### Overlay rows

- Label suffix: LinedUp, Live and None add nothing. LiveNoSpot " (live)". LiveOtherTrack " (live, other track)". LiveOldVersion " (live, needs the new version)". NotHereYet " (not here yet)", with neutral samples.
- When a graph's data itself needs the new version, phase 1's "(needs the new version)" text is used once, not twice.
- Never leave lined-up curves beside live ones: `Trace` remembers whether its last sample was lined up (LinedUp or NotHereYet) or live, and starts a new history when that changes. None doesn't count as a change, so a short dropout doesn't wipe the row.

### The setting

- `lined_up` in the place's section: `"off"` means off; anything else or missing means on. So it starts on for new rows and for rows carried over, with nothing to migrate.
- `{"cmd":"lineUp","place":"above1","on":false}`; valid only for a known place and a bool. Ignored, and logged, for a place without a teammate.
- A `place` command that changes the driver removes `lined_up`; one that only changes the graph keeps it.
- Menu: in the place's submenu, after a separator, "Lined up" with a check mark, only when the place shows a teammate other than the user's own relayed data.
- Window: a "Lined up" checkbox in the same cases, and one line of help: "Lined up shows the same spot on track as your own graph". Restrict existing selectors so the checkbox doesn't disturb them.

### Smoke test

**Pattern to follow**: `Test-Places`

- One shared clock and lap for both simulators: an **8 s** lap (0.125 laps per second, under the 0.15 limit), a position offset per driver, and a marked stretch from 0.40 to 0.50 with high `VelocityY` and full brake; low elsewhere.
- `FakeSim.SetLapping( true )` updates `LapDistPct`, `VelocityY` and `Brake` in its timer. By default `LapDistPct` stays -1, so other cases stay live. `FakeRelay.DriveLap( name, offset )` sends `inputs`, `lap` and a **real `ts`** in microseconds (it is always 1 today).
- `Test-LineUp`, scroll speed 1, window 400 wide (about 6.7 s of history; the label suffixes can't be told apart at 200), the teammate half a lap behind, their slip below the user's row and their brake below that, no `lined_up` setting:
  1. After more than a lap and a half, wait until the marked stretch is fully visible in the user's row. Its center column in both teammate rows is within 8 px.
  2. Switched off from the menu: at the same moment, the slip row doesn't have the stretch within 40 px of the user's. Switched on again from the window.
  3. On pit road, then off track: the row keeps moving and its label changes.
  4. The teammate switches to `Drive( name, 2 )` (no position): the row moves and its label differs from step 3.
- Add a `[Win]` helper that returns the center column of a line above half height, or -1.
- Keep it under 80 s.

**Feedback loop**: `tests/sim-pc.sh smoke lineup`, and once with `SMOKE_FORCE_FAIL=1`.

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`)

Print `suite lineup: ok` only if none of its checks failed. The acceptance command looks for exactly that text.

- A 20 Hz lap: `at()` anywhere returns values within one sample of the true ones, for slip, brake and delta
- A second, different lap replaces the first; ahead of the car the older one remains
- Wrap: 0.998 -> 0.002 fills the bins on both sides and nothing else
- The reset sequence at 1/60 s and 1/20 s fills nothing between; 0.2 s gap filled, 0.3 s not; `dt` of 0 and negative; reversing; standing still
- pct of -1, 1 and NAN rejected by `add()` and `at()`
- `peerAccept()`: a track change clears the trace; a not-driving packet keeps it
- `rowSource()`: every value of `RowSource`, including another layout of the same track and the user on pit road
- `lineUp` command: valid, unknown place, `on` not a bool; `lined_up` kept on a graph change and removed on a driver change

### Integration Tests

`tests/sim-pc.sh smoke lineup`, and all cases from phase 1.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Teammate on an old version | Live, and the label says so |
| `LapDistPct` missing or out of range | No `lap` sent; the user's teammate rows are live |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| LapTrace | Invented curve | Tow, reset, packet loss | Misleading comparison | Rate and gap limits |
| Lined-up row | Switches between this lap and the last | Teammate side by side with the user | Short jump in the curve | Accepted; both are real passes |
| Peer trace | Wrong track | Teammate changes session | Wrong corners | Cleared on track change |
| Row history | Mixed curves | Toggle or fallback mid-lap | Misread graph | New history on change |
| Performance | Frame drops | Copying a trace per frame | Stutter | Look up by reference |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit | grep 'suite lineup: ok'
tests/sim-pc.sh smoke lineup
for c in places graphs menu choices toggles; do tests/sim-pc.sh smoke $c || break; done
```

The smoke cases need John logged in on the Sim PC, with iRacing and the app closed. If they refuse to start, report that; never stop a process the tests didn't start.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
