# Implementation Spec: Team Telemetry Relay - Phase 1

**Contract**: ./contract-data.json
**Estimated Effort**: M

## Technical Approach

Define the UDP wire format once, in this spec, and implement the relay that carries it. The relay is a single-threaded Rust binary in `relay/` using `std::net::UdpSocket` (blocking `recv_from` with a 1 s read timeout so expiry runs even when idle) plus the `hmac`, `sha2`, `serde` and `serde_json` crates. No async runtime. The relay parses only `v`, `name` and `seq` from the JSON body and forwards the original bytes.

Every packet is authenticated with HMAC-SHA256 over everything after the MAC, keyed by the team key. The relay verifies the MAC, rejects replays per sender, remembers the sender's address, then forwards the packet **unchanged** to every other live peer (single team, no routing) and sends an echo packet back to the sender. Peers expire after 10 s of silence. Because packets are forwarded byte-for-byte, receivers verify the same MAC with the same key; the relay never re-signs data.

The key comes from the `TEAM_KEY` environment variable, set by systemd's `EnvironmentFile=/etc/team-relay/env` (mode 0600, owner-created). A shared test vector `testdata/hmac_vector.txt` pins the exact bytes and MAC so the C++ side (phase 2) proves it signs identically.

## Decisions Considered and Rejected

- **Relay server everyone connects out to** — rejected: Direct peer-to-peer / team VPN. NAT on every home network
- **Rust relay on owner's home server tinetti.net** — rejected: Node/Go on VPS, hosted Cloudflare Worker. Owner already hosts there; owner on LAN
- **Plain UDP with HMAC-SHA256** — rejected: WebSocket over TLS via WinHTTP. User preferred UDP for latency; HMAC keeps key off the wire
- **Configurable irsdk var list, self-describing packets** — rejected: Fixed ~40-byte struct. User wants broader telemetry for future overlays
- **20 Hz, <100 ms p95** — rejected: 60 Hz; 500 ms budget. User set the bar
- **JSON via picojson/serde_json** — rejected: custom binary, Protobuf (nanopb), MessagePack, Avro. Zero new deps, self-describing fits configurable vars, ~600 B well under cap at 20 Hz
- **Single-team relay fan-out** — rejected: Per-team routing. Critic: only one team exists
- **Shared vector file + log-file awk check** — rejected: grep for token; eyeball console. Critic blocker: token grep passed on mismatched bytes
- **Owner-run deploy gate before live test** — rejected: No deploy step. Critic blocker: live gate needed a running relay; server changes need owner approval

## Feedback Strategy

**Inner-loop command**: `cargo test --manifest-path relay/Cargo.toml`

**Playground**: cargo test suite; tests bind the relay to `127.0.0.1:0` and drive it with plain `UdpSocket` clients.

**Why this approach**: All relay behavior is observable as datagrams in/out on loopback, so a fast test suite is the tightest loop.

## Wire Format (protocol v1, JSON)

Datagram = 32-byte HMAC-SHA256 tag, then a UTF-8 JSON body. The tag is computed over the body bytes exactly as sent. The relay verifies over the bytes exactly as received and forwards the datagram verbatim; it never re-serializes. Max datagram 1200 bytes; anything larger is dropped by the relay and receivers.

Telemetry body (sender = the app):

```json
{"v":1,"name":"Jane Doe","driving":true,"seq":42,"ts":123456789,
 "slip":{"VelocityX":41.2,"VelocityY":-0.8,"YawRate":0.12,"SteeringWheelAngle":0.31},
 "geom":{"cg_to_front_axle_m":1.3,"cg_to_rear_axle_m":1.4,"steering_ratio":14.0}}
```

- Older versions also send `"vars":{"Throttle":0.98,"Brake":0.0}`, from a setting that is gone. Nothing reads it.
- `slip`: always present. These are exactly the four irsdk vars `OverlaySlipAngleFrontRear::onUpdate()` reads (`OverlaySlipAngleFrontRear.h:126-129`).
- `geom`: the sender's own slip-overlay geometry config, so the viewer computes slip with the teammate's car geometry.
- `vars`: user-configured extra irsdk vars, name to number (array vars as `Name[i]`). The sender drops vars that would push the datagram past 1200 bytes and prints a console warning.
- `ts`: sender clock in µs. Only the sender interprets it, through the echo.
- `seq`: u64 below 2^53 (exact as a JSON double), seeded from wall-clock milliseconds since the Unix epoch when the app starts, then +1 per packet, so it keeps rising across restarts.

**Echo body** (relay to sender only, signed by the relay with the team key): `{"v":1,"echo":true,"name":...,"seq":...,"ts":...}`, with name, seq and ts copied from the received packet. The sender computes RTT = now − ts and reports it as-is as the latency figure. It is not halved: sender→relay→viewer is two relay legs, like the round trip. **The latency gate (`telemetry-latency.log`) is checked on the DRIVER's PC.** The viewer never sees echoes.

**Replay rule**: the relay keeps `last_seq` per `name` for its whole lifetime, separately from the peer table (peer address and liveness still expire after 10 s). It accepts a packet iff the name is new or `seq > last_seq`; an equal or lower seq is dropped even after the peer expired, so a captured packet cannot be replayed later. A restarted app is accepted because its seq is seeded from wall-clock time. Receivers apply the same rule.

The relay parses only `v`, `name` and `seq` (serde_json into a small struct, unknown fields ignored). It treats `vars` as opaque.

## File Changes

### New Files

| File Path | Purpose |
| --------- | ------- |
| `relay/Cargo.toml` | Crate `team-relay`, deps `hmac = "0.12"`, `sha2 = "0.10"`, `serde = { version = "1", features = ["derive"] }`, `serde_json = "1"` |
| `relay/src/main.rs` | Reads `TEAM_KEY` and `BIND` (default `0.0.0.0:47800`), runs `Relay::run` |
| `relay/src/lib.rs` | `verify`, `sign`, `parse_header`, `Relay` struct (peer table, handle(), expire()), tests |
| `relay/team-relay.service` | systemd unit: `EnvironmentFile=/etc/team-relay/env`, `DynamicUser=yes`, `Restart=always` |
| `relay/README.md` | Build, install unit, create EnvironmentFile (0600), router UDP port forward 47800, handing key to teammates |
| `testdata/hmac_vector.txt` | Shared vector: `key=<hex>`, `body=<hex>` (the UTF-8 bytes of one v1 JSON telemetry body, with fixed key order and no whitespace), `mac=<hex>`. Both sides check the MAC over these exact bytes |

### Modified Files

| File Path | Changes |
| --------- | ------- |
| `.gitignore` | Add `relay/target/` |

## Implementation Details

### Packet auth + parse (`relay/src/lib.rs`)

**Overview**: Pure functions over `&[u8]`, tested without sockets.

```rust
pub const MAX_PACKET: usize = 1200;
#[derive(Deserialize)] pub struct Header { pub v: u32, pub name: String, pub seq: u64, #[serde(default)] pub ts: u64 }
pub fn sign(key: &[u8], body: &[u8]) -> [u8; 32];
pub fn verify(key: &[u8], pkt: &[u8]) -> Option<Header>; // len 33..=1200, constant-time MAC check (Mac::verify_slice) BEFORE parsing JSON, then v==1, 1..=32-char name
```

**Key decisions**:
- `verify_slice` for constant-time compare.
- Parse JSON only after the MAC passes, so unauthenticated input never reaches serde. Forward the original bytes.

**Feedback loop**:
- **Playground**: `#[cfg(test)] mod tests` reading `../testdata/hmac_vector.txt` via `include_str!("../../testdata/hmac_vector.txt")`.
- **Experiment**: vector passes; flip one payload byte, one MAC byte; truncated 32-byte packet; 1201-byte packet; valid MAC over invalid JSON or `v:2` (dropped).
- **Check command**: `cargo test --manifest-path relay/Cargo.toml hmac`

### Relay loop (`Relay`)

**Overview**: `HashMap<Vec<u8> /*name*/, Peer { addr, last_seen: Instant }>` plus a never-expiring `HashMap<Vec<u8>, u64>` of `last_seq` per name.

```rust
impl Relay {
    pub fn handle(&mut self, sock: &UdpSocket, pkt: &[u8], from: SocketAddr, now: Instant);
    pub fn expire(&mut self, now: Instant); // drop peers silent > PEER_TTL (10 s)
}
```

**Implementation steps**:
1. `verify` → drop silently on failure (no reply: don't help scanners).
2. Replay check per name; update `addr` (NAT rebinding), `last_seq`, `last_seen`.
3. Echo to `from`; forward original bytes to every other peer.
4. `run`: loop `recv_from` with 1 s timeout; call `expire` each iteration.

**Feedback loop**:
- **Playground**: tests start a relay on `127.0.0.1:0` in a thread (or call `handle` directly with an injected `now`) and two client sockets.
- **Experiment**: A sends → B receives identical bytes, A receives echo; bad key → nothing; resend same seq → nothing; advance `now` 11 s → expired peer gets nothing and reconnect with seq=1 accepted.
- **Check command**: `cargo test --manifest-path relay/Cargo.toml`

### Deploy artifacts

Unit runs `/usr/local/bin/team-relay`; README states the owner runs `cargo build --release` on tinetti.net, installs the binary and unit, writes `/etc/team-relay/env` (`TEAM_KEY=...`) themselves, and forwards UDP 47800. The agent never writes or prints the key.

## Testing Requirements

### Unit Tests (`relay/src/lib.rs`)

| Test | Coverage |
| ---- | -------- |
| `hmac_vector` | `sign(key,body)==mac` from `testdata/hmac_vector.txt` |
| `hmac_reject` | Wrong key, flipped body byte, short and oversize packets dropped; no forward, no echo |
| `forward` | A's packet reaches B byte-identical; A gets a valid signed JSON echo with its name, seq and ts; A does not get its own packet |
| `replay_reject` | Same or lower seq from live peer dropped; higher accepted |
| `peer_expiry` | Peer silent >10 s is removed and not forwarded to; returns with a higher seq accepted |
| `replay_after_expiry_rejected` | After expiry, a replayed old seq is dropped; a wall-clock-seeded seq is accepted |

### Manual Testing

- [ ] Owner: `systemctl status team-relay` active after install; `journalctl -u team-relay` shows no key.

## Error Handling

| Error Scenario | Handling Strategy |
| -------------- | ----------------- |
| `TEAM_KEY` missing/empty | Exit non-zero with message naming the variable (not the value); systemd restarts and logs |
| `send_to` fails for one peer | Ignore, keep serving; peer expires if gone |
| Bind fails | Exit non-zero |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --------- | ------------ | ------- | ------ | ---------- |
| Replay | Restarted app blocked | Wall clock set back on the sender | No data until seq passes the old one | Accept; documented |
| Replay | Captured packet replayed after expiry | Attacker on path resends old packet after peer expired | One stale frame shown | Accept: authenticity not secrecy is the goal; data is slip numbers |
| Peer table | Name collision | Two teammates same userName | Packets dropped as replays | iRacing names are unique per account; accept |
| Fan-out | Amplification | Unauthenticated flood | None: unverified packets never forwarded | MAC check first |
| Echo | NAT rebinding | Home router changes source port | Addr updated on next packet | Store latest `from` |

## Validation Commands

```bash
cargo fmt --manifest-path relay/Cargo.toml --check
cargo clippy --manifest-path relay/Cargo.toml -- -D warnings
cargo test --manifest-path relay/Cargo.toml -- --list | grep -cE 'forward|hmac_reject|replay_reject|peer_expiry'   # expect 4
cargo test --manifest-path relay/Cargo.toml
test -s testdata/hmac_vector.txt && grep -q hmac_vector.txt relay/src/*.rs
cargo build --release --manifest-path relay/Cargo.toml
```

## Rollout Considerations

- **Feature flag**: none; the relay is new.
- **Monitoring**: `journalctl -u team-relay`; relay prints peer join/expire lines (name only).
- **Rollback plan**: `systemctl disable --now team-relay`, close the port forward.

## Future Considerations

- Hotkey to cycle when several teammates drive at once (contract "full" tier; phase 2 concern).

## Open Items

- [ ] Confirm port 47800 is free on tinetti.net (owner).

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
