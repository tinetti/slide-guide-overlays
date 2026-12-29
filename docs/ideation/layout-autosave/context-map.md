# Context Map: layout-autosave

**Phase**: 2 (phase 1 is done, commit 4c33fd8; its map is at the end)
**Gates**: 5/5 ready
**Verdict**: GO

Line numbers in the phase 2 part are from commit 4c33fd8 with a clean tree. The spec's own line numbers are from before phase 1 and are off (see "Where things are"). Paths are relative to the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-layout-autosave`.

## Gates

| Gate                 | Status (phase 2) | Evidence | Phase 1 |
| -------------------- | ---------------- | -------- | ------- |
| Scope clarity        | ready | The spec names every file and function; a grep for `unsaved`, `saveLayout`, `resetLayout`, `leaving` and `hasUnsaved` found matches only in those files. | ready |
| Pattern familiarity  | ready | Read `Layouts.h/.cpp`, the layout code and loop in `main.cpp`, `Overlay` placement code, the page's bar and layout script, the layout unit tests, and the smoke cases `layouts`, `layoutfile` and `zoom`. | ready |
| Dependency awareness | ready | All callers of `readLayout()` / `writeLayout()`, `layoutsFromJson()`, `ensureLayouts()` and `applySavedPos()` are listed below. | ready |
| Edge case coverage   | ready | The spec's tables, plus the cases found in the code (see "Edge cases, phase 2"). | ready |
| Test strategy        | ready | Commands are in the spec. `bun test tests/panel-rules.test.js` passes now (73), and the Sim PC answers over SSH. No build or smoke run was started by the scout. | ready |

## Where things are

- **`Layouts.h/.cpp`**: `layoutsFromJson()` h:28, cpp:58-95 (an unknown `open` becomes the first layout at :92-93: that is where "open was found" must be reported); `fileText()` cpp:116-122 (static, use it to compare with every saved layout); `ensureLayouts()` cpp:134; `hasUnsaved()` cpp:139; `saveLayout()` cpp:145; `openLayout()` cpp:157; `addLayout()` cpp:167. Comments about unsaved changes or Reset: h:3-5, h:46-47.
- **`main.cpp`**: `changeLayout()` :170; `g_layouts` :233; `setLayouts()` :236; `loadLayouts()` :245-253; `isLayoutsCommand()` :255; `changeLayouts()` :264-309; comment on `portableLayout()` :313; `addPortableLayout()` :332; `syncStacks()` :348; `g_selectedStack` / `selectStack()` :386-401; `handleConfigChange()` :411; state :543-544; start :595-596; `keysUnsaved` :647; `setUiEdit` :670; `openPanels` :706-721; rename of the user as a mate :773-783; `applySavedPos()` loop :816-818 (spec says 829); command loop :853-905; nudge :1047-1060 (spec says 1092); zoom keys :1061-1073.
- **`Overlay.h`** :76-78, :130; **`Overlay.cpp`** `placedByUser()` :535-550, `applySavedPos()` :552-558, `nudgeVr()` :605.
- **`PanelMessages.h`**: enum :17; `unsaved` :37; state :100; command comments :136-140. **`PanelMessages.cpp`**: :252-264; state :562.
- **`ui/panel.html`**: CSS :43-66, :53 and :209 (the dot); bar :237-259 (spec says 246-275); question :260-265; script :1160-1312; call of `askAfterRefusal()` :1573; sample state :1593. The comment at :708 mentions `askFirst()`: keep that name or change the comment.
- **`tests/telemetry_tests.cpp`**: `parsed()`, `layoutsText()`, `reread()`, `threeLayouts()`, `panelCount()` :5402-5437; `test_layouts()` :5439 (Save and Reset :5458-5463); `test_layouts_unsaved()` :5549; `test_layouts_old_formats()` :5594; `test_layouts_commands()` :5614-5647; the `layouts` suite in `main()` :6677-6685 is the model for `autosave`.
- **`tests/smoke.ps1`**: `Test-Zoom` :4182-4184, :4215; `Get-Bar` :4261-4272; `Test-Layouts` :4275-4475; `Test-LayoutFile` :4479 (marks "!" at :4502, :4519, :4541; `saveLayout` at :4562). Helpers: `Set-Layout` :1555, `Get-Stack` :1589, `Get-Overlay`, `Get-VrPlaces` :3968, `[Win]::DragIn` :435, `[Win]::PostHotkey` :461. Hotkey ids: select 5, right 101, up 102 (`Test-VrStacks` :3982).
- **Documentation**: `README.md` :92-95 and :182 (spec says 184; it says a VR placement is an unsaved change until "Save"); `installer/README.txt` :105-114; `CLAUDE.md` :106, :109, :148 and the "Layout files" point after it.

## Key Patterns, phase 2

- `Layouts.cpp:139-155` (`hasUnsaved()`, `saveLayout()`) - pure functions that return false and change nothing when impossible. Comparison is on file text, which rounds to 2 decimals.
- `Layouts.cpp:134` (`ensureLayouts()`) - the model for `settleLayouts()`. `addLayout()` already gives "My layout" a number when the name is taken, and `openLayout()` leaves the teammates alone.
- `main.cpp:236-242` (`setLayouts()`) - changes `g_layouts` and the config in memory; callers save.
- `main.cpp:264-309` (`changeLayouts()`) - works on copies `l` and `inUse` and writes them only if `ok`. Take these copies after `keepLayout()`, or its change is overwritten by the old copy.
- `ui/panel.html:248-258` - the "more" button and its menu; arrow keys use `button:enabled`, so removing items needs no change there.
- `tests/telemetry_tests.cpp:5549-5591` - the numbers whose text changes in the file, and changes undone by hand.

## Dependencies, phase 2

- `OverlaySlipAngleFrontRear::writeLayout()` - all writers of the stacks: `main.cpp:204` (`changeLayout()`), `:224` (`convertLayout()`, before `loadLayouts()`), `:307` (`changeLayouts()`), `:778` (rename of a mate: only teammates, needs no `keepLayout()`), and `OverlaySlipAngleFrontRear.h:434` (`writePlacement()`, from `placedByUser()` and `nudgeVr()`).
- `layoutsFromJson()` - consumed by `main.cpp:248` and the unit tests (:5424, :5491, :5499, :5510, :5517, :5606). Add a new result as a last parameter with a default, so those calls keep compiling.
- `ensureLayouts()` - consumed by `main.cpp:251` and the tests :5447, :5556, :5580, :5607. Keep it (`settleLayouts()` can call it), or change these tests.
- `Overlay::applySavedPos()` - called only at `main.cpp:818`; not virtual.
- `PanelState::unsaved` -> `panelStateJson()` -> `ui/panel.html` and `state.unsaved` in the smoke tests. Change all together.
- `loadSettings` - every smoke case that uses `Set-Layout` goes through `loadLayouts()`. `Set-Layout` removes the whole `Layout` section first, so there is no saved layout then and the first row of the table applies.

## Conventions, phase 2

As in phase 1. Also: constants are `static const` in the header; the time is passed in as a parameter in pure code; `std::chrono::steady_clock` or `GetTickCount64()` is real time, `clock_sec()` is not.

## Edge cases, phase 2

- **Removing a step after a burst that ends where it began**: set `lastKey` to long ago as well. Otherwise the next key press within a second goes into the older, unrelated step.
- **A call without a change must not touch `lastKey`**, because `keepLayout()` is called in many places where nothing changed.
- **`keepChange()` with no stacks in use**: `hasUnsaved()` is true then, but `saveLayout()` refuses. Add no step.
- **A key press right after a drag**: both can be handled in one run of the message pump (`main.cpp:1027-1100`), before `applySavedPos()` runs. The nudge's `keepLayout( true )` would then take the drag into a key step. Calling `keepLayout()` just before `nudgeVr()` keeps them apart.
- **After a drag, save even if `keepLayout()` did nothing new**: the window procedure has already written `Layout.stacks` to the file, but not `Layout.saved`. Call `applySavedPos()` for every overlay; don't let `||` skip some. It should return true for a disabled overlay too, where `configChanged()` returns early.
- **Small steps**: `vr_move_step` below 0.01 can stay under the 2 decimals of the comparison. The change stays in the panels in use and is kept once it is large enough. No step until then.
- **A nudge at its limit** (90 degrees, -0.05 m) returns true without a change.
- **`openLayout` with the open id**: no change, and the steps stay.
- **A panel command and `openLayout` in one pass of the loop**: covered by `keepLayout()` after `changeLayout()` and at the start of `changeLayouts()`.
- **Undo of a removed stack**: `syncStacks()` makes a new overlay with the lowest free VR slot, and `handleConfigChange()` turns Move & resize on for it.

## Risks, phase 2

- **`settleLayouts()` returns nothing in the spec, but the caller must log that the panels in use were left out** (20 layouts, no open one). Let it return that, or compare before and after in `loadLayouts()`.
- **Don't write `Layout.stacks` at a start where the settings had none.** `readDuration()` (`OverlaySlipAngleFrontRear.h:87-100`) runs after `loadLayouts()` and uses "is there a `Layout.stacks`" to convert an old `scroll_speed`: 800 pixels without one, else the width of the first stack (1000 in the start layout). Writing the start layout there changes the time shown for users of very old settings. The smoke case `settings` (`tests/smoke.ps1:2027`) has a config with `scroll_speed`. Writing is needed only when the panels came from a saved layout.
- **The contract's check finds any "unsaved" in `ui/panel.html`**, also in comments and in the sample state. `answer(unsaved)` and the CSS class have to go too.
- **`answer()` loses its parameter**: check both listeners at :1308-1309, and `closeLayoutPart()`, which also uses `ask`.
- **Room on the bar**: the smallest window is 560 px wide (`WindowSize.h`), with 48 px of padding. Four buttons leave roughly 260 px (estimate) for the layouts, and while renaming the name field, Rename and Cancel share that space. Look at both states in a browser.
- **`handleConfigChange()` for Undo, never `openPanels()`**: `openPanels()` deletes all overlays and sets `g_selectedStack` to 0.
- **Time limits of the smoke tests**: a case is stopped after 120 s (`tests/sim-pc.ps1:216`), and a full run must stay under 300 s. The new `layouts` case has pauses of over a second in real time; its log lines "after N s" show how close it gets. Phase 1 removed the `share` case, which gives some room.
- **`Get-Bar` is used by `layouts` and `layoutfile`**: every expected text with "!" changes. After a change there is no mark to wait for any more: wait for the file, the rectangles, `state.canUndo` or the VR places instead, and wait for the page's state before the next click on a layout.
- **`vrstacks` asserts that nudges aren't in the file yet** (`nothing is saved yet`). `keepLayout( true )` must not save.
- **The sharing check of phase 1 is case-insensitive and reads the documentation too**: don't write "Share with teammates" or the old command names in the README files or `CLAUDE.md`.
- **The full run's file name is a hash of all files except `docs` and `*.md`**: do it last. A later change to a source file, also from a review, needs a new full run.
- **Sim PC**: smoke cases refuse to start while iRacing or the app runs there.
- **Decision log**: no contradictions. Checked in the code: everything reads the panels from `Layout.stacks`, `openPanels()` resets the selected stack, and several commands are handled in one pass of the loop.

---

# Phase 1 (done, commit 4c33fd8)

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
