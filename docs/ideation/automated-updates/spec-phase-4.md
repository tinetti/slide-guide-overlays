# Implementation Spec: Automated Updates - Phase 4: Teammates' versions

**Contract**: ./contract.md
**Estimated Effort**: S

## Technical Approach

Every telemetry packet gets an optional `app` field with the sender's version. The relay forwards bodies unchanged, so it needs no change. The Slide Guide window names the teammates heard from who run an older version than the user.

Panels already say "needs the new version" when data is missing. This also covers versions that differ without missing data, and teammates without a panel. Leave those labels as they are.

## Decisions Considered and Rejected

- **Only dev builds accept test overrides** - rejected: no stated way to test. The user's own version here is the one from `updateSource()`, so the smoke test can set it.
- Showing it in panels or refusing older teammates was never asked for. Don't add it.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: New `suite versions` in `tests/telemetry_tests.cpp`; `ui/panel.html` in a browser for the text.

**Why this approach**: The packet and the comparison are pure code.

**Sharing the Sim PC**: other sessions use the same build folder and desktop. Before every `tests/sim-pc.sh` run: `while pgrep -f '^bash tests/sim-pc.sh' >/dev/null; do sleep 5; done`. If another run started during yours, repeat yours, also when it passed. Don't change code because of locked or missing files.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `TeamTelemetry.h` | `Packet::app`, `outdatedPeers()`, `team_outdated()` |
| `TeamTelemetry.cpp` | Write, read and send it; the comparison |
| `PanelMessages.h` | `PanelState::outdated` |
| `PanelMessages.cpp` | Write it as JSON |
| `main.cpp` | Fill it in |
| `ui/panel.html` | The line |
| `tests/telemetry_tests.cpp` | `suite versions` |
| `tests/smoke.ps1` | Versions in `FakeRelay`, checks in `Test-Status` |
| `installer/README.txt` | User docs |
| `CLAUDE.md` | The packet field |

## Implementation Details

### Packet and comparison

**Pattern to follow**: the optional `lap` object in `encodeBody()` and `decodePacket()`

```cpp
std::string app;    // Packet: the sender's version or "dev"; empty = not sent or malformed

// Teammates, by name, whose latest packet has a lower version than `myVersion`, or none. Not `myName`, and not "dev".
std::vector<std::string> outdatedPeers( const PeerTable& peers, const std::string& myName, const std::string& myVersion );
```

- Sent in every telemetry packet, driving or not. Echo packets don't have it.
- Anything but a valid version (`parseVersion()`) or `dev` reads as empty; the packet stays valid.
- A `dev` user sees nobody listed. A teammate without the field is on a version from before this one, so they are listed.

**Feedback loop**:
- **Playground**: `suite versions`.
- **Experiment**: round trip of `2026.12.27.1` and `dev`; missing, a number, `"2026.1"`, a 1000-character string; own name; equal, newer and older; a packet with a 32-character name of 4-byte characters and many vars stays within 1200 bytes.
- **Check command**: `tests/sim-pc.sh unit`

### Window

One quiet line under the teammate status, empty when nobody is behind: `Pauly has an older version of Slide Guide`, `Austin and Pauly have an older version of Slide Guide`; for more than two, the first two and `and 3 more`. With `textContent`, because names arrive over the network.

`Test-Status`: with the user's version set through the test variables, a fake teammate with an older version is named; one with the same version isn't. The variables also enable the update check, so give it a `FakeUpdateServer` or an address that refuses at once.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Malformed version | Treated as not sent |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Comparison | Teammate still listed after updating | Old packet is the last one | Wrong until their app starts and sends | Accept: it goes by the latest packet, sent at least once a second |
| Packet | Fewer extra vars fit | About 20 bytes more | An optional var may be dropped, reported in the log as today | Accept |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite versions: ok'
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke window
```
