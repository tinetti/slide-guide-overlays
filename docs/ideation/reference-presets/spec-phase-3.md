# Implementation Spec: Reference Presets - Phase 3: Team presets

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Teammates' packets get two more values: the car and the incident count. The recorder that each teammate already has then marks their laps like the user's own. Finished laps go to the store, which keeps a team best lap, a team optimum and one optimum per teammate.

Team laps are kept in memory only. After a restart, team best and team optimum start from the user's own session laps, which are on disk, and teammates' laps are added as they come in.

Older versions don't send the new values. Their rows keep working, but their laps don't count here. So the team presets work fully only once every teammate has installed the release.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Team optimum only from cars like the user's; team best and one teammate's optimum from any car** — rejected: any car everywhere. John wants to compare cars, which works with one driver's lap but not with a mix.
- **Teammates' laps count whichever iRacing session they are in, from what this PC received in the user's session** — rejected: only teammates in the same iRacing session. They often practise in separate ones.
- **Leave out the whole lap after an incident** — rejected: only that corner.
- **An empty preset shows session optimum, then my best lap** — rejected: a flat panel.
- **Team all-time optimum** (future) — teammates' corners would have to be saved on each PC.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the packet and peer tests in `tests/telemetry_tests.cpp`; `FakeRelay` for the whole.

**Why this approach**: packets and the store are pure code, and the simulated relay covers the rest without teammates.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `LapPos::car` (at most 64 characters; a longer one counts as unknown) |
| `TeamTelemetry.h`, `TeamTelemetry.cpp` | `car` and `inc` in the packet's `lap` object; finished laps of teammates |
| `ReferenceLap.h`, `ReferenceLap.cpp` | `Lap::drivenCar`; team presets |
| `PanelMessages.h`, `PanelMessages.cpp` | The new preset ids; `name` for one teammate's optimum |
| `main.cpp`, `OverlaySlipAngleFrontRear.h`, `ui/panel.html` | The new entries |
| `tests/telemetry_tests.cpp` | Suite `teamlaps`; more in `presets`; the largest packet |
| `tests/smoke.ps1` | `FakeRelay.DriveLap()` with car, incidents and lap plan; steps in `Test-Reference` |
| `CLAUDE.md`, `README.md` | Packet fields, team presets, that everyone must update |

## Implementation Details

### Packets

**Pattern to follow**: the `lap` object in `encodeBody()` and `decodePacket()`

```json
"lap": { "pct": 0.41, "track": "spa up", "last": 137.2, "pit": false, "car": "porsche992rgt3", "inc": 3 }
```

1. `team_myLapPos()` fills the car from `ir_session.carPath`. Unknown values aren't sent.
2. Accept `car` as 1 to 64 printable ASCII characters, and `inc` as a whole number from 0 to 100000. Anything else counts as not sent, and the packet stays valid.
3. The relay needs no change: it only checks the tag and reads a few header fields. Confirm that with its tests (`cargo test` in `relay/`).

**Feedback loop**:

- **Playground**: `test_packet_rows()` and `test_largest_packet()`
- **Experiment**: with both, one or none of the values; wrong types; 64 and 65 characters
- **Check command**: `tests/sim-pc.sh unit`

### Teammates' laps

1. The recorder copies the car into `Lap::drivenCar`. If it changes during a lap, the lap is dropped. `Lap::car` stays the user's own, because files are named by it.
2. `Peer` counts its finished laps. `laps_tick()`, which runs after `team_tick()`, offers each new one once to the store, with the teammate's name as driver. The user's own echoed name is left out.
3. The first packets after joining a session can finish a lap that started before it. Count it: what matters is when this PC received it.

### Team presets

```cpp
// Added to PRESETS: "teamBest", "teamOptimum", "mateOptimum"
bool offerTeam( const std::string& name, const Lap& lap );   // clean laps on this track only
```

1. `teamBest`: the fastest clean lap of the user or a teammate in this session, any car.
2. `teamOptimum`: joined from the user's clean laps and those of teammates whose `drivenCar` is the user's car.
3. `mateOptimum`: one optimum per teammate. It starts again when they change cars.
4. All use the borders of the user's best lap, and are emptied with the session, track or car.
5. The user's own session best and session optimum are the starting point of the first two, also after a restart.
6. The command is `{"cmd":"reference","preset":"mateOptimum","name":"Pauly"}`, `name` with 1 to 128 bytes and only for this preset. The name is saved in `General.reference_mate`.
7. Menu and page list "Team best lap", "Team session optimum" and "<name>'s optimum" for each teammate heard in this session, plus the chosen one if they haven't been heard. Team best lap also shows whose it is.

**Feedback loop**:

- **Playground**: the store tests of phase 2
- **Experiment**: same car, another car, no car; a teammate who changes cars; a restart; a chosen teammate who isn't there
- **Check command**: `tests/sim-pc.sh unit`

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite teamlaps: ok` (packets and peers), and the team cases in `suite presets: ok` |

**Key test cases**:

- Values arrive as sent; malformed or missing ones leave the packet valid and the lap uncounted
- The largest packet, with a car of 64 characters, fits in 1200 bytes
- A teammate's lap is offered exactly once, also after a dropout
- Another car counts in team best and that teammate's optimum, but not in the team optimum
- A teammate's lap with an incident counts nowhere

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1`, `Test-Reference` | Logs `suite reference-team: ok` after the team steps |

**Key scenarios**:

- B in the same car and C in another: both can be picked, and the team optimum has corners of B but not of C
- A sender without the new values: their row works, no preset uses their laps
- Restart with B's optimum chosen: the substitute first, then B's optimum after their next lap

### Manual Testing

- [ ] With one updated teammate on track, John sees their optimum and the team optimum

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Packets | Laps never count | A teammate on an older version | Team presets stay empty for them | The window already names outdated teammates; say it in the README |
| Packets | Extra variables dropped | Many `team_vars` and a long car name | Fewer variables sent | The existing log line |
| Peers | A lap is lost | Over 0.25 s without packets | That lap doesn't count | Accepted; the next one does |
| Store | Small gains that aren't real | 20 samples a second | A corner is replaced for a few ms | Accepted; interpolated times are tested to 0.05 s |
| Preset | Chosen teammate is gone | They changed their name or left | Empty preset | The substitute rule; the name stays in the list |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke reference lineup menu
(cd relay && cargo test)
```

## Rollout Considerations

- Ship it in one release and ask Austin and Pauly to update. Versions can be mixed meanwhile.
- **Rollback plan**: publish a newer version without it. Older versions ignore the new packet values.
