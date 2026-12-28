# Implementation Spec: Panel Layouts - Phase 3, Share with teammates

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

This branch is built on top of `feat/metrics-palette` (John, 2026-12-28), which is finished but not merged yet. Its code is in this worktree.

A shared layout is one packet of its own on the relay, signed like the others. It has no `slip` or `geom`, so older versions drop it. The sender repeats it every second until everyone online has answered, for at most 10 seconds.

Start by measuring the largest packet (4 stacks of 5 panels with 5 metrics each, two names of 32 four-byte characters). If it doesn't fit in 1200 bytes, stop and ask John: the contract has no other way.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Sharing by file and through the app** — rejected: A code to copy and paste. John's choice
- **Teammates choose Add or Dismiss** — rejected: Adding it to their list without asking, or picking one receiver. John's choice; nothing changes while someone drives
- **John alone does the real checks, and sharing is tested with a simulated teammate** — rejected: A real test with Austin or Pauly. John's choice
- **A shared layout travels in packets of its own** — rejected: An extra field in telemetry packets. Older versions drop such packets whole, and telemetry keeps its size and rate
- **A shared layout is one packet with short codes for metrics** — rejected: Splitting it into numbered parts. Critic finding: there are only 36 metrics, so the largest layout is estimated at 900 of 1200 bytes. Measured first in that phase; if it doesn't fit, John decides.
- **The simulated relay in the smoke tests gets the real relay's rules** — rejected: Counting packets, as it does today. Critic blocker: sharing could pass every test and still be dropped by the real relay, and John tests without a teammate

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests for the packets, then `FakeRelay` with the real relay's rules.

**Why this approach**: John tests without a teammate, so the simulated one must be as strict as the real one.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `LayoutShare.h`, `LayoutShare.cpp` | The compact form, sending and receiving as pure code with a clock passed in |

### Modified Files

| File Path | Changes |
| --- | --- |
| `TeamTelemetry.h`, `TeamTelemetry.cpp` | Checking and reading a datagram apart from telemetry; `shares` in telemetry; sending and receiving layouts and answers |
| `main.cpp` | Commands and state |
| `PanelMessages.h`, `PanelMessages.cpp` | `shareLayout`, `addShared`, `dismissShared`; `offers` and `canShare` |
| `ui/panel.html` | Share with teammates in the menu, and the offers |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suite `sharing` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | `FakeRelay`, case `share` |
| `relay/src/lib.rs` | Only a test: a layout and an answer are passed on |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Sharing |

## Implementation Details

### Packets

```
{"v":1,"name":"John","seq":9,"ts":0,"share":{"id":9,"n":"Race","s":[2560,1440],"k":[[x,y,w,h,top,vx,vy,vz,yaw,pitch,vw,vh,"A/J,CD"]]}}
{"v":1,"name":"Austin","seq":7,"ts":0,"got":{"from":"John","id":9}}
```

- A metric is one character from a fixed table of 36 (`A`-`Z`, `0`-`9`): driver x 9 + graph. `,` between panels, `/` before the background. The table may only grow; a unit test holds it as text.
- An unknown character is left out. What is read goes through `layoutFromJson()`, so its limits apply.
- `id` is the `seq` of the first attempt. Every attempt and every answer gets a new `seq` from the same `g_seq` as telemetry: the relay drops anything that isn't higher.
- Split `decodePacket()`: checking the tag and the JSON first, then telemetry or a layout. A layout never reaches `peerAccept()`.
- Telemetry gets `"shares":true`, driving or not. That says who can receive; version numbers can't, because they are only chosen at a release.

### Sending and receiving

```cpp
struct ShareSender     // one at a time; a new one replaces it
{
    void start( const PortableLayout& p, const std::vector<std::string>& to, double now );
    bool due( double now );                         // send again?
    void got( const std::string& from, uint64_t id );
    std::string line( double now ) const;           // "Received by Austin. Not received by Pauly."
};
struct Offer { std::string from; uint64_t id; PortableLayout layout; };
struct ShareInbox      // the latest offer of each teammate, until the app exits
{
    bool receive( const Offer& o );                 // false: seen before. The answer is sent either way.
    std::vector<Offer> offers;
};
```

- Online means heard from in the last 10 seconds. Those without `shares` are named at once: "Pauly needs a newer version of Slide Guide".
- After 10 seconds: "Not received by Pauly".
- An offer with an `id` that isn't higher than the last one from that teammate is not shown again, also after Add or Dismiss.
- `addShared` centers the layout, adds it under a free name and doesn't open it. The command has the teammate and the `id`, and is ignored if that offer is gone. With 20 layouts it stays, with "Delete a layout first".
- Share is disabled without a team key or anyone online, and says why.
- The offer shows on the Panels tab, and a dot on that tab while Settings is open. It never opens the window.

**Feedback loop**:

- **Playground**: `test_sharing()`, printing `suite sharing: ok`, with a relay of a few lines that applies the `seq` rule
- **Experiment**: the largest layout; lost first packets; lost answers; the same one twice; an old `id`; a damaged tag; a packet of 1201 bytes; no teammate online
- **Check command**: `tests/sim-pc.sh unit`

### FakeRelay

- Check what the real one checks (`verify()` and `handle()` in `relay/src/lib.rs`): tag, `v`, name, size, and a `seq` that is higher than the last of that name. Count what is refused; every case that uses it should end with none.
- Drop the first packets of a shared layout and the first answers, on request.
- A driver can answer, not answer, or be too old. A driver can share a layout, also twice.

**Feedback loop**:

- **Playground**: `lineup`, which uses `FakeRelay` already, to see that the stricter rules change nothing
- **Experiment**: send repeats with the same `seq` and see the case fail
- **Check command**: `tests/sim-pc.sh smoke share`

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Packets | Dropped by the relay | A repeat with an old `seq` | Never arrives | One counter; the rule in both simulated relays |
| Packets | Too large | Long names in a full layout | Can't be sent | Measured first; the largest case is a unit test |
| Receiving | Screen changes while driving | A layout that opens by itself | Dangerous distraction | Only added, never opened |
| Receiving | A flood of offers | A teammate shares over and over | The window fills up | One per teammate |
| Receiving | The teammate changed their name | A new name during the 10 seconds | "Not received" though it was | Accept |

## Validation Commands

```bash
cargo test --manifest-path relay/Cargo.toml
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke share lineup choices reference status
```
