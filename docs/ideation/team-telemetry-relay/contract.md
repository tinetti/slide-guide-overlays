# Team Telemetry Relay Contract

**Created**: 2026-12-19
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

slide-guide-overlays shows only the local driver's front/rear slip angles. Team Shitshow members each run the app and want to watch a teammate's slip trace live, on their own PC, while that teammate drives — during endurance stints or practice coaching.

Teammates are on different home networks behind NAT, so a relay everyone connects out to is needed. The owner's home server (tinetti.net, Linux) will host it; the owner connects over LAN.

## Goals

1. Each app publishes its telemetry to the relay at 20 Hz while DRIVING.
2. A viewer sees the currently-driving teammate's slip trace in a second slip overlay with p95 end-to-end latency under 100 ms.
3. Only holders of the shared team key can publish or receive (HMAC-SHA256 per packet, replay-rejected).
4. Each packet also carries a user-configured list of irsdk vars, so future overlays can use teammates' data without a protocol change.

## Success Criteria

- [ ] Relay tests exist and pass: forward, hmac_reject, replay_reject, peer_expiry — check: `cargo test --manifest-path relay/Cargo.toml -- --list | grep -cE 'forward|hmac_reject|replay_reject|peer_expiry' | grep -qx 4 && cargo test --manifest-path relay/Cargo.toml` → exits 0
- [ ] Both sides test against one shared HMAC vector file — check: `test -s testdata/hmac_vector.txt && grep -q hmac_vector.txt relay/src/*.rs && grep -rq hmac_vector.txt tests/` → exits 0
- [ ] C++ wire format + HMAC tests pass — judgment call: On Windows: msbuild slide-guide-overlays.sln /p:Configuration=Release /p:Platform=x64 && x64\Release\telemetry-tests.exe exits 0
- [ ] Live test: p95 latency < 100 ms and send rate 19-21 Hz in every stats line — check: `awk '/p95_ms=/{split($0,a,"p95_ms=");if(a[2]+0>=100)bad=1;split($0,b,"hz=");if(b[2]+0<19||b[2]+0>21)bad=1;n++}END{exit !(n>0&&!bad)}' telemetry-latency.log` → exits 0 (run on the driver's log after the live gate)
- [ ] Viewer shows the driving teammate's slip trace — judgment call: Two team members in iRacing during the live gate

## Scope Boundaries

### In Scope

- Rust UDP relay (relay/): HMAC verify, replay reject, fan-out to all verified peers (single team), peer expiry, echo timestamps; key via systemd EnvironmentFile; unit + port-forward README — Required transport through NAT
- C++ publisher: Winsock UDP, BCrypt HMAC, 20 Hz; packet = version, sender name, DRIVING flag, seq, timestamp, slip inputs (always) + configured irsdk vars with names, capped at 1200 bytes; key in config.json General.team_key, handed out by owner — Core send path, no new deps
- Remote slip overlay instance fed by received data, auto-selects the teammate whose DRIVING flag is set — The thing users watch
- Latency p95 + send rate stats every 30 s to console and telemetry-latency.log — Proves the <100 ms goal
- tests/telemetry-tests.vcxproj console project registered in the .sln; testdata/hmac_vector.txt shared with relay tests — TDD for wire format and HMAC
- Hotkey to cycle when several teammates drive at once — Only matters for simultaneous drivers; critics flagged as beyond goals

### Out of Scope

- Displaying the extra configured vars — User chose relay-only for v1
- Remote overlay in VR — Only one overlay may publish to the VR layer
- Encryption of telemetry — HMAC authenticity is enough for slip numbers
- Recording/replay, multiple teams UI — Not requested

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Relay server everyone connects out to** — rejected: Direct peer-to-peer / team VPN. NAT on every home network
- **Rust relay on owner's home server tinetti.net** — rejected: Node/Go on VPS, hosted Cloudflare Worker. Owner already hosts there; owner on LAN
- **Plain UDP with HMAC-SHA256** — rejected: WebSocket over TLS via WinHTTP. User preferred UDP for latency; HMAC keeps key off the wire
- **Configurable irsdk var list, self-describing packets** — rejected: Fixed ~40-byte struct. User wants broader telemetry for future overlays
- **20 Hz, <100 ms p95** — rejected: 60 Hz; 500 ms budget. User set the bar
- **Auto-watch whoever is driving + cycle hotkey** — rejected: Name in config; no auth. Least setup for spotting
- **Single-team relay fan-out** — rejected: Per-team routing. Critic: only one team exists
- **Shared vector file + log-file awk check** — rejected: grep for token; eyeball console. Critic blocker: token grep passed on mismatched bytes
- **Owner-run deploy gate before live test** — rejected: No deploy step. Critic blocker: live gate needed a running relay; server changes need owner approval
- **Cycle hotkey moved to Full** — rejected: In MVP. Critics: no goal needs it
- **JSON packets via picojson/serde_json, HMAC tag + body; sender car geometry in packet** — rejected: Custom binary, Protobuf (nanopb+prost), MessagePack, Avro. Zero new deps; self-describing fits configurable vars; ~600 B under 1200 cap at 20 Hz

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Wire format + Rust relay
  ├── C++ publisher + receiver + remote overlay  (blocked by Wire format + Rust relay)
        └── Live team test  (blocked by C++ publisher + receiver + remote overlay, Deploy relay to tinetti.net)
  └── Deploy relay to tinetti.net  (blocked by Wire format + Rust relay)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Team Telemetry Relay contract (team-telemetry-relay) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Wire format + Rust relay _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/team-telemetry-relay/spec-phase-1.md
   ```

2. **Phase 2** — C++ publisher + receiver + remote overlay _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/team-telemetry-relay/spec-phase-2.md
   ```

3. **Phase 3** — Deploy relay to tinetti.net _(blocking)_

   ```bash
   # Review: Deploy relay to tinetti.net
   ```

4. **Phase 4** — Live team test _(blocking)_

   ```bash
   # Review: Live team test
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
