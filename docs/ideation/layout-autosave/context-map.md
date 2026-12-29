# Context Map: layout-autosave

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Line numbers are from commit da9c6aa, before any change. Paths are relative to the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-layout-autosave`.

## Gates

| Gate                 | Status | Evidence |
| -------------------- | ------ | -------- |
| Scope clarity        | ready  | The spec names every file, and a grep for the sharing identifiers found matches only in those files (locations below). |
| Pattern familiarity  | ready  | Read the `app` handling in `TeamTelemetry.cpp:269-288`, `decodeDatagram()` / `decodePacket()` (:332-372), the command parser, the page's layout section, `FakeRelay` and the `sharing` suite. |
| Dependency awareness | ready  | `LayoutShare.h` is included only by `main.cpp:48`, `PanelMessages.cpp:4`, `TeamTelemetry.cpp:15`, `LayoutShare.cpp` and `tests/telemetry_tests.cpp`. All callers of the `team_*` sharing functions are in `main.cpp`. |
| Edge case coverage   | ready  | Old `share` / `got` packets, the `shares` flag, `out` unchanged on failure, leftover page elements, `FakeRelay` strictness, and self-matches of the contract's grep. |
| Test strategy        | ready  | Commands are in the spec. `bun test tests/panel-rules.test.js` passes today (73). The Sim PC's reachability was not checked by the scout. |

## Key Patterns

- `TeamTelemetry.cpp:275-284` - reading `app`: find, check the type, take it only if valid; otherwise it counts as not sent and the packet stays valid. Unknown keys are never looked at, so once the reading of `shares` (:286-287) is gone, the flag is ignored without any new code.
- `TeamTelemetry.cpp:332-372` - decodes into a local `Packet p` and assigns the output only on success. Keep that: it is what leaves `out` unchanged for old packets.
- `TeamTelemetry.cpp:289-296` - missing `slip` or `geom` returns false. This already refuses old `share` and `got` packets; no special case is needed.
- `tests/telemetry_tests.cpp:63-75` - `decodeStr()` and `signedBody()`. `test_packet_version()` (:6535) is the model for "this field is ignored" tests; `peerAccept()` tests are at :236-246.
- `tests/telemetry_tests.cpp:7024-7043` - suites: remember `g_failures`, run, print `suite X: ok`.

## What to remove, by file

- **`main.cpp`**: include :48; `canShare` and `offers` :547-549; `sharing` :656; `setLayoutNote` :659-663 (replace all calls with `layoutNote = ...`: :840, :848, :853, :884, :892, :898); the three commands :902-926; the ternary at :1055 becomes `layoutNote`. `portableLayout()` (:315), `addPortableLayout()` (:334) and `NO_ROOM_FOR_LAYOUT` stay: export and import use them.
- **`PanelMessages.h`**: enum :17; the end of the comment on `text` :27; `share` :38; `PanelOffer` :48-49; :105 comment ("or a shared layout"); `canShare`, `offers` :106-107; command comments :151-153.
- **`PanelMessages.cpp`**: include :4; :270-282; the `offers` array :492-500; :588-589. `validDriverName()` and `layoutName()` stay in use.
- **`TeamTelemetry.h`**: forward declarations `Offer` and `PortableLayout` :18-19 (both unused afterwards); `shares` :35; :60-75; `onlinePeers()` :112-113; :152-156.
- **`TeamTelemetry.cpp`**: include :15; :61-62; `encodeOther()`, `encodeShare()`, `encodeAnswer()` :146-170; :286-287; the share and got branches in :332-372; `onlinePeers()` :513-520; `g_share`, `g_inbox` :603-604; resets :665 and :722; `sendShare()` :761-770; the branches in `receive()` :787-807; `p.shares = true` :862; the call :984; :1038-1076.
- **`LayoutFile.h`**: comment :3 ("for a file or a teammate").
- **Project files**: `iron.vcxproj:164,202`; `iron.vcxproj.filters:33,67` (remove the whole element with its `<Filter>` child); `tests/telemetry-tests.vcxproj:84,109`.
- **`tests/telemetry_tests.cpp`**: header comment :2 ("and sharing them"); include :32; `shares` in `test_largest_packet()` :816 and :826; everything from `// ---- Sharing layouts ----` (just before :5830) up to `test_vr_slot_places()` (:6198), including `panelCodes`, `largestShared`, `decodeShared`, `isTelemetry`, `TestRelay`; the calls :7034-7043. `portable()`, `stacksText()` and `largestLayout()` stay: the layout file tests use them.
- **`tests/smoke.ps1`**: `ValidateSet` :5; `Driver.Shares` and `Answers` :1007; `shared`, `answered`, `loseShares`, `loseAnswers` :1015-1016; `DriveSharing` :1040-1041; `Shared`, `Answered`, `Lose`, `Share` :1046-1063; the end of `FromApp()` after the refusal check (from `ContainsKey("got")`); the `shares` part of the packet at :1179; `Test-Share` :4632-4766; the switch :5088.
- **`tests/sim-pc.sh`**: `share` in `smoke_cases` :11. `tests/check.sh` reads the list from there, and `check-test.sh` uses stand-ins, so neither changes.
- **`ui/panel.html`**: CSS :63-68; the selector and comment at :194; :261-262; `#offers` :274; `#offersSpoken` :404; :1194-1195; `knownOffers`, `renderOffers()`, `offerText`, `createOffer()` :1223-1260; the listener :1350; the call :1471; sample state :1647. The sample `layoutNote` at :1646 ("Received by Austin. Not received by Pauly.") is a sharing text too: replace it with an import or export one.
- **`README.md`**: :96-97. **`installer/README.txt`**: :115-119.
- **`CLAUDE.md`**: :23 (list of unit tests and `LayoutShare.h`), :40 and :45 (`share` case), :49 ("sharing"), :106 ("Share" and "the ones that teammates shared"), :150 (whole point), :237 (replace with the one sentence about the old `share` and `got` packets).

## Dependencies

- `TeamTelemetry.h` `decodePacket()` - consumed by `decodeStr()` in the unit tests; `decodeDatagram()` - by `receive()` (`TeamTelemetry.cpp:789`), `decodePacket()` and the sharing tests.
- `TeamTelemetry.h` `team_*` sharing functions - consumed only by `main.cpp`.
- `PanelState::canShare`, `offers` - `main.cpp` -> `panelStateJson()` -> `ui/panel.html`. Remove all three together, or the page reads undefined values.
- `LayoutFile.h` - stays; `main.cpp:47` includes it itself. `screenSide()` is still used by `LayoutFile.cpp:80-81`.
- `picojson.h` - after the include of `LayoutShare.h` goes, `TeamTelemetry.cpp` still gets it through `Config.h:30`, and `PanelMessages.cpp:10` includes it itself.
- `arrange()` and `addButton()` in `ui/panel.html` - still used by the layouts, stacks, chips and drivers. Keep them.
- `FakeRelay` - used by the other cases with teammates through `Drive`, `DriveData`, `DriveLap`, `DriveGears`, `DrivePlan`, `Received` and `Refused`. `Quoted()` and `CultureInfo` stay in use.
- `relay/src/lib.rs:243,258` - Rust tests with `share` and `got` bodies. Leave them, as the spec says.

## Conventions

- **Naming**: camelCase functions, `team_` prefix for the telemetry runtime, `g_` globals, `test_x()` for tests.
- **Imports**: quoted local headers, mostly alphabetical; new or removed source files are edited by hand in the project files.
- **Error handling**: parsers return false and change nothing; refused window commands are logged with `loggedCommand()`.
- **Types**: plain structs with default values; comments explain fields at the end of the line.
- **Style**: spaces inside parentheses, braces on their own line, few and plain comments. No comments about what was removed.
- **Testing**: `CHECK()` in one executable on the Sim PC; smoke cases in PowerShell, with `Assert-Relay` at the end of cases with teammates.

## Edge cases

- `share` and `got` packets with a valid signature: false, `out` unchanged, no entry or `lastSeen` change in the peer table.
- Telemetry with `"shares":true`, or with a malformed value, gives the same packet as without it.
- An echo stays valid whatever else it contains.
- Behaviour that changes: telemetry that also has a `share` or `got` key was refused (test at :5972) and will now be accepted. No version sends that, so the old assertion just goes.
- The page's menu: the first item after the line is now "Export to file"; the arrow keys use `button:enabled`, so they need no change.

## Risks

- **Two decoders with one signature**: the spec keeps `bool decodeDatagram( buf, len, key, Packet& out )`, which is exactly what `decodePacket()` already is. Keep only one. By the spec that is `decodeDatagram()`: move the comment of `decodePacket()` (`TeamTelemetry.h:56-59`) to it and change `decodeStr()`.
- **The contract's grep is case-insensitive and also reads tests and documentation**. Build the three command names from parts in the new test, and don't write them or "teammate shares a layout" in `CLAUDE.md` or comments. The words `share` and `got` alone don't match.
- **The new packet tests pass before the removal too**, because `decodePacket()` already refuses these packets. Only the test that the three commands are rejected fails first.
- **`FakeRelay` must stay as strict as before**: leave `Check()`, `lastSeq`, `refused` and `received++` alone.
- **`ui/panel.html` has no automated check for its rendering on the Mac**: `panel-rules.test.js` covers only the metric rules. A forgotten `$("offers")` or `$("shareWhy")` stops `render()`, so open the page in a browser.
- **`#tabPanels` also loses its `title`**, which only `renderOffers()` sets.
- **Leave phase 2's parts alone**: Save, Reset, `unsaved`, `leaving`, `ask` and the dot on the layout button.
- **Sim PC**: build, unit and smoke runs need `john@skytech.local`; whether it is reachable now is not verified. Smoke cases refuse to start while iRacing or the app is running there.
- **Decision log**: no contradictions. The known effect was confirmed in the code: without the flag, an older version puts this one in the "needs a newer version" list (`TeamTelemetry.cpp:517`, `LayoutShare.cpp:224`).
