# Implementation Spec: Layout auto-save - Phase 1 (Remove sharing over the relay)

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

This phase only deletes. Export and Import don't depend on sharing: `PortableLayout` is in `LayoutFile.h`, and `portableLayout()` and `addPortableLayout()` are in `main.cpp`. After it the app sends and reads only telemetry packets. Saving, Reset and the bar stay as they are until phase 2, except that "Share with teammates" leaves the "⋯" menu.

Delete from the outside in: page, commands and state, main loop, `TeamTelemetry`, `LayoutShare`, tests, documentation. The compiler finds what is left. Don't leave stubs, comments about what was removed, or unused helpers.

The relay stays as it is, also its Rust tests: it passes packets on without reading their content, and older versions still share through it. `installer/sign-update.sh`, update "offers" (`updateOffer`, `FakeUpdateServer.Offer`) and `VrShared.h` have nothing to do with this.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Sharing by file only** — rejected: keeping Share with teammates next to it. John's choice: one way to share, and much less code.
- **Stop sending the "shares" flag** — rejected: keep sending it for older versions. They would wait for an answer that never comes. Known effect: an older version that shares says that the newer one "needs a newer version of Slide Guide".
- **Every change is saved in the open layout by itself** — rejected: changes kept only by Save. Phase 2 does this.
- **Export and Import on the bar, the rest in the "⋯" menu** — rejected: everything on the bar, or everything in the menu. Phase 2 does this.
- **The full smoke run is checked from its saved output** — rejected: starting the full run as the check. A check is stopped after 120 s, and the full run takes about 267 s.

## Feedback Strategy

**Inner-loop command**: `grep -rnEi 'LayoutShare|ShareSender|ShareInbox|ShareAnswer|encodeShare|sendShare|shareLayout|addShared|dismissShared|team_share|cantShare|canShare|onlinePeers|team_offers|team_takeOffer|PanelOffer' --include='*.cpp' --include='*.h' --include='*.vcxproj' --include='*.filters' --include='*.html' --include='*.ps1' . ` (instant; what is still to go), then `tests/sim-pc.sh unit`

**Playground**: the unit tests on the Sim PC, and `ui/panel.html` in a normal browser, which shows sample state.

**Why this approach**: for a removal, the grep says what is left and the compiler and the telemetry tests say what broke.

## File Changes

### New Files

None.

### Modified Files

| File Path | Changes |
| --- | --- |
| `ui/panel.html` | Remove the menu item, `#shareWhy`, `#offers`, `#offersSpoken`, their CSS, `renderOffers()`, `createOffer()`, `offerText`, `knownOffers`, the `news` mark of `#tabPanels` (keep that of `#tabSettings`), `canShare` and `offers` in the sample state |
| `PanelMessages.h` | Remove `ShareLayout`, `AddShared`, `DismissShared`, `PanelCommand::share`, `PanelOffer`, `PanelState::canShare` and `offers`, and their comments |
| `PanelMessages.cpp` | The same in `parsePanelCommand()` and `panelStateJson()`; the include |
| `main.cpp` | Remove the include, the three commands, the variable `sharing`, `canShare` and `offers` in `buildPanelState()`. `setLayoutNote` then only sets `layoutNote`: assign directly |
| `TeamTelemetry.h` | Remove `Packet::shares`, `Datagram`, `ShareAnswer`, `encodeShare()`, `encodeAnswer()`, `onlinePeers()`, the `team_*` functions for sharing, the forward declaration of `Offer`. `decodeDatagram()` keeps only the form that reads telemetry |
| `TeamTelemetry.cpp` | The same, and `encodeOther()`, `sendShare()`, `g_share`, `g_inbox` |
| `LayoutFile.h` | The comment: only for a file |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | Remove `LayoutShare.*` |
| `tests/telemetry_tests.cpp` | Remove the `sharing` suite and its helpers. In the telemetry tests: no `shares`; a test that packets from older versions are dropped |
| `tests/smoke.ps1` | Remove the case `share`, `Test-Share`, and in `FakeRelay` `DriveSharing`, `Share`, `Shared`, `Lose` and what only they use |
| `tests/sim-pc.sh` | Remove `share` from `smoke_cases` |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Remove sharing over the relay |

### Deleted Files

| File Path | Reason |
| --- | --- |
| `LayoutShare.h` | Only for sharing over the relay |
| `LayoutShare.cpp` | The same |

## Implementation Details

### Telemetry packets

**Pattern to follow**: the reading of `app` in `TeamTelemetry.cpp`, for how unknown content is treated

**Overview**: a packet with `share` or `got` from an older version has no `slip` and `geom`, so the ordinary checks already refuse it.

```cpp
bool decodeDatagram( const uint8_t* buf, size_t len, const std::string& key, Packet& out );   // the only form left
```

**Key decisions**:

- No special case for the old packets. They must be dropped without an effect on the peer: neither its `seq` nor when it was last heard from. They never reach `peerAccept()`.
- An unknown `"shares":true` in telemetry from an older version is ignored, and the packet stays valid.

**Implementation steps**:

1. First add the test with two literal bodies, signed with the helper `signedBody()`: `{"v":1,"name":"Austin","seq":9,"ts":0,"share":{"id":9,"n":"Race","s":[2560,1440],"k":[[100,100,240,120,0,0,0,-0.6,0,0,0.3,0,"A"]]}}` and `{"v":1,"name":"Austin","seq":10,"ts":0,"got":{"from":"John","id":9}}`. Both must give false and leave `out` as it was. A third: telemetry with `"shares":true` is accepted.
2. Remove the code.
3. `tests/sim-pc.sh unit`.

**Feedback loop**:

- **Playground**: that test, before the removal
- **Experiment**: a share, an answer, telemetry with the flag, and telemetry without it
- **Check command**: `tests/sim-pc.sh unit`

### The page

**Overview**: the menu ends with "Export to file" and "Import file" after the line.

**Implementation steps**:

1. Remove the parts listed above. `arrange()` and `addButton()` stay if others use them; check each helper with grep.
2. The CSS rule for `.news::after` stays for `#tabSettings`. Correct its comment.
3. Open `ui/panel.html` in a browser: no error in the console, the menu opens, the arrow keys go through its items.

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser
- **Experiment**: open the menu, go down with the arrow keys past the last item, press Escape
- **Check command**: `bun test tests/panel-rules.test.js`

### Smoke tests

**Implementation steps**:

1. Remove the case in all three places: `ValidateSet` and the `switch` in `tests/smoke.ps1`, and `smoke_cases` in `tests/sim-pc.sh`.
2. `FakeRelay` must still refuse what the real relay refuses. Remove only what no other case uses; grep each member.
3. Run the cases that use the relay and the layouts.

**Feedback loop**:

- **Playground**: the Sim PC
- **Experiment**: a case with a teammate, one with two, and the layouts
- **Check command**: `tests/sim-pc.sh smoke layoutfile lineup drivers`

### Documentation

Remove the two paragraphs in `README.md` ("Share with teammates", "When a teammate shares a layout"), the two points in `installer/README.txt`, and in `CLAUDE.md`: "Sharing layouts", the mentions in the lists of unit tests and smoke cases, the packets under "Team telemetry", `canShare` and `offers`. Say in `CLAUDE.md` under "Team telemetry" in one sentence that versions up to 2026.12.29 also sent `share` and `got` packets, which are dropped, so nobody uses these names again for something else.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Old share and answer packets are dropped; the flag is ignored; everything else as before |

**Key test cases**:

- A valid `share` and a valid `got` packet return false and change nothing
- Telemetry with and without `"shares":true` gives the same packet
- `shareLayout`, `addShared` and `dismissShared` are rejected by `parsePanelCommand()`

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | `layouts`, `layoutfile`, `lineup`, `drivers`, `status` still pass |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Telemetry | An old share packet counts as life of a peer | An older version shares | A teammate looks online with old data | The test on the peer table; such packets never reach `peerAccept()` |
| Telemetry | An older version waits or blames the newer one | It shares while a newer one is online | "John needs a newer version of Slide Guide" | Accepted, see the decisions; the release notes tell them to update |
| Page | A removed element is still used | A forgotten `$("offers")` | The page stops rendering | The inner-loop grep, and the page opened in a browser |
| FakeRelay | It gets less strict than the real one | Too much removed | Tests pass where the real relay refuses | Leave its checks alone; `Assert-Relay` stays at the end of each case |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/check-test.sh
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke layouts layoutfile lineup drivers status
# the contract's check for this phase
test ! -e LayoutShare.h && test ! -e LayoutShare.cpp && ! tests/sim-pc.sh cases | grep -qx share && { grep -nEi 'LayoutShare|ShareSender|ShareInbox|ShareAnswer|encodeShare|sendShare|shareLayout|addShared|dismissShared|team_share|cantShare|canShare|Share with teammates|teammate shares a layout' *.cpp *.h *.vcxproj *.filters ui/panel.html tests/*.cpp tests/*.ps1 tests/*.sh tests/*.vcxproj README.md installer/README.txt CLAUDE.md; test $? -eq 1; }
```

The test that the three commands are rejected would match that grep. Build their names from parts there, for example `std::string( "share" ) + "Layout"`.

## Rollout Considerations

- **Rollback plan**: revert the commit. Settings and files don't change.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
