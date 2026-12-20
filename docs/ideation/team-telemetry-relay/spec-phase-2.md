# Implementation Spec: Team Telemetry Relay - Phase 2

**Contract**: ./contract-data.json
**Estimated Effort**: L

## Technical Approach

Add one module, `TeamTelemetry.h/.cpp`, owning a non-blocking Winsock UDP socket, BCrypt HMAC-SHA256, packet encode/decode (wire format v1 from `spec-phase-1.md`: 32-byte HMAC tag + JSON body, built and parsed with the already-vendored `picojson.h`), the per-sender table of received slip inputs, and the latency/rate stats. `main.cpp` calls `team_tick(status)` once per loop iteration right after `ir_tick()`: it drains all pending datagrams (`recvfrom` until `WSAEWOULDBLOCK`) and, if DRIVING and ≥50 ms since the last send, sends one packet. No threads; the main loop already runs at ~60 Hz (16 ms), so 20 Hz send jitter is ≤16 ms and receive delay ≤16 ms, well inside the 100 ms budget.

Pure functions (encode, decode, sign/verify, p95) live in `TeamTelemetry.cpp` without dependencies on iRacing or the overlay, so `tests/telemetry-tests.vcxproj` compiles that same file plus a `main()` that asserts against `testdata/hmac_vector.txt`. Only Windows system libraries are added: `ws2_32.lib`, `bcrypt.lib`.

**Overlay seam (minimal refactor)**: in `OverlaySlipAngleFrontRear.h` replace the four `ir_*.getFloat()` reads and three geometry config reads (lines 126-135) with one virtual call `readInputs(SlipInputs&, SlipGeom&)` whose default reads the same irsdk vars and local config. A new header-only `OverlaySlipAngleRemote` derives from it, overrides `readInputs` to return the currently-driving teammate's latest inputs and geometry from `TeamTelemetry`, overrides `canShowInVr()` to `false` (never publishes to VR; only one overlay may), and allows enabling while not driving (viewer is usually spectating or in the garage). Everything else, drawing, history, config keys, is inherited unchanged; its config section is its own name, `OverlaySlipAngleRemote`.

## Decisions Considered and Rejected

- **Plain UDP with HMAC-SHA256** — rejected: WebSocket over TLS via WinHTTP. User preferred UDP for latency; HMAC keeps key off the wire
- **Configurable irsdk var list, self-describing packets** — rejected: Fixed ~40-byte struct. User wants broader telemetry for future overlays
- **20 Hz, <100 ms p95** — rejected: 60 Hz; 500 ms budget. User set the bar
- **JSON via picojson/serde_json** — rejected: custom binary, Protobuf (nanopb), MessagePack, Avro. Zero new deps, self-describing fits configurable vars, ~600 B well under cap at 20 Hz
- **Auto-watch whoever is driving + cycle hotkey** — rejected: Name in config; no auth. Least setup for spotting
- **Cycle hotkey moved to Full** — rejected: In MVP. Critics: no goal needs it
- **Shared vector file + log-file awk check** — rejected: grep for token; eyeball console. Critic blocker: token grep passed on mismatched bytes
- **Relay server everyone connects out to** — rejected: Direct peer-to-peer / team VPN. NAT on every home network
- **Owner-run deploy gate before live test** — rejected: No deploy step. Critic blocker: live gate needed a running relay; server changes need owner approval

## Feedback Strategy

**Inner-loop command**: `msbuild tests\telemetry-tests.vcxproj /p:Configuration=Release /p:Platform=x64 && x64\Release\telemetry-tests.exe`

**Playground**: the `telemetry-tests.exe` console test; for the network path, a local relay (`cargo run --manifest-path relay/Cargo.toml` with `TEAM_KEY` set from a throwaway test key, `BIND=0.0.0.0:47800`) and `General.relay_host=127.0.0.1`.

**Why this approach**: Encode/HMAC bugs are the riskiest part and are caught in seconds by the test exe; overlay rendering only needs one live check.

## File Changes

### New Files

| File Path | Purpose |
| --------- | ------- |
| `TeamTelemetry.h` | `SlipInputs`, `SlipGeom`, `Packet` structs; `encodePacket`, `decodePacket`, `hmacSha256`, `p95`; `team_init/team_tick/team_shutdown`, `team_drivingTeammate(SlipInputs&, std::string& name)` |
| `TeamTelemetry.cpp` | Implementation: Winsock socket, BCrypt HMAC, peer table, stats + `telemetry-latency.log` |
| `OverlaySlipAngleRemote.h` | Remote slip overlay (subclass) |
| `tests/telemetry-tests.vcxproj` | x64 console project compiling `tests/telemetry_tests.cpp` + `../TeamTelemetry.cpp`; links `ws2_32.lib;bcrypt.lib` |
| `tests/telemetry_tests.cpp` | Assert-based tests; loads `testdata/hmac_vector.txt` (path relative to `$(SolutionDir)`, passed via `/D TESTDATA_DIR`) |

### Modified Files

| File Path | Changes |
| --------- | ------- |
| `OverlaySlipAngleFrontRear.h` | Add `virtual bool readInputs(SlipInputs&, SlipGeom&)`; lines 126-135 (inputs + geometry) call it. When it returns false, push a neutral (0°) sample |
| `main.cpp` | `team_init()` after config load; `team_tick(status)` after `ir_tick()`; push `new OverlaySlipAngleRemote()` into `overlays`; `team_shutdown()` on exit |
| `iron.vcxproj` / `iron.vcxproj.filters` | Add `TeamTelemetry.cpp`, `TeamTelemetry.h`, `OverlaySlipAngleRemote.h`; add `ws2_32.lib;bcrypt.lib` to `AdditionalDependencies` for all x64 configs |
| `slide-guide-overlays.sln` | Register `tests\telemetry-tests.vcxproj` with Debug/Release x64 build entries |
| `CLAUDE.md` | Replace "There are no tests" with the test exe command; document `General.team_*` keys and the remote overlay |

## Implementation Details

### Wire codec + HMAC (`TeamTelemetry.cpp`, pure part)

**Pattern to follow**: Phase 1 wire format table; `testdata/hmac_vector.txt`.

```cpp
struct SlipInputs { float vx = 0, vy = 0, yawRate = 0, steer = 0; }; // VelocityX, VelocityY, YawRate, SteeringWheelAngle
struct SlipGeom { float cgToFront = 1.3f, cgToRear = 1.4f, steeringRatio = 14.0f; };   // JSON keys = the overlay's config keys
struct Packet {
    bool echo = false; bool driving = false; std::string name;
    uint64_t seq = 0; uint64_t ts = 0; SlipInputs slip; SlipGeom geom;
    std::vector<std::pair<std::string,double>> vars;
};
bool  hmacSha256(const std::string& key, const uint8_t* data, size_t len, uint8_t out[32]); // BCryptOpenAlgorithmProvider(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG)
// Serializes with picojson (value(obj).serialize()), prepends the tag. If the result exceeds 1200 bytes,
// drops trailing vars until it fits and returns their names in `dropped` (caller warns once on the console).
std::string encodePacket(const Packet&, const std::string& key, std::vector<std::string>* dropped);
// Verify the MAC over the body bytes as received, then picojson::parse; require v==1, name 1..32 chars,
// slip/geom numeric fields present; ignore unknown keys.
bool  decodePacket(const uint8_t* buf, size_t len, const std::string& key, Packet& out);
float p95(std::vector<float> samples);
```

**Key decisions**:
- Constant-time MAC compare (XOR-accumulate loop) in `decodePacket`.
- picojson is already vendored and compiled with `PICOJSON_USE_RVALUE_REFERENCE=0`. The test project must define the same macro.
- Floats are written as JSON doubles. Precision loss is irrelevant for slip.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp` with a `CHECK(cond)` macro that prints file:line and sets exit code 1.
- **Experiment**: vector MAC matches; JSON encode→decode round-trip with 0, 3 and 200 vars (200 truncated to ≤1200 and `dropped` non-empty); flipped byte rejected; wrong key rejected; truncated datagram at every length 0..len-1 rejected without crash; valid MAC over malformed JSON, `v:2`, or missing `slip` rejected; `p95` of 1..100 = 95.
- **Check command**: `x64\Release\telemetry-tests.exe`

### Socket + publisher/receiver (`team_tick`)

**Overview**: Only active when `General.team_key` is non-empty.

Config keys (read via `g_cfg` in `team_init` and on config change):
- `General.team_key` (string, default `""`; handed out by owner; never printed)
- `General.relay_host` (default `"slideguide.tinetti.net"`), `General.relay_port` (default `47800`)
- `General.team_vars` (string array, default `[]`): extra irsdk var names; resolved with the irsdk var lookup (`irsdk_varNameToIndex` / an `irsdkCVar` per name), unknown names logged once and skipped

**Implementation steps**:
1. `team_init`: `WSAStartup`, `socket(AF_INET, SOCK_DGRAM)`, `ioctlsocket(FIONBIO)`, `getaddrinfo` once (re-resolve on config change).
2. Send when `status == DRIVING` and `now - lastSend >= 50 ms` (advance `lastSend += 50ms`, reset if >100 ms behind, so average stays 20 Hz). Name = `ir_session.cars[ir_session.driverCarIdx].userName`; slip = the four irsdk vars; geom = this PC's `OverlaySlipAngleFrontRear` `cg_to_front_axle_m` / `cg_to_rear_axle_m` / `steering_ratio` config.
3. Also send one non-driving packet per second when not DRIVING, so viewers clear the DRIVING flag and the relay keeps the NAT mapping (required to receive).
4. Drain `recvfrom`: `"echo":true` with own name → push RTT ms; otherwise → store in `std::map<std::string, Peer{Packet last; uint32_t lastSeq; time lastSeen}>` with the phase-1 replay rule; ignore own name.
5. `team_drivingTeammate(SlipInputs&, SlipGeom&, std::string& name)`: newest peer with `driving` and `lastSeen < 1 s`. Shortcut: first-found when several drive; cycle hotkey is Future.

**Feedback loop**:
- **Playground**: one app against a local relay (two apps can't share one iRacing session; fan-out is already proven by the relay's `forward` test). Live check: app driving, console shows the stats line with echoes.
- **Experiment**: driving vs garage; relay down (no echo, hz still 20, p95 `n/a`); wrong key.
- **Check command**: `findstr p95_ms= telemetry-latency.log`

### Stats

Every 30 s (same cadence as `VrPublisher` stats, `VrPublisher.cpp:191`): `printf` and append to `telemetry-latency.log` (working directory, beside `config.json`):

```
team: hz=20.0 sent=600 echoes=598 p95_ms=41.3 peers=2
```

Only emitted while DRIVING. hz is the send rate, which is zero otherwise and would fail the 19-21 awk gate. **The latency gate is checked on the DRIVER's PC**: its `telemetry-latency.log` holds the echo RTT, reported as-is. The viewer's log has no stats lines. If no echoes: `p95_ms=n/a` is not written to the log (console only), so the awk check doesn't treat `n/a` as 0.

### Remote overlay (`OverlaySlipAngleRemote.h`)

```cpp
class OverlaySlipAngleRemote : public OverlaySlipAngleFrontRear {
public:
    OverlaySlipAngleRemote() : OverlaySlipAngleFrontRear("OverlaySlipAngleRemote") {}
protected:
    bool readInputs(SlipInputs& in, SlipGeom& g) override { return team_drivingTeammate(in, g, m_teammate); }
    bool canShowInVr() const override { return false; }
    bool canEnableWhileNotDriving() const override { return true; }
};
```

The base `readInputs(SlipInputs&, SlipGeom&)` fills geom from the local config keys (moving the three `g_cfg.getFloat` calls at lines 133-135 into it), so the remote overlay computes slip with the **sender's** geometry. Requires adding a protected `OverlaySlipAngleFrontRear(const char* name)` constructor (default one passes `"OverlaySlipAngleFrontRear"`). Default `enabled` for the remote overlay: false (user turns it on in `config.json`). The teammate's name is drawn in the readout area. Inputs are sample-and-hold between 20 Hz packets, so the 60 Hz trace shows steps; accepted for MVP.

**Feedback loop**:
- **Playground**: Release build + local relay; temporarily point a second PC or the owner's teammate at it.
- **Experiment**: teammate driving / not driving / packets stop (trace goes neutral after 1 s).
- **Check command**: visual (live gate).

## Testing Requirements

### Unit Tests (`tests/telemetry_tests.cpp`)

| Test | Coverage |
| ---- | -------- |
| `hmac_vector` | BCrypt MAC of `testdata/hmac_vector.txt` `body` bytes equals its `mac`, and the body decodes |
| `roundtrip` | JSON encode/decode preserves all fields incl. slip, geom, vars, driving |
| `cap_1200` | Oversized var list: trailing vars dropped and reported, datagram ≤1200 and decodes |
| `reject` | Bad MAC, wrong key, every truncation, malformed JSON, `v:2`, empty/33-char name, missing `slip` |
| `replay` | Peer table rejects equal/lower seq, rejects replays even after 10 s silence |
| `p95` | Known distributions, empty input |

### Manual Testing

- [ ] Both relay and app running, driving: console prints `team: hz=` every 30 s.
- [ ] Remote overlay never appears in VR (VR stats unchanged; only one publisher).
- [ ] Live gate: teammate drives and the viewer sees the trace; the awk check passes on the **driver's** `telemetry-latency.log`.

## Error Handling

| Error Scenario | Handling Strategy |
| -------------- | ----------------- |
| `team_key` empty | Module inactive; no socket, no log |
| DNS fails | Log once, retry resolve every 30 s |
| `sendto`/`recvfrom` error other than WOULDBLOCK (e.g. WSAECONNRESET from ICMP) | Ignore and continue; never block the loop |
| `telemetry-latency.log` not writable | Console only |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --------- | ------------ | ------- | ------ | ---------- |
| Publisher | Rate below 19 Hz | 30 Hz perf mode or main loop stalls | awk gate fails | Send scheduling is in `team_tick`, independent of overlay alternation; loop still ticks ~60 Hz |
| Receiver | Viewer gets nothing | Viewer never sent, so relay doesn't know it | No trace | 1 Hz keepalive while not driving |
| Remote overlay | Wrong car geometry | Sender never tuned geometry for their car | Slip magnitudes off | Sender's `geom` is used; it is only as good as the sender's config (defaults otherwise) |
| Codec | Silent var loss | Long var list | Some extra vars missing | Dropped vars warned once on the console |
| Remote overlay | Stale data shown | Teammate disconnects | Frozen trace | 1 s `lastSeen` cutoff → neutral samples |
| Latency stat | Echo RTT ≠ viewer latency | Asymmetric paths (owner on LAN) | p95 optimistic or pessimistic | Accepted proxy per contract decision |
| Seam | Local overlay regression | `readInputs` refactor | Local trace wrong | Default reads identical vars; live check of local overlay |

## Validation Commands

```powershell
msbuild slide-guide-overlays.sln /p:Configuration=Release /p:Platform=x64
x64\Release\telemetry-tests.exe
```
```bash
grep -rq hmac_vector.txt tests/
# run on the DRIVER's PC
awk '/p95_ms=/{split($0,a,"p95_ms=");if(a[2]+0>=100)bad=1;split($0,b,"hz=");if(b[2]+0<19||b[2]+0>21)bad=1;n++}END{exit !(n>0&&!bad)}' telemetry-latency.log
```

## Rollout Considerations

- **Feature flag**: empty `General.team_key` disables everything; remote overlay `enabled` defaults false.
- **Monitoring**: 30 s stats line.
- **Rollback plan**: clear `team_key`.

## Future Considerations

- Hotkey to cycle when several teammates drive at once (contract "full" tier).

## Open Items

- [ ] None.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
