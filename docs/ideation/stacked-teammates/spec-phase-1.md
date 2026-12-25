# Implementation Spec: Stacked Teammates - Phase 1

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

The user's slip overlay (`OverlaySlipAngleFrontRear`) draws extra rows above and below its own graph, one per stacked teammate, in the same window. In this phase the stack is set by editing `config.json`; phase 2 adds the menus.

Prerequisite: the whole management window (branch `feat/management-window`, PR #9, both of its phases) is in this branch. It provides `tests/sim-pc.sh`, `tests/smoke.ps1`, `ControlPanel`, `PanelMessages`, `Config::setString`, and moving sample data in Move & resize (`sampleSlipInputs`, `m_showingSample`). This spec was first written before its phase 2 existed and corrected on 2026-12-25; line numbers may have moved, so read the committed code.

**Order matters.** Build the simulated iRacing session in the smoke tests first and prove it brings up the overlay in today's app. If it can't be made to work, stop and report: `smoke stack` and `smoke menu` both depend on it.

The central rule: **saved position, size and VR height always describe the user's own row.** The full window and VR panel are calculated from that row plus the stack, and never saved.

The separate Teammate overlay (`OverlaySlipAngleRemote`) still exists after this phase, so its management window switch keeps working. Phase 2 removes both.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Draw stacked teammates in the user's own overlay window** - rejected: two windows snapped together. Only one overlay can publish to VR, and one window can't drift apart.
- **Several teammates, each with their own setting** - rejected: one teammate at a time. User choice.
- **Keep the overlay up outside the car while someone is stacked** - rejected: hide it with the user's own graph. Would remove the ability to watch a teammate's stint.
- **Idle teammates keep a flat row** - rejected: shrink the overlay until they drive. The overlay shouldn't change size by itself during a race.
- **Keep the user's own relayed data as an entry** - rejected: drop it. The user wants to check the connection without a teammate online.
- **Save one position per teammate, with rows in name order** - rejected: separate above and below lists. Two lists allow a teammate to be in both.
- **Tests simulate an iRacing session through its shared memory** - rejected: a test-only switch in the app. It would skip the real rules for when overlays appear.
- **Remove the separate overlay in phase 2, together with its switch** - rejected: remove it in phase 1. That would leave a switch that does nothing.
- **Stack offsets are calculated and never saved** - rejected: save the full window size as today. A stacked height would become the base size.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit` for layout and data lookup; `tests/sim-pc.sh smoke stack` for the window.

**Playground**: the Sim PC, through the smoke runner with the simulated session.

**Why this approach**: the math can be tested without a window; the drawing can't.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `StackLayout.h` | Pure functions: window rectangle and VR placement from the user's row and the stack |

### Modified Files

| File Path | Changes |
| --- | --- |
| `OverlaySlipAngleFrontRear.h` | Per-row trace data, drawing one row, reading the stack |
| `OverlaySlipAngleRemote.h` | Always an empty stack, so it doesn't inherit rows |
| `Overlay.h` | `virtual void getStack( int& above, int& below ) const` (default 0, 0) |
| `Overlay.cpp` | Use `StackLayout.h` when placing, saving and publishing |
| `TeamTelemetry.h` | `peerByName`, `team_driver`, `team_names` |
| `TeamTelemetry.cpp` | Define them |
| `Config.h` | `getStringMap`, `remove` (`setString` already exists) |
| `Config.cpp` | Define them; fix `getStringVec` |
| `iron.vcxproj` | Add the header |
| `iron.vcxproj.filters` | Add the header |
| `tests/telemetry_tests.cpp` | Layout, lookup and config tests |
| `tests/telemetry-tests.vcxproj` | Anything the new tests need |
| `tests/smoke.ps1` | Simulated session, fake relay with several senders, window capture, `stack` case |
| `tests/sim-pc.sh` | Accept `stack` |
| `tests/sim-pc.ps1` | Accept `stack` |

## Implementation Details

### Simulated iRacing session (do this first)

**Pattern to follow**: the `Win` helper class in `tests/smoke.ps1`; layouts in `irsdk/irsdk_defines.h` (`irsdk_header`, `irsdk_varHeader`, `irsdk_varBuf`).

A C# class inside `smoke.ps1`:

1. Create the mapping `Local\IRSDKMemMapFileName` and the event `Local\IRSDKDataValidEvent`. Fail if the mapping already exists.
2. Write the header (`ver` 2, `status` connected bit, one buffer), a minimal session YAML, and variable headers for the values `ir_tick()` and the slip overlay read: at least `IsOnTrackCar`, `IsOnTrack`, `VelocityX`, `VelocityY`, `YawRate`, `SteeringWheelAngle`. DRIVING needs both `IsOnTrack` and `IsOnTrackCar` (`iracing.cpp:569`).
3. A background timer raises `tickCount` and sets the event about 60 times a second. The client drops the connection after 30 s without new ticks (`irsdk_utils.cpp:62`).
4. `SetOnTrack( bool )` switches between DRIVING and CONNECTED. Dispose always runs, including on failure.

Another iRacing tool running on the Sim PC may react to the fake session. That is accepted; note it in the script.

**Feedback loop**:
- **Playground**: the unmodified app.
- **Experiment**: on track shows an `overlay` window; connected hides it; ending the session hides it.
- **Check command**: `tests/sim-pc.sh smoke stack`

### Saved stack

A config section holding one value per teammate:

```json
"StackedTeammates": { "Pauly": "below", "Austin": "above" }
```

- `getStringMap( component )` returns the string entries of a section and skips anything that isn't a string. Values other than `above` and `below` count as off.
- "Off" removes the key.
- Rows on each side are in name order (`std::map` order), top to bottom.
- `getStringVec` (`Config.cpp:181`) sizes the result and then appends, giving one blank per entry. Remove the size argument.

### Layout (`StackLayout.h`)

```cpp
struct RowRect { int x, y, w, h; };
RowRect     stackWindow( RowRect row, int above, int below );   // row -> whole window
RowRect     stackRow( RowRect window, int above, int below );   // whole window -> row
VrPlacement stackVr( const VrPlacement& row, float rowPxW, float rowPxH, int above, int below );
```

- `stackWindow`: `y - above * h`, height `h * (above + 1 + below)`.
- `stackRow`: `h = window.h / rows` (integer, at least 30), `y = window.y + above * h`.
- `stackVr`: with no stack, return the input unchanged. Otherwise row height in meters is `heightM` if above 0, else `widthM * rowPxH / rowPxW`. Total height is that times the row count. OpenXR places a quad by its center, so move the center by `rowHeight * (above - below) / 2` along the panel's up direction. From `placementOrientation` (`xr_layer/layer.cpp:484`), up is `( -sin p * sin y, cos p, -sin p * cos y )` for pitch `p` and yaw `y`.

In `Overlay.cpp`:

1. `configChanged` reads the row from config and passes `stackWindow` to `setWindowPosAndSize`.
2. `saveWindowPosAndSize` converts back with `stackRow` before saving.
3. `update` publishes `stackVr( m_vrPlacement, ... )`. `nudgeVr` keeps editing the row's own values; where it pins the height from the window's aspect ratio, use the row's height, not `m_height`.

No VR layer change is needed: a new texture size already starts a new generation.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp`, tests first.
- **Experiment**: 0/0, 1/0, 0/1, 2/1 rows; `stackRow( stackWindow( r ) ) == r`; the user's row center in VR is unchanged for pitch 0, 20 and 90, yaw 0 and -30, automatic and fixed height; a window height that doesn't divide evenly.
- **Check command**: `tests/sim-pc.sh unit`

### Teammate data

```cpp
const Peer* peerByName( const PeerTable& peers, const Peer& self, const std::string& myName, const std::string& name, double now ); // null unless driving within the last second
bool        team_driver( const std::string& name, SlipInputs& in, SlipGeom& geom );
std::vector<std::string> team_names();   // heard from this session, plus my own name; sorted
```

`name == myName` returns the user's own echoed data (`g_self`). Reuse `isDriving`.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp`, tests first.
- **Experiment**: two teammates driving at once, one idle, one stale by more than 1 s, own name, unknown name.
- **Check command**: `tests/sim-pc.sh unit`

### Drawing rows

1. Move the three history vectors and last values into a `Trace` struct. The user's row keeps one; stacked rows live in a `std::map<std::string, Trace>` that drops names no longer stacked.
2. Split `onUpdate` into a function that draws one row from its trace, inputs, top offset and height. Use a Direct2D translation and an axis-aligned clip so rows can't draw over each other, and reset both afterward. The existing path, zone and color code stays the same.
3. All rows use the user's own colors, scroll speed and thresholds, and the teammate's geometry from the packet.
4. Teammate rows show the network icon and name (move the drawing code from `OverlaySlipAngleRemote::drawHeader`). With no data, dim both to 40% and draw a flat line. The user's own relayed row is labeled "{name} (relay)".
5. Draw a thin line between rows in the centerline color.
6. The stack is read in `onConfigChanged`, not every frame. `getStack` must also be right before that call, because `configChanged` places the window first: read the stack from `g_cfg` there.
7. `canEnableWhileNotDriving()` returns true while anyone is stacked. The `enabled` setting still hides everything.
8. Keep the sample data in Move & resize: a row without live data shows the moving sample, for the user's row and stacked rows alike. The "never leave sample curves beside real data" reset (`m_showingSample`) becomes per row, so it belongs in `Trace`. A teammate row keeps its own name while it shows the sample.
9. When the car isn't on track, `readInputs` returns false so the user's own row is flat. Use the DRIVING rule from `ir_tick()` (`iracing.cpp:569`): both `ir_IsOnTrack` and `ir_IsOnTrackCar`.

**Feedback loop**:
- **Playground**: `smoke stack`.
- **Experiment**: none, one above, one below, both, then none again.
- **Check command**: `tests/sim-pc.sh smoke stack`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `stackWindow`, `stackRow`, `stackVr`, `peerByName`, `getStringMap`, `getStringVec`, `remove` |

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | Case `stack` |

Seed a small, fast overlay so the history fills in about a second: 200 px wide, `scroll_speed` 8, an opaque `background_col`, placed mid-screen. Seed a throwaway key and a local fake relay, as `status` does. Never use the real key.

1. Not stacked: window is one row at the saved place.
2. Edit `config.json` to stack A above and B below: window is three rows; the user's row has the same top, width and height.
3. Vary only A's data: A's row changes, B's and the user's don't. Then the same for B. Capture from the screen (`CopyFromScreen`) or with `PrintWindow`; keep the mouse away.
4. Set the session to connected: the window stays.
5. Resize with `SetWindowPos` in Move & resize: the saved height is one row, not three.
6. Remove both: original size and place. With the session only connected, the window then disappears.

### Manual Testing

None in this phase. The VR look is covered by John's walkthrough.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| `StackedTeammates` holds a wrong type or unknown value | Ignore that entry |
| A stacked teammate has never been heard from | Flat, dimmed row |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Layout | Row height grows on every save | Saving the full height | Overlay gets taller each time | `stackRow` before saving; smoke step 5 |
| Layout | Row off the top of the screen | Overlay near the top, teammate above | Teammate hidden | Accepted in the contract; README says to drag it down or choose Below |
| Rows | Stale data shown as live | Packets stop | Misleading graph | One-second rule in `isDriving`, then flat |
| Rows | Too slow | Many rows on a wide overlay | Lower frame rate | Accepted: teams are small. Existing drawing cost is per row |
| Own entry | Left behind after a rename | User changes `team_name` | Flat row under the old name | Accepted: it stays in the menu and can be turned off |
| Smoke | Session outlives the test | Script crash | Other tools think iRacing runs | The mapping dies with the process |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke stack
tests/sim-pc.sh smoke toggles
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke window
tests/sim-pc.sh smoke settings
tests/sim-pc.sh smoke move
```

There is no linter or CI in this repo. The phase commit body must include `docs/ideation/stacked-teammates/spec-phase-1.md`.

## Rollout Considerations

- **Rollback plan**: revert the branch. Older builds ignore the new config section.
