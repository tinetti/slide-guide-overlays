# Implementation Spec: Telemetry Rows - Phase 1 (Places and graphs)

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

Today the config maps each teammate's name to above or below, and every row is a slip graph. This phase replaces that with four fixed **places** around the user's own slip graph. Each place is off, or shows one **graph** for one **driver**.

- `StackLayout.h` already calculates the window and VR panel from the number of rows above and below. It doesn't change, and neither do the saved position and size.
- The slip row keeps `drawRow()`. The eight other graphs share one small function that turns a sample into up to three normalized values, and one function that draws them.
- A new header, `Rows.h`, holds everything pure: the sample, the graphs, places, and the carry-over. No iRacing, config or overlay dependencies, like `StackLayout.h`, so the unit tests can exercise it.
- Packets get two optional objects, `inputs` and `lap`. `lap` is only sent and decoded here; phases 2 and 3 use it. The relay forwards packets verbatim: don't touch `relay/`.
- The overlay menu becomes generic: the main thread hands over finished entries, each with its own command string, and the window thread only shows labels and queues the chosen string. Phases 2 and 3 add entries without touching that thread.

All rows are live in this phase.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **One driver per graph** - rejected: two drivers sharing a graph by color, back to back, or as balance lines. John found every mockup too confusing.
- **Four fixed places** - rejected: any number of rows that can be reordered. The order is exactly what was chosen, with no add, remove or drag controls.
- **Each place takes any data and any driver** - rejected: a switch per kind of data, or ready-made layouts. Neither allows Pauly's slip with Austin's brake.
- **Inputs as one graph and as throttle, brake and steering alone** - rejected: combined only.
- **Extra old rows move to a free place on the other side** - rejected: promising that every old row carries over. A side can hold any number of rows today.
- **New behavior gets new test cases, one command per check** - rejected: extending the old case. It passes today, so it would prove nothing.
- **Send lap time and pit status in packets from phase 1** - rejected: position and track only. Teammates would have to update twice.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit test executable for `Rows.h`, the codec and the messages; `tests/sim-pc.sh smoke places` and `smoke graphs` for the real window; `ui/panel.html` opened in a normal browser for the page.

**Why this approach**: places, scaling and packets are pure logic. Only drawing and the menu need the real window.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Rows.h` | `SlipInputs`, `SlipGeom` (moved from `TeamTelemetry.h`), `RowData`, `LapPos`, graphs, places, carry-over |

### Modified Files

| File Path | Changes |
| --- | --- |
| `TeamTelemetry.h` | Includes `Rows.h`; `Packet::data`, `Packet::lap`; `team_row()` replaces `team_driver()`; `localRowData()`, `team_myLapPos()`; `sampleRowData()` |
| `TeamTelemetry.cpp` | Encode, decode and send `inputs` and `lap` |
| `iracing.h` | `Session::trackName` |
| `iracing.cpp` | Parse `WeekendInfo:TrackName:` |
| `PanelMessages.h` | `Place` command replaces `Stack`; places and drivers in `PanelState` |
| `PanelMessages.cpp` | The same |
| `ControlPanel.h` | Generic `MenuEntry` replaces `StackMenuItem` |
| `ControlPanel.cpp` | `showStackMenu()` shows the generic menu |
| `main.cpp` | Carry-over at startup, `Place` command, state, own-name change |
| `OverlaySlipAngleFrontRear.h` | Rows from places, graph drawing, labels, menu entries |
| `ui/panel.html` | Four places with driver and graph; sample state |
| `iron.vcxproj` | Add `Rows.h` |
| `iron.vcxproj.filters` | Add `Rows.h` |
| `tests/telemetry-tests.vcxproj` | Add `Rows.h` |
| `tests/telemetry_tests.cpp` | Places suite; updated calls |
| `tests/smoke.ps1` | More simulated data; `places` replaces `stack`; new `graphs`; updated `menu`, `choices`, `move` |
| `tests/sim-pc.ps1` | Allow `places` and `graphs`, remove `stack` |
| `tests/sim-pc.sh` | The same |
| `README.md` | Places and graphs |
| `installer/README.txt` | The same, short |
| `CLAUDE.md` | `Rows.h`, places, packet fields, the menu, the cases |

### Deleted Files

None.

## Implementation Details

### Rows.h: sample and position

**Pattern to follow**: `StackLayout.h`

```cpp
struct RowData
{
    SlipInputs  slip;
    bool        extra = false;              // the fields below are known (false: a teammate on an older version)
    float       throttle = 0, brake = 0;    // 0..1
    float       lat = 0, lon = 0;           // LatAccel, LongAccel, m/s^2
    float       delta = NAN;                // LapDeltaToBestLap in s; NAN = iRacing has no valid one
};

// Where a car is on which track. Invalid when iRacing gives no position, or the sender's version doesn't send one.
struct LapPos
{
    bool        valid = false;
    float       pct = 0;        // 0 <= pct < 1, from the start line
    std::string track;          // WeekendInfo:TrackName, includes the layout; not empty when valid
    float       lastLap = 0;    // LapLastLapTime in seconds; 0 = none
    bool        onPit = false;
};
```

### Rows.h: graphs

| Id | Menu label | Lines | Scale (bottom to top) |
| --- | --- | --- | --- |
| `slip` | Slip angle | existing drawing | existing `max_angle_deg` |
| `inputs` | Inputs | throttle, brake, steering | 0 to 1; steering as below |
| `throttle` | Throttle | throttle | 0 to 1 |
| `brake` | Brake | brake | 0 to 1 |
| `steering` | Steering | steering | -180 to 180 degrees |
| `speed` | Speed | length of (vx, vy) | 0 to 89.4 m/s, labelled "0-200 mph" or "0-320 km/h" from `ir_DisplayUnits` (0 = imperial) |
| `g` | G-forces | sideways, forward | -3 to 3 G (9.81 m/s^2) |
| `delta` | Lap delta | delta | 2 s slower to 2 s faster: up is faster |
| `yaw` | Yaw rate | yaw rate | -60 to 60 degrees per second |

```cpp
// Values 0 (bottom) to 1 (top) of a graph's lines for one sample; NAN where there is no value. Returns how many lines (1 to 3).
int graphValues( const std::string& graph, const RowData& d, float out[3] );    // not for "slip"
```

- Clamp to 0..1. Steering: a left turn (positive `SteeringWheelAngle`) goes up; say so in the README.
- `delta` compares with that driver's **own** best lap; the README says so.

### Rows.h: places

```cpp
static const char* const PLACE_IDS[4] = { "above2", "above1", "below1", "below2" };     // top to bottom; the user's own row is in the middle

struct Place
{
    std::string graph;          // graph id; empty = off
    std::string who;            // "me" or "mate" ("reference" comes in phase 3)
    std::string name;           // mate: UTF-8, 1 to 128 bytes. The user's own name = their data as echoed by the relay
};
Place placeFromConfig( const std::map<std::string,std::string>& section );  // off for anything invalid
std::array<Place,4> carryOver( const std::map<std::string,std::string>& stacked, std::vector<std::string>& dropped );
```

- Config: one section per place, `Place_above2` and so on, with string values `graph`, `who`, `name`. Read with `g_cfg.getStringMap()`, which tolerates a wrong type and adds nothing.
- Off removes the place's keys.
- `carryOver()`: names marked above and below, each in name order (as `std::map` gives them). Today's order on screen is top to bottom in name order, so two above become `above2`, `above1`, one above becomes `above1`; below fills `below1`, then `below2`. With more than two on a side, the first two in name order stay; the rest go to free places on the other side, nearest first; whatever is left goes to `dropped`.
- At startup, right after `g_cfg.load()`: if `StackedTeammates` has valid entries and no `Place_*` section has a graph, write the places as `slip`/`mate`, remove the old keys, save once, and log each dropped name. This runs once by nature because the keys are gone.
- When the user's own name changes, `main.cpp` today moves their entry. Keep that behavior for places with `who` = `mate` and the old name.

**Feedback loop**:
- **Playground**: a `suite places` block in `tests/telemetry_tests.cpp` with one failing check
- **Experiment**: carry-over with 0, 1, 2, 3 on one side, 3+2, 5 on one side; values `left`, 129-byte and empty names; each graph at its minimum, middle, maximum and beyond
- **Check command**: `tests/sim-pc.sh unit`

### Packets

**Pattern to follow**: `encodeBody()` / `decodePacket()`

Optional, top level, only while driving:

```json
"inputs": { "throttle": 0.8, "brake": 0, "lat": 12.1, "lon": -3.4, "delta": -0.213 },
"lap": { "pct": 0.4312, "track": "roadamerica 2026 full", "last": 129.241196, "pit": false }
```

- `delta` is left out unless `ir_LapDeltaToBestLap_OK` is true. NAN must never reach picojson.
- Whatever these objects look like, the packet itself stays valid, unless picojson can't parse a number in it (see Error Handling). `extra` is true only if throttle, brake, lat and lon are all finite numbers. `lap.valid` only if `pct` is a number with `0 <= pct < 1` and `track` is a string of 1 to 64 bytes. `last` and `pit` default to 0 and false; a negative or non-finite `last` counts as 0.
- `team_myLapPos()` reads `ir_LapDistPct`, `ir_session.trackName`, `ir_LapLastLapTime` and `ir_OnPitRoad`. Invalid if the variable is missing, out of range, or the track name is empty or over 64 bytes. Replace bytes outside printable ASCII in the track name with `_` once, when parsing it. Clear it before parsing.
- `localRowData( RowData& )` reads the user's own data. The overlay's own rows and `sendPacket()` both use it, so both see the same values. The user's own rows never depend on the relay or on `team_key`.
- Both objects are part of the fixed body, so the existing rule holds: only `General.team_vars` are dropped to stay within 1200 bytes. Test that the largest fixed body (32 four-byte characters in the name, 64 in the track) fits.
- `echoAccept()` copies the sent packet, so "my relayed data" gets every graph for free.

### Overlay rows

**Pattern to follow**: `drawRow()`, `drawTeammateRow()`, `drawNetworkHeader()`

- `onConfigChanged()` reads the four places. Build the list of visible rows once there; `onUpdate()`, `buttonRect()` and `getStack()` all use the same rule: a side's count is its places that are on. If only `above2` is on, there is one row above.
- `canEnableWhileNotDriving()`: true when any place shows a **mate**. The user's own data alone doesn't keep the overlay up.
- Each place has its own `Trace`. Start a new history when its graph, driver or name changes; keep it on other config changes. Give `Trace` three value lines for the non-slip graphs, resized with the rest in `resizeHistory()`.
- Slip rows go through `drawRow()` unchanged. Other graphs use a new `drawGraphRow()` with the same scroll speed, line thickness, right edge, clip and transform. Skip NAN samples by starting a new figure. Draw a centerline for the graphs that go below zero.
- Colors: throttle green (0.38, 0.91, 0.31) and brake red (0.93, 0.03, 0.13) as in iRon's inputs graph, steering white at 0.6. Sideways G and single-line graphs use `COLOR_FRONT_SLIP`, forward G uses `COLOR_REAR_SLIP`. Constants in the class, no new settings. In `inputs`, draw brake with a translucent fill under it, so it differs from throttle by more than color.
- Label on every added row, in the existing header: "Pauly - Brake", "Me - Speed 0-200 mph", "Me - G +/-3, side orange, forward blue". The network icon only for mates; give `drawNetworkHeader()` a parameter. "(relay)" stays for the user's own echo.
- Without data: a mate who isn't driving keeps a flat row with a dimmed label, as today. A driving mate with `extra` false on a graph that needs it (inputs, throttle, brake, G, delta) shows a flat row labelled "Pauly - Brake (needs the new version)". Slip, steering, speed and yaw work with older versions. Delta NAN: label "(no best lap yet)".
- In Move & resize without live data, rows show `sampleRowData( t )`: `sampleSlipInputs( t )` plus slowly varying throttle, brake, G and delta.
- Never call `CreateTextFormat` more often than now per row; reusing one format across rows is welcome.

### Menu

**Pattern to follow**: `showStackMenu()` in `ControlPanel.cpp`

```cpp
struct MenuEntry
{
    std::string label, command;             // command: JSON queued when chosen. No command and no children: a disabled line
    bool        checked = false, radio = false, separatorBefore = false;
    std::vector<MenuEntry> children;
};
void panel_showStackMenu( const std::vector<MenuEntry>& menu );
```

```
Top row             >  Off
Above my graph      >  Me               >  Slip angle, Inputs, Throttle, ... Yaw rate
Below my graph      >  Austin           >  (the same nine)
Bottom row          >  Pauly            >
                       My relayed data  >
```

- Each leaf is a complete command, so one trip sets a place. The current graph is marked under the current driver; Off is marked when the place is off.
- Command ids count leaves from 1 in one flat list across all levels. The window thread keeps the `&` escaping and otherwise treats everything as opaque.
- Drivers: "Me", then names heard from and names saved in any place, sorted, then "My relayed data" if the own name is known. Rework `stackEntries()` into this; keep its filtering of bad names.
- When team sharing isn't set up, or nobody was heard from, append the existing disabled line under the drivers.

### Command and state

- `{"cmd":"place","place":"above1","graph":"brake","who":"mate","name":"Pauly"}`; `{"cmd":"place","place":"above1","graph":"off"}`. Validate all of it: known place, known graph or `off`, `who` is `me` or `mate`, `name` required for `mate` (1 to 128 bytes) and ignored for `me`.
- `placeCommandJson()` replaces `stackCommandJson()`, with the same escaping.
- `main.cpp` sets or removes the keys, then the shared save and `handleConfigChange()`.
- State: `"places":[{"id":"above2","graph":"","who":"","name":""}, ...]` and `"drivers":[{"who":"mate","name":"Pauly","label":"Pauly"}, ...]`, replacing `stack`.

### Management window

- Replace the Teammates radios with a "Graphs" section: four rows in screen order with a marker for "My slip angle" in the middle. Each row has a Driver select (Off, Me, teammates, My relayed data) and a Graph select (the nine), hidden while Off. Choosing a driver for an empty place starts with slip angle.
- Native `<select>` with a real `<label>`. Keep `sendOnChange()`, and the rule that new state never rebuilds or overwrites a control that has the focus. Rebuild options only when the list of drivers changes.
- `textContent` only for names. Keep the line that says which teammate is driving. Update the browser sample state.

### Smoke tests

**Pattern to follow**: `Test-Stack`, `Test-Menu`, `Test-Choices`

- `FakeSim`: add `Throttle`, `Brake`, `LatAccel`, `LongAccel`, `LapDeltaToBestLap` (float), `LapDeltaToBestLap_OK` (bool) and a method to set one variable or make it swing. Also publish `LapDistPct` (-1), `LapLastLapTime` (0) and `OnPitRoad` (false) and `TrackName` in the YAML, so phases 2 and 3 don't change the layout again. There is room for 21 variables and 768 bytes of YAML. Keep offsets aligned and raise the row length in the header (now 20).
- `FakeRelay`: `Drive( name, swing )` stays the older-version packet. Add `DriveData( name, channel, swing )`, which sends `inputs` with one channel swinging.
- `Test-Places` replaces `Test-Stack` and keeps its checks (rows follow only their own teammate, off-track behavior, Move & resize, long names, session end), on places. Adds: order as chosen, only `above2` on gives one row, and starting with an old `StackedTeammates` of three above and one below shows four rows, writes the places, and survives a restart.
- `Test-Graphs`: for the user (from `FakeSim`) and for a teammate (from `FakeRelay`), for each of the nine graphs: the row moves when its data swings, and stays still when another channel swings. Use two places at once and short histories (scroll speed 8, width 200) to stay fast. One check that an older-version teammate's brake row is flat and its label differs.
- `Test-Menu` and `Test-Choices`: same checks as today, on the new menu and page. `Select-Position` becomes a helper that walks a path of labels.
- `verify.mjs` gives each command 120 s including the sync and build, so keep every case **under 80 s**. Split a case only if it can't be made faster, and then update the contract's command too.
- Print `suite places: ok` from the unit tests only if none of that suite's checks failed; the acceptance command looks for exactly that text.

**Feedback loop**: `tests/sim-pc.sh smoke places`, then `graphs`, `menu`, `choices`; once with `SMOKE_FORCE_FAIL=1` to prove failures are reported.

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`)

- `placeFromConfig()`: valid, unknown graph, unknown `who`, mate without a name, 129-byte name, empty section
- `carryOver()`: the cases listed above
- `graphValues()`: every graph at minimum, middle, maximum, beyond, and delta NAN
- Packets: round trip with both objects; without them (older version) still accepted with `extra` and `lap.valid` false; each field missing, a string, or out of range; `delta` left out; largest fixed body fits; `team_vars` dropped first
- Commands: every valid form and each invalid one; `placeCommandJson()` parses back for names with quotes, backslashes and control characters
- Drivers list: heard from, saved only, own name last, bad names left out

### Manual Testing

None in this phase; the contract's walkthrough comes after phase 3.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Malformed `inputs` or `lap` | Ignore the object, keep the packet |
| A number picojson can't parse, like `1e999`, anywhere | Reject the packet: picojson throws |
| A `slip` or `geom` number that doesn't fit in a float | Reject the packet, as when it is missing |
| Invalid place in config.json | That place is off |
| Invalid command | Logged and ignored, as today |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Carry-over | Rows lost | More than four stacked | Missing rows | Logged; documented limit |
| Carry-over | Runs again | Old keys left behind | Overwrites choices | Only when no place is set, and keys are removed |
| Layout | Own row jumps | Row count and window size disagree for a frame | Flicker | Same single rule for counts everywhere, as today |
| Graph row | Old curve under a new label | Place changed | Misread graph | New history on change |
| Menu | Wrong command | Ids across nested levels | Wrong place changed | One flat list; `menu` smoke case |
| Packet | Too large | Long name and track | Not sent | Tested largest body |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit | grep 'suite places: ok'
tests/sim-pc.sh smoke places
tests/sim-pc.sh smoke graphs
tests/sim-pc.sh smoke menu
tests/sim-pc.sh smoke choices
for c in toggles status window settings move; do tests/sim-pc.sh smoke $c || break; done
tests/sim-pc.sh installer
```

The smoke cases need John logged in on the Sim PC, with iRacing and the app closed. If they refuse to start, report that; never stop a process the tests didn't start.

## Rollout Considerations

- Don't hand out an installer yet: phase 3 is the release.
- Old and new versions understand each other's packets.
- Rollback: the previous version ignores the places, so its stack is empty and has to be chosen again.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
