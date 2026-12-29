# Context Map: panel-layouts

**Phase**: 3 (Share with teammates)
**Gates**: 5/5 ready
**Verdict**: GO

Extends the maps of phases 1, 2 and 4, which are kept below. Built so far: phase 1 as `f7063ca`, phase 2 as `c1a2a72`, phase 4 as `84e9958`. Phase 3 is the last one and builds on all of them. This is from reading code only: no build or test was run. Paths are relative to `the worktree`. Line numbers in the phase 3 part are as of `84e9958`; those of phase 4 as of `c1a2a72`; those of phase 2 as of `f7063ca`; those of phase 1 as of `a1e58a0`.

## Gates

| Gate | Status (phase 3) | Evidence | Phase 4 | Phase 2 | Phase 1 |
| --- | --- | --- | --- | --- | --- |
| Scope clarity | ready | The spec names every file, the packets, the two structs, the commands and the state keys. `LayoutShare.*` doesn't exist yet. Small gaps are under Open Points with a proposal. | ready | ready | ready |
| Pattern familiarity | ready | Read `TeamTelemetry.h/.cpp` and `relay/src/lib.rs` in full, `LayoutFile.*`, the layout code in `main.cpp` and `ui/panel.html`, `PanelMessages.*`, and `FakeRelay`. | ready | ready | ready |
| Dependency awareness | ready | All callers of `decodePacket()`, `encodePacket()`, `peerAccept()` and `team_*()` were found with grep; the eight smoke cases that use `FakeRelay` are listed below. | ready | ready | ready |
| Edge case coverage | ready | Concrete list below, including an `id` that the existing number parsing can't take. | ready | ready | ready |
| Test strategy | ready | `~/.cargo/bin/cargo test --manifest-path relay/Cargo.toml`, `tests/sim-pc.sh build`, `unit` (expects `suite sharing: ok`), then `smoke share` and the eight cases with `FakeRelay`. | ready | ready | ready |

---

# Phase 3: Share with teammates

## The size, estimated

The spec wants this measured first. A calculation by hand (Python, not the app's code) for 4 stacks of 5 panels with 5 metrics, both names 32 four-byte characters, every number at its limit:

- 914 bytes including the tag, with two decimals and a `seq` as it is today; 920 with the largest `seq` (2^53 - 1).
- 1040 bytes if the numbers were written with `%.9g`, as telemetry is. So two decimals, picojson's default here and what layout files have, are enough; don't switch `fractional_format()`.
- `picojson` writes `/` as `\/` (`picojson.h:547`), so the separator before the background takes two bytes. This is included.

It fits in 1200 with room. Still measure it in the unit test with the real encoder before going on, as the spec says.

Telemetry grows by 14 bytes for `"shares":true`. Its largest packet is about 845 bytes by the same kind of calculation, so nothing is pushed out except perhaps a team var.

## Key Patterns

- `TeamTelemetry.cpp:172-273` `decodePacket()` - the function to split. :174-220 is common: size, tag in constant time, JSON in a `try` for `std::overflow_error`, `v`, name of 1 to 32 characters, `seq` up to 2^53, `ts`. :222 reads `echo`, and from :225 on it is telemetry; :239-246 refuses a packet without `slip` and `geom`. That is why older versions drop a layout.
- `TeamTelemetry.cpp:100-128` `encodePacket()` - the end (:124-127) makes tag plus body. Move that into a small function for layouts and answers too.
- `TeamTelemetry.cpp:44-98` `encodeBody()` - put `shares` next to `app` (:57), outside the driving parts. `Packet` (`TeamTelemetry.h:23`) gets `bool shares`. An echo has none.
- `TeamTelemetry.cpp:627-656` `receive()` - own name and echoes first, then `peerAccept()`. Layouts and answers branch off here, only if the name isn't mine and it is no echo.
- `TeamTelemetry.cpp:683-732` `sendPacket()` - `++g_seq`, `sendto()`. Layouts and answers use the same counter and socket, but aren't added to `g_unechoed` or `g_sent`.
- `TeamTelemetry.cpp:776-814` `team_tick()` - where a repeat that is `due()` is sent. The clock is `nowSec()`.
- `TeamTelemetry.cpp:385` `outdatedPeers()` - a pure function over `PeerTable` with a runtime wrapper (:845). Do "who is online, and who of them can receive" the same way, with `now` passed in. The 10 seconds are already used at :749.
- `LayoutFile.h:12` `PortableLayout`, `LayoutFile.cpp:51-85` `parseLayoutFile()` - the order of checks to copy: `layoutName()`, `layoutFromJson( ..., picojson::value() )`, no stacks means refused, `screenSide()` (static, :43; expose or repeat it).
- `Layout.cpp:73-136` `readPanel()` and `readStacks()` - expect objects with `id`, `panels`, `front`, `back`. Build that JSON from the compact form, with new ids from 1, and pass it to `layoutFromJson()`; then all limits apply.
- `main.cpp:320` `exportLayout()` - makes a `PortableLayout` of the panels in use under the open layout's name. Sharing needs the same; take the first four lines into a function.
- `main.cpp:332` `addPortableLayout( p, note )` - already centers, adds under a free name without opening, and gives the note or "Delete a layout first". `addShared` can use it as it is. Callers save and clear `keysUnsaved` (:796-800).
- `main.cpp:841-852` - branches for Export and Import, which change no setting. The three new commands belong here, not in `isLayoutsCommand()`, whose commands run through `changeLayouts()`.
- `PanelMessages.cpp:231` - commands without fields. `ui/panel.html:248-256` the menu, :1152 its handlers, :1037 the note, :1052 `createLayoutButton()` for elements made with handlers, :188-191 and :1278 the dot on the Settings tab.
- `docs/ideation/panel-layouts/mockup/panel-layouts.html:124, 132` - after Delete and a line: Share with teammates, Export to file, Import file. The offer is a row below the bar and the question: `Austin shared "Race"`, Add, Dismiss. After Add: `"Race" added`, the text that `addPortableLayout()` already gives. The mockup uses `innerHTML`; the page must not.
- `relay/src/lib.rs:28-87` - what `FakeRelay` must check. `verify()`: 33 to 1200 bytes, tag, JSON with whole `v`, `name` and `seq`, `v` is 1, 1 to 32 characters. `handle()`: `seq` higher than the last of that name, kept forever. Unknown fields are ignored and the packet is passed on unchanged, so the relay needs no change. Its tests have `pkt()`, `sock()` and `recv()` helpers; `forward()` (:207) is the one to copy.

## Changes per file

- `LayoutShare.h/.cpp` - the compact form both ways, `ShareSender`, `Offer`, `ShareInbox`. Pure, clock passed in.
- `TeamTelemetry.h/.cpp` - the split, `shares`, a decoder and encoder for the two new packets, and runtime functions: start sharing, whether it is possible and why not, the line to show, the offers, and dropping one.
- `main.cpp` - three commands in the loop, new values in `buildPanelState()` (:515).
- `PanelMessages.h/.cpp` - enum (:18), fields, the comment list (:99-137), `PanelState`, `panelStateJson()`. The names of layouts and teammates only, not the stacks.
- `ui/panel.html` - menu item, offers, dot on `tabPanels`, sample state (:1390-1413).
- `iron.vcxproj` :162 and :197, `iron.vcxproj.filters` :30 and :62, `tests/telemetry-tests.vcxproj` :82 and :104 (with `..\`) - next to `LayoutFile.*`.
- `tests/telemetry_tests.cpp` - suite `sharing`, called near :4333-4339 with the `g_failures` pattern. `largestLayout()` (:3509) and `portable()` (:3491) exist, but the largest one has 32-character names only for the layout and no extreme VR numbers; add those.
- `tests/smoke.ps1` - `ValidateSet` at :5, `FakeRelay` (:644), `Test-Share`, the `switch` at :3660. `tests/sim-pc.sh:11` `smoke_cases`.
- `relay/src/lib.rs` - one test.
- Docs - `README.md` :64-73 and the part on teammates, `installer/README.txt` :95-111, `CLAUDE.md`: unit tests (:23), the smoke case list, window commands (:97 on), layout files (:138), and the packets under Team telemetry (:204-215).
- `installer/package.wxs` needs no change: no new files are shipped.

## Dependencies

- `decodePacket()` / `encodePacket()` - called only in `TeamTelemetry.cpp` and by many unit tests (:53, :109-300, :657, :751, :4001). Keep both signatures; the tests then prove that telemetry didn't change.
- `peerAccept()` - `receive()` and unit tests. It stores `last` whole, so a layout that got there would wipe a teammate's data and stop their curves.
- `TeamTelemetry.h` is included by `main.cpp`, `iracing.cpp`, `IbtFile.cpp`, `ReferenceLap.cpp`, `OverlaySlipAngleFrontRear.h` and the tests. Including `LayoutShare.h` in it would bring `Layout.h` and, through `StackLayout.h` and `VrPublisher.h`, `windows.h` and D3D into all of them. Forward declarations of `PortableLayout` and `Offer` avoid that.
- `TeamTelemetry.cpp` must keep `winsock2.h` as its first include, before anything that includes `windows.h`.
- `Layout.h` and `ControlPanel.cpp` both define a `struct Panel`. Don't include layout headers in `ControlPanel.cpp`; this phase doesn't need to change that file.
- State JSON - `tests/telemetry_tests.cpp:543` checks for exactly **26** top-level keys. With `offers` and `canShare` it is 28.
- `team_init()` runs on every config change, also during the 10 seconds. It must not end sharing unless the key changed. `team_shutdown()` clears everything when the key is removed.
- `FakeRelay` is used by `status`, `stacks`, `graphs`, `metrics`, `lineup`, `menu`, `choices` and `reference`. The spec's command runs only four of these; run all eight after changing it.
- `Received` counts every packet of the app. `stacks` (:1719) and `menu` (:2281) measure rates with it, so keep its meaning.
- `tests/check.sh` gets the new case from `cases`.

## Edge Cases

- **The `id` is a wall-clock number**, about 1.77e12. `getIndex()` (`PanelMessages.cpp:36`) goes through a float and stops at 100000. `addShared` and `dismissShared` need a parser of their own: a whole double from 1 to 2^53 - 1. In JSON and JavaScript such a number is exact.
- **`seq` must be a whole number in the text**, because the relay reads a `u64`. picojson does this for whole numbers below 2^53.
- **Metric codes.** 4 drivers x 9 graphs = 36, so `A`-`Z` and `0`-`9` are used up. Write the table out in `LayoutShare.cpp` instead of calculating it from `GRAPHS`: a new graph in the middle of that list, or a tenth one per driver, would change all codes. A later one gets, for example, `a`.
- **A panel's text**: empty, only `/B`, two `/`, unknown characters only (the panel is left out), a sixth panel or stack, metrics that clash. `top` may then no longer fit the first panel if one before it was left out: add 1 for each, as `convertOldLayout()` does (`Layout.cpp:216`).
- **Entries of `k`** with too few numbers, texts instead of numbers, or 1e999. Decide between leaving out the stack and refusing the layout; more than 13 entries should be ignored for later versions.
- **A VR number that isn't finite** can't be written: picojson throws. `putNumber()` (`Layout.cpp:26`) leaves it out, but a list can't have gaps; write the default.
- **Both `share` and `slip` in a packet**, or `share` in an echo: an echo is an echo; anything else with `share` or `got` never counts as telemetry.
- **My own packets back.** The relay echoes a layout too, with its `seq`. `echoAccept()` finds no such packet and drops only older ones, so nothing breaks. With `ts` 0 it doesn't count for p95.
- **Answers** go to everyone. Count one only if `got.from` is my name and `id` is the one being shared. Answer again on each repeat, because the first answer may be lost.
- **Someone who wasn't in the list** answers, because they came online or changed their name. The spec accepts "Not received" for a changed name.
- **Everyone has answered**: stop repeating. **Nobody can receive** (all too old): send nothing, only name them.
- **A second share within 10 seconds** replaces the first; late answers to the first have the old `id`.
- **Seen before**: compare with the last `id` of that teammate, also after Add or Dismiss, so the inbox must remember it apart from the offers.
- **Add with 20 layouts** keeps the offer; Dismiss doesn't care. A newer offer from the same teammate that arrives just before the click has another `id`, so the command is ignored and logged.
- **A teammate restarts the app**: their `seq` starts from the clock again and is higher, so the next `id` counts.
- **The main loop stands still** while someone drags a stack or a dialog of the overlay is open. Repeats and answers wait; after more than 10 seconds the sender says "Not received", also if the packet arrives later. Rare, and the offer still shows.
- **Unsaved changes**: what is shared is the panels in use, as for Export. It doesn't clear the dot. The zoom isn't in it, because `readLayout()` has only saved places.
- **Names over the network** in the offers, the line and the log: `textContent` only. `layoutName()` refuses control characters in a layout's name; a teammate's name isn't checked for them.

## Conventions

The conventions of phases 1, 2 and 4 below still hold. In addition:

- **Threads**: everything here is on the main thread; there are none in `TeamTelemetry`.
- **Errors**: a damaged packet is dropped without a log line, as today. The team key is never printed.
- **Optional fields**: a malformed `shares` counts as not sent and the packet stays valid, as with `app` (`tests/telemetry_tests.cpp:4021-4035`).
- **Unit tests**: `signedBody()` (:59) signs any text, `decodeStr()` (:53) reads one. Each suite prints its line only without failures.
- **C# in the smoke tests** is compiled by Windows PowerShell. The existing code avoids newer syntax (no `out var`, no `$""`, no `?.`); do the same. `System.Drawing` and `System.Core` are the only references (:44), so reading JSON needs another one (`System.Web.Extensions`) or a few regular expressions.

## Smoke case

- `FakeRelay` uses one `seq` for all drivers, reads without checking (:685), and sends only what drivers send. It sends no echoes. The spec asks for the real one's checks, not for echoes; adding them could change other cases, where the user is also a possible teammate ("(relay)"). Leave them out, or run all eight cases if you add them.
- `Drive()` and `DriveData()` are older versions as far as sharing goes: no `shares`. They are the "too old" teammate. Only a new kind of driver sends `shares` and answers.
- Every case asserts at its end that nothing was refused. Put it before `Exit-App`, not in `finally`, where it would hide the real failure. The app starts more than once in some cases with the same name; its `seq` starts from the clock and stays higher.
- Dropping: the first packets with `share`, and the first answers, on request.
- "The panels on screen don't change" - compare `Get-Rects`, `Get-Layout` and `Get-StackText` before and after. "Telemetry goes on" - `Received` or the teammate's moving row.
- `Load-Settings` can write 20 layouts, as `layoutfile` does (:3395).
- A case ends after 120 s (`tests/sim-pc.ps1:212`), and each "not received" takes 10. Combine: one teammate who answers, one who doesn't and one too old in the same share.

## Risks

- **`cargo` isn't on the PATH** of this shell; it is at `~/.cargo/bin/cargo`. The spec's first command fails without the full path. Building writes to `relay/target`; check that it is ignored by git.
- **Two notes in one place.** `layoutNote` is a fixed text until the next layout command, while the line about sharing changes for 10 seconds. If the line is copied into `layoutNote`, it can overwrite the note about an import. Better: `layoutNote` for files and Add, and the sender's line only while no newer command cleared it.
- **Height of the page.** Offers add rows above the editor, one per teammate. `move` requires the page to fit and `#editor` to have at least 230 px. Look at two or three offers with the question open and at 560x600, and let the list scroll if needed.
- **Focus.** `render()` runs up to 4 times a second. Build the offers with `arrange()` and stable ids like the layout buttons, or a click or the keyboard focus on Add gets lost.
- **Disabled menu item.** `openMenu()` and the arrow keys skip disabled buttons, so the reason why Share is off must be visible without focusing it, for example as text below it or as its `title` as well.
- **Whom "online" counts.** The page's "is driving now" goes by one second, `team_names()` by the whole session, and sharing by 10 seconds. Don't reuse `heardFromMate`.
- **Order of building.** Phase 4 is already in, so its keys and docs are the starting point; the prior map's note "24 keys" is out of date.
- **Uncommitted files.** The context map and the notes of phases 1, 2 and 4 are only marked for adding in git, not committed. The code is.
- **Decision log.** No contradictions found. "36 metrics" is right (4 drivers x 9 graphs in `Rows.h:50`), 900 bytes is close to the estimate above, older versions do drop such packets, and today's `FakeRelay` indeed only counts.

## Open Points

For the builder to decide and write down; none blocks the start.

- **What `canShare` is.** Proposal: a text, empty when sharing is possible, else the reason: no team key, or no teammate online. Also when my own name isn't known yet, since nothing can be sent then.
- **All online teammates are too old.** Proposal: Share stays enabled and names them, as the spec's "named at once" suggests.
- **What the line says before the first answer.** Proposal: `Sharing "Race"...`.
- **A changed team key.** Proposal: end the sharing that is running, and keep the offers, which the spec keeps until the app exits.
- **Whether Add and Dismiss clear the line about my own sharing.** Proposal: Add replaces it with its note, Dismiss leaves it.

## Relevant files for phase 3

- `docs/ideation/panel-layouts/spec-phase-3.md`
- `docs/ideation/panel-layouts/contract.md` (the two success criteria on sharing)
- `docs/ideation/panel-layouts/mockup/panel-layouts.html`
- `TeamTelemetry.h`
- `TeamTelemetry.cpp`
- `LayoutFile.cpp`
- `Layout.cpp`
- `main.cpp`
- `PanelMessages.cpp`
- `ui/panel.html`
- `relay/src/lib.rs`
- `tests/telemetry_tests.cpp`
- `tests/smoke.ps1`

---

# Phase 4: Zoom (prior map, built in `84e9958`)

**Gates then**: 5/5 ready, GO. Phase 4 was built before phase 3, so where this part says that sharing doesn't exist, that was true then. What was done differently is in `implementation-notes-phase-4.html`: a key goes from 62% to the next multiple of 5, the smallest row height and window width are 30 pixels at the zoom (8 at 25%), the VR height is always sent, the VR width never goes to 1 cm or less, a drag is calculated from where it began, and a window is at most 16384 pixels.

## Gates (phase 4)

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file, the three functions, the keys, the command and the state keys. `Zoom.h` doesn't exist and no code uses a zoom yet. Small gaps are under Open Points with a proposal. |
| Pattern familiarity | ready | Read `StackLayout.h`, `Overlay.h/.cpp` in full, the placement and drawing code of `OverlaySlipAngleFrontRear.h`, the `VrNudgeKeys` table and main loop in `main.cpp`, and the Scroll speed row and handlers in `ui/panel.html`. |
| Dependency awareness | ready | All callers of `stackRow()`, `stackWindow()`, `stackVr()`, `setWindowPosAndSize()`, `saveWindowPosAndSize()`, `applySavedPos()`, `readPlacement()` and `vrNudged` were found with grep and are listed below. |
| Edge case coverage | ready | Concrete list below, including a 30 pixel limit that defeats the spec's 8 pixel rows, and a drag that probably saves the position before the last one. |
| Test strategy | ready | `tests/sim-pc.sh unit` (expects `suite zoom: ok`), then `smoke zoom move stacks layouts vrstacks settings`. The smoke case needs three small helpers, listed below. |

## Key Patterns (phase 4)

- `StackLayout.h:33-68` - pure inline functions on `RowRect` and `VrPlacement`. Row to window (`stackWindow()`), window to row (`stackRow()`), row to VR panel (`stackVr()`). `Zoom.h` should look like this. `MIN_ROW_HEIGHT` = 30 is used at :35 and :42; give both functions a last parameter that defaults to it, because `Layout.cpp` and the tests use the saved size.
- `VrPublisher.h:9` `VrPlacement()` - the default place: x 0, y -0.25, z -0.6, pitch 20, width 0.3, height 0. `zoomVr()` works around x and y of this. A height of 0 stays 0.
- `Overlay.cpp:86-103` - `WM_MOVING` and `WM_SIZE` share one branch: read the window's rect, `setWindowPosAndSize( ..., false )`, save, draw. Split this.
- `Overlay.cpp:272-311` `configChanged()` - placement -> `stackWindow()` -> `setWindowPosAndSize()`. The place to apply the screen zoom.
- `Overlay.cpp:383-393` in `update()` - calls `stackVr()` with the row taken from the **window**. The spec wants the saved row.
- `Overlay.cpp:435-451` `saveWindowPosAndSize()`, `applySavedPos()` - the first keeps the VR part and replaces the row; the second calls `configChanged()` from the main loop (`main.cpp:759`) after a drag.
- `Overlay.cpp:498-548` `nudgeVr()` - works on the saved values. Only :519 takes the row from the window; use `placement.row`.
- `main.cpp:62-109` `VrNudgeKey` table and `registerVrNudgeHotkeys()` - key table with ids from `Hotkey::VrFirst` = 100, no `MOD_NOREPEAT`, a log line if a key is taken.
- `main.cpp:956-970` handles the nudge keys and sets `vrNudged`; :623-628 (exit) and :652-657 (leaving the mode) save it.
- `main.cpp:561` `savedWindowSide()` - reads a number safely with `getValue()`. `getInt()` throws on a wrong type and converts any double to int. Use this pattern for the two zoom settings, and `g_cfg.setValue()` to write, which creates the section if needed (:908).
- `PanelMessages.cpp:126-131` `scrollSpeed`, and `getIndex()` (:35), which accepts only whole numbers from 0 to 100000. `zoom` is `where` plus `getIndex()` plus the limits.
- `ui/panel.html:309-315` the row, :175-177 its CSS (`.speed`, 220 px wide), :1251-1253 render, :1290-1305 handlers, :1323 `renderOnBlur()`, :1360 sample state.

## Changes per file (phase 4)

- `Zoom.h` - constants and the three functions. Add to `iron.vcxproj` (near :204), `iron.vcxproj.filters` (near :69) and `tests/telemetry-tests.vcxproj` (near :111, with `..\`).
- `StackLayout.h` - the smallest row height as a parameter with a default.
- `Overlay.h/.cpp` - a flag for "placing it myself" around `SetWindowPos()`, window creation and `ShowWindow()` in `updateOnMonitors()`; separate handling of moving and resizing; the zoom, best through a virtual that returns 100 by default, so `OverlayDebug` (`OverlayDebug.h:34`) stays as it is; a member with the saved row for `stackVr()`.
- `OverlaySlipAngleFrontRear.h` - returns the zoom from the settings. Its own calls of `stackRow()` at :115 (menu button) and :437 (drawing) need the smaller row limit too.
- `main.cpp` - key table and registration, handler, `zoom` command in the settings switch (:918-951), two state values in `buildPanelState()` (:494), the list of hotkeys at start (:603), the text for Move & resize (:646).
- `PanelMessages.h/.cpp` - `Zoom` in the enum, its fields, the list of commands in comments, `zoomScreen` and `zoomVr` in `PanelState` and `panelStateJson()`.
- `ui/panel.html` - two rows, render, handlers, `renderOnBlur()`, sample state.
- `tests/telemetry_tests.cpp` - suite `zoom`, called near :4205-4227 with the `g_failures` pattern; commands near :355 and :425.
- `tests/smoke.ps1` - `ValidateSet` at :5, `Test-Zoom`, the `switch` near the end. `tests/sim-pc.sh:10` `smoke_cases`. The case list in `CLAUDE.md:40`.
- Docs - `README.md` :117-121 and :142-164, `installer/README.txt` :19-23 and :128-138, `CLAUDE.md` (configuration, stacks and anchor rule, hotkeys :301-305, window commands :97-99, unit tests).

## Dependencies (phase 4)

- `stackWindow()` - `Overlay.cpp:284` (zoomed), `Layout.cpp:314, 334` (saved sizes, must stay as they are), unit tests.
- `stackRow()` - `Overlay.cpp:390, 438, 519`, `OverlaySlipAngleFrontRear.h:115, 437`, unit tests :811-817 and :2450.
- `stackVr()` - `Overlay.cpp:391`, unit tests :868 and :2449.
- `setWindowPosAndSize()` - `Overlay.cpp:97, 285` only. `saveWindowPosAndSize()` - `Overlay.cpp:98` only. `applySavedPos()` - `main.cpp:759` only.
- `readPlacement()` / `writePlacement()` - the base class and the slip overlay (:283, :291). They carry saved values only; never put a zoomed value in them.
- `m_vrPlacement` - set in `configChanged()` and `nudgeVr()`, used in `update()`. Keep the saved values in it and zoom when publishing: `stackVr( zoomVr( m_vrPlacement, vrZoom ), savedRow.w, savedRow.h, ... )`. Then a nudge needs no extra code.
- `vrNudged` - `main.cpp:616, 625, 653-656, 773, 811, 968`. It can also stand for an unsaved zoom; give it a more general name.
- `hasUnsaved()` compares only the stacks, and `PortableLayout` has only stacks and screen size. A zoom under `General` can't set the dot or get into an exported file, as the contract wants.
- State JSON - `tests/telemetry_tests.cpp:539` checks for exactly **24** top-level keys; with the two zooms it is 26 (more if phase 3 is built first).
- Smoke tests with fixed hotkey ids: 5, 101 and 102 (`tests/smoke.ps1:2871`), also in `layouts`. Don't renumber; start the zoom keys at, for example, 200.
- `CLAUDE.md` and the comments at `main.cpp:412` and :636 say that a window saves its position whenever its size changes in Move & resize. That is no longer true after the first step.

## Edge Cases (phase 4)

- **The window's own limit of 30.** `setWindowPosAndSize()` (`Overlay.cpp:410-411`) raises width and height to 30. One row of 100 pixels at 25% is 25 pixels high, and of 30 pixels 8. The limit must drop to 8 for the height, or window and rows disagree. Decide the same for the width: a saved width of 30 becomes 8.
- **Position-independent size.** Round width and height from the size alone, not from the zoomed edges. Otherwise moving a stack could change its size by a pixel.
- **Rounding.** Use `double` and `lround()` around half the screen, also for negative coordinates and odd screen sizes. Up to 100%, zooming a moved stack again gives exactly the place where it was dropped; at 200% it can be 1 pixel off.
- **Keep what didn't change.** In `unzoomRow()`, if a shown value equals the zoomed saved one, keep the saved one. At 25% one pixel on screen is four saved ones, so a resize would otherwise shift x and y by up to 2, and a drag back to the start would leave a dot.
- **A move never saves the size**, also at 100%. The shown height can be the 8 pixel minimum.
- **Limits after a resize.** The saved width and height must stay between `MIN_ROW_HEIGHT` and 16384, as `readStacks()` does (`Layout.cpp:121-124`), and x and y within ±100000.
- **Stacks that touch.** Whole rows of a rounded height can add up to a few pixels more or less, so touching stacks of several rows can get a small gap or overlap. Allow for up to half a pixel per row in the test.
- **Negative `above()` or `below()`.** The anchor row can lie outside the window. Zoom the anchor row first, then `stackWindow()`.
- **VR height 0** follows the saved row's shape. During a resize with the mouse, the saved row used for this must be updated too, or the VR panel keeps the old shape until the drag ends.
- **Screen zoom must not change VR**, also not the center of a stack with several rows; VR zoom must not change the window.
- **Very small windows.** The resize corner is 25x25 pixels (`Overlay.cpp:38`). A window up to 25 pixels wide is only a resize corner and can't be moved; one up to 25 high is one at its right end. Menu button and title cover small panels; accepted by the spec. `buttonRect()` and the path code stay valid at 8 pixels with the default line thickness of 2.
- **Texture limit.** D3D11 textures are at most 16384 pixels. A failing `ResizeBuffers()` ends the app with a message (`HRCHECK`). Extreme saved sizes can already do this today; 200% halves the room. Limiting the shown window would be cheap.
- **Keys that arrive late.** A `WM_HOTKEY` can still be in the queue when the mode ends. Check `uiEdit` in the handler. It also must come before the final `else` (:971), which saves and reloads for any unknown id.
- **At a limit**, a key does nothing: no reload, nothing to save.
- **`loadSettings`** reads the file again, so an unsaved zoom is lost like an unsaved nudge. Fine.
- **Settings edited by hand**: text, 1e300, 10 or 62.5. Limit before converting to int.
- **Slider in the window**: saves at once, also in Move & resize, and with it any pending nudges.
- **Keys with both zooms at once** and a second Slide Guide state within 250 ms: the page shows the state's values unless the control is in use.

## Conventions (phase 4)

The conventions of phases 1 and 2 below still hold. In addition:

- **Screen size**: `GetSystemMetrics( SM_CXSCREEN / SM_CYSCREEN )` on the main thread only. The process isn't DPI aware, and saved places are in its units. The window's thread is per-monitor aware and gets other numbers. The window procedure of the overlays runs on the main thread.
- **Tests**: `sameRect()` (`tests/telemetry_tests.cpp:797`) compares rects; `test_stack_vr()` (:857) shows how to check a VR center.
- **Order of work**: the spec wants "save only what the user does" first, on its own, with `move`, `stacks` and `layouts` passing, before any zoom.

## Smoke case (phase 4)

- `[Win]::Place()` calls `SetWindowPos()` from another process. If the size changes, the app gets `WM_SIZE` and saves; the flag isn't set then, so it still counts as the user. If only the position changes, there is no `WM_MOVING`, and nothing is saved, today as well. A plain move therefore needs the real mouse: `[Win]::DragIn()` (:296).
- No smoke case drags an overlay with the real mouse today.
- `[Win]::PressCtrlShift()` (:310) holds both keys. A version with ctrl only is needed. Start keys outside the mode with real key presses: `PostHotkey()` reaches the app even if the key isn't registered.
- `VrSlot` (:350-380) reads x, y and z at offsets 228, 232 and 236. For the size add width at 248 and height at 252 (`VrShared.h`).
- The expected rects depend on the Sim PC's screen. Get its size as a process that isn't DPI aware, like `Rect()` does; there is no helper yet. An exported file also has it in `screen`.
- Compare `Get-StackText` before and after zooming out and in. Compare the text of the whole file only after the mode was left, because the zoom itself is saved then.
- A case ends after 120 s (`tests/sim-pc.ps1:212`).

## Risks (phase 4)

- **A drag may save the place before the last one.** `WM_MOVING` is sent before the window moves, and its `lParam` holds the coming rect, but the code reads `GetWindowRect()`. `applySavedPos()` would then put the window back one step. With a real mouse that is a pixel or two, but `DragIn()` moves in one jump, so the smoke check "stays where it was dropped" could fail by the whole distance. This is from the Windows documentation as I know it, not tried here. Use the rect from `lParam`, or save at `WM_EXITSIZEMOVE` or `WM_MOVE`.
- **`WM_SIZE` inside `SetWindowPos()`.** The handler resizes the swap chain and draws, then the outer call resizes again. Keep that working when the handler no longer saves; `m_posSaved` must stay false then.
- **The key next to Backspace.** On a US keyboard "+" needs shift, so someone who presses ctrl and "+" the usual way presses ctrl-shift-=, which is the VR zoom. Name the keys clearly in the docs.
- **Number pad with shift.** Not verified for `VK_ADD` and `VK_SUBTRACT`; the spec says what to do if it fails.
- **Holding a key.** Each step calls `handleConfigChange()`, which registers all hotkeys again and runs `team_init()`, and each screen step makes new shared textures for up to 4 stacks (`VrPublisher.cpp:66`), which the layer in iRacing opens again. Only in Move & resize, so probably fine; look at the log of the VR layer if it stutters.
- **Curves get shorter.** `onConfigChanged()` keeps only as many samples as fit the width, so zooming out and in empties the left part of the graphs. Harmless; not in the spec.
- **A new stack at a large zoom.** `freeSpot()` works with saved places. At 200%, a stack placed near the edge of the screen shows partly or completely outside it. Covered by the failure mode "A stack outside the screen", but it can surprise after "New panel somewhere else".
- **Height of Settings.** Two more rows. Smoke `settings` requires that the page fits at the default window size (:1470); look at 560x600 too.
- **Phase 3 later.** It changes the same places (`PanelMessages.*`, `main.cpp`, `panel.html`, the key count, `smoke_cases`). Easy conflicts, no dependency.
- **Decision log.** No contradictions. Both logged decisions (one zoom per PC, keys only in Move & resize) fit the code.

## Open Points (phase 4, all decided in the notes)

- **A key press from a value between steps**, such as 62 typed in the window. Proposal: go to the next multiple of 5 in that direction.
- **Smallest window width.** Proposal: 8, like the height, so that sizes stay in proportion.
- **Which key names to show** in the README and at start. Proposal: "ctrl and + or -", with a note on the shift key.

## Relevant files (phase 4)

- `docs/ideation/panel-layouts/spec-phase-4.md`
- `docs/ideation/panel-layouts/contract.md` (lines 32, 33 and 53)
- `StackLayout.h`
- `Overlay.cpp`
- `OverlaySlipAngleFrontRear.h`
- `main.cpp`
- `PanelMessages.cpp`
- `VrShared.h`
- `ui/panel.html`
- `tests/telemetry_tests.cpp`
- `tests/smoke.ps1`

---

# Phase 2: Layout files (prior map, built in `c1a2a72`)

**Gates then**: 5/5 ready, GO. What was done differently is in `implementation-notes-phase-2.html`: a missing or impossible name counts as damaged, the app answers No to the overwrite question at exit (it did hang before), Import starts in Downloads, only commands of the layout bar and its menu clear the note, `picojson.h` now also limits the depth of nested objects, and a byte order mark is skipped. A network drive that hangs is not handled.

## Gates (phase 2)

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file, signature, command and limit. `LayoutFile.h/.cpp` don't exist yet. Small gaps (a bad name in a file, the start folder of the dialogs) are listed under Open Points with a proposal. |
| Pattern familiarity | ready | Read `showPicker()` and its message and quit handling (`ControlPanel.cpp:527-565, 614, 627-640, 787-802`), `Layouts.h/.cpp`, `Layout.cpp` reading and writing, the temp-and-rename write in `ReferenceLap.cpp:143-152`, and `Test-Import`. |
| Dependency awareness | ready | `panel_pickFile()` and `panel_pickedFile()` have one caller each, both in `main.cpp`. Users of the state, commands and smoke helpers are listed below. |
| Edge case coverage | ready | Concrete list below, including DPI units, `1e999`, the overwrite prompt at exit, and the edit box of a save dialog. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit` (expects `suite layoutfile: ok`), `smoke layoutfile layouts import`. The smoke helper for typing a file name probably needs a change for the save dialog. |

## Key Patterns (phase 2)

- `ControlPanel.cpp:528` `showPicker( bool garage61 )` - the pattern for both dialogs: return if `p->picker` is set, `CoCreateInstance`, filter, title, `GetOptions()` then `SetOptions( options | FOS_NOCHANGEDIR | ... )`, `Show( p->hwnd )`, then store the result under `p->mutex` and `p->picker.Reset()`. `Show()` runs a nested message loop, so `wndProc` keeps getting messages meanwhile.
- `ControlPanel.cpp:35-69` `struct Panel` - what the threads share is guarded by `mutex` (comment at :42 lists it; extend it). `picker` (:64) is a `ComPtr<IFileOpenDialog>`. Both dialog types derive from `IFileDialog`, which has everything `showPicker()` uses, so one `ComPtr<IFileDialog>` can keep "one at a time" and the quit handling for both.
- `ControlPanel.cpp:776` `panel_showStackMenu()` - how the main thread passes data: put it under the mutex, then post a message. Use it for the save dialog's name and text. `WM_PANEL_PICK` (:30) passes `garage61` as `wParam`; `PickFor` fits there. The next free message is `WM_APP + 9`.
- `ReferenceLap.cpp:143-152` - write `path + L".tmp"`, check `fwrite` and `fclose`, `MoveFileExW( ..., MOVEFILE_REPLACE_EXISTING )`, delete the temporary file on failure. Exactly the spec's mitigation for half a file. Don't use `saveFile()` from `util.h`: it takes a narrow path and ignores write errors.
- `Layouts.h` - `addLayout( l, name, stacks )` adds without opening and numbers a name that is taken; false at 20 layouts, for a bad name or without stacks. `layoutName()` gives an empty text for a bad name. `findLayout( l, l.open )->name` is the name to export.
- `Layout.h` `layoutFromJson( stacks, picojson::value() )` and `layoutToJson( l )` - only the stacks, never the teammates. Drops whatever is invalid.
- `PanelMessages.cpp:66-88` - safe parsing: `picojson::parse( v, begin, end, &err )` in a `try` for `std::overflow_error` (thrown for `1e999`), then check `err`, that `end` is the end of the text, and the type. The overload that takes a `std::string` ignores text after the value. Nesting is limited by picojson itself.
- `main.cpp:210-290` - `g_layouts`, `setLayouts()` (memory only; callers save), `isLayoutsCommand()`, `changeLayouts()`. Command loop at :741.
- `ui/panel.html` - menu markup :245-250, handlers :1102-1139, `renderLayouts()` :998, sample state :1346. The mockup (`mockup/panel-layouts.html:124`) has an `<hr>` after Delete, then Share with teammates (phase 3), `Export to file` and `Import file`.

## Changes per file (phase 2)

- `LayoutFile.h/.cpp` - `PortableLayout`, `layoutFileText()`, `parseLayoutFile()`, `centerStacks()`. Pure code like `Layouts.*`. A good place for the function that makes a file name from a layout name as well, because `ControlPanel.cpp` isn't in the test project.
- `ControlPanel.h/.cpp` - as in the spec. No picojson and no `LayoutFile.h` here.
- `PanelMessages.h/.cpp` - `ExportLayout` and `ImportLayout` in the enum, the parser and the list of commands in comments; `std::string layoutNote` in `PanelState` and `panelStateJson()`.
- `main.cpp` - `:728-731` branches on `PickedFile::what`; `:793` passes `PickFor`; new branches for the two commands; poll `panel_savedFile()`; `buildPanelState()` (:453) gets the note as a parameter or static.
- `ui/panel.html` - two menu items, a line for the note, `layoutNote: ""` in the sample state.
- `iron.vcxproj` :162 and :196, `iron.vcxproj.filters` :30 and :61, `tests/telemetry-tests.vcxproj` :82 and :103 (with `..\`) - next to `Layouts.*`.
- `tests/telemetry_tests.cpp` - suite `layoutfile`, called next to `suite layouts` (:4029-4037).
- `tests/smoke.ps1` - `ValidateSet` at :5, the test, and the `switch` near the end. `tests/sim-pc.sh:11`. The case list in `CLAUDE.md:40`. `check.sh` gets it from `cases`.
- Docs - `README.md:64-72` (the menu's list), `installer/README.txt:91-104`, `CLAUDE.md` :97, :100, :136 and the picker text at :173.
- `installer/package.wxs` needs no change: no new files are shipped, and the spec asks for no file association.

## Dependencies (phase 2)

- `panel_pickFile( bool )` - consumed by `main.cpp:793` only. `panel_pickedFile( std::wstring& )` - by `main.cpp:730` only. Both signatures change.
- `LapImport::start( path, geom )` - chooses the reader by the file's extension, so an `.sglayout` path that gets there would be read as an `.ibt` file. `PickFor` must decide before that.
- `Panel::picker` - also used by `WM_PANEL_QUIT` (:628), which must work for the save dialog too.
- State JSON - `tests/telemetry_tests.cpp:538` checks for exactly **23** top-level keys; with `layoutNote` it is 24.
- `parsePanelCommand()` - bad commands are tested at :336 and in `test_layouts_commands()` :3336.
- `Get-Pickers`, `Open-Picker`, `Select-File` - defined inside `Test-Import` (`tests/smoke.ps1:2698-2709`), and rely on its `$p`. Move them out to share them, and run `import` again.
- Phase 3 sends the same `PortableLayout`, and centers and adds what it receives, so keep "center, add, note" in `main.cpp` in a function that doesn't depend on a file.

## Edge Cases (phase 2)

- **Pixels.** The window's thread is per-monitor DPI aware (`ControlPanel.cpp:715`), the process isn't, and stacks are saved in the process's units. Call `GetSystemMetrics()` on the main thread only, for export and for import.
- **Centering.** Move by `( to - from ) / 2`. C++ rounds that towards zero, so there and back is exact, also for odd differences. Check the size before calculating: whole numbers within a sensible range, else no centering. Keep x and y within the ±100000 of `readStacks()`.
- **Not a layout, or damaged.** `config.json` is valid JSON without `slide_guide_layout`: not a layout. Text that doesn't parse: "damaged" if it contains `slide_guide_layout`, else "not a layout" (also for an empty or binary file). Check the number before the rest, so that a newer format gets its own message. 0, 1.5 and `"1"` aren't newer versions.
- **1e999** throws in picojson. Without a `try` it would end the app.
- **Size.** Let the window's thread read at most 64 KB + 1 byte, so a huge file isn't loaded and `parseLayoutFile()` can still say that it is too large.
- **File can't be read** (gone, locked, network): `PickedFile::error`.
- **Results without a path or error.** `panel_pickedFile()` uses an empty path as "nothing"; `panel_savedFile()` has to tell "saved" (empty error) from "nothing yet", so it needs a flag. Cancel gives neither.
- **20 layouts.** Check at the command, before the dialog, and again when the file arrives. The spec wants the text "Delete a layout first", so the menu item must stay enabled, unlike New and Duplicate.
- **Export with unsaved changes** writes `readLayout()`, not the saved copy, under the open layout's name. It changes no setting and doesn't clear the dot.
- **Import** needs `setLayouts()` and `g_cfg.save()`, not `openPanels()` or `handleConfigChange()`. That save also writes pending VR nudges, so clear `vrNudged` as :764 does.
- **A second dialog** while one is open: ignored, as today. Copy the name and text to locals before `Show()`, because a second command could replace them.
- **File name.** Remove `<>:"/\|?*`, trailing dots and spaces, and take a fallback if nothing is left. Names such as `CON` or `NUL` aren't allowed either. Set the default extension `sglayout`, and test a name with a dot ("Race v1.2").
- **Names with markup or non-ASCII characters** in the file and in `layoutNote`: `setText()` only, UTF-8 to wide for the file name.

## Conventions (phase 2)

- **Commands**: the two new ones are not in `isLayoutsCommand()`: they don't go through `changeLayouts()`. They still count as layout commands for clearing the note.
- **Page ids**: `note` is already the palette's line; use `layoutNote`. Ids starting with `layout-` are the layout buttons. `exportLayout` and `importLayout` follow `newLayout`. Give the note `role="status"` like the others.
- **Hidden elements** in this bar need an explicit `[hidden] { display: none; }` if their CSS sets `display` (:55).
- **Threads**: the window's thread reads and writes the file but never parses it.

## Risks (phase 2)

- **Exit with the overwrite prompt open.** `WM_PANEL_QUIT` posts `IDCANCEL` to the last popup until the dialog is gone, and `panel_stop()` waits for the thread without a limit. A Yes/No question may not accept `IDCANCEL`; then the app would hang at exit. (It did; solved, see the notes.)
- **Slow drives.** Reading and writing on the window's thread keeps the overlays going, as the spec wants, but a file operation that hangs also blocks the window and the exit. `LapImport` uses a detached thread for this reason. The files are tiny, so this only matters for a dead network drive; note it or handle it.
- **`TypeFile` in the smoke tests** looks for an `Edit` with control id 1148 (`tests/smoke.ps1:215-224`), which is the open dialog's. As far as I know a save dialog's box has id 1001. Verify it on the Sim PC and accept both.
- **Overwrite in the smoke case.** The prompt is probably a `#32770` window too, so `Get-Pickers` would then count 2.
- **Panels off screen.** Centering doesn't resize: a stack at the edge of a much wider screen can end up completely outside a small one, where it can't be dragged. The contract accepts this, with the zoom of phase 4 as the answer.
- **Height of the page.** The note adds a line above the editor. Smoke `move` requires `#editor` to keep at least 230 px. Hide the line when it is empty, and look at it with the question open and at 560 px width.
- **"Reads back the same".** Files have two decimals, so a VR nudge with three isn't bit-equal. Compare the text after writing and reading again, as `fileText()` in `Layouts.cpp` does.
- **Smoke time.** A case ends after 120 s. This one needs no simulated session, and can check with `Get-Setting` that `config.json` is still written in `$Work`.
- **Decision log.** No contradictions. One difference to know: contract criterion 3 lists Import among the actions that ask about unsaved changes, while the spec adds the layout without opening it, so there is nothing to ask. The spec is the more precise one.

## Open Points (phase 2, all decided in the notes)

- **No name, or one of 33 characters.** Proposal: refuse as damaged, like `layoutsFromJson()`, which leaves such a layout out.
- **Start folder of the dialogs.** Proposal: set none and let Windows remember it, or Downloads for import.
- **Whether panel commands clear the note.** "The next layout command" is read here as those of the bar and its menu.

## Relevant files (phase 2)

- `docs/ideation/panel-layouts/spec-phase-2.md`
- `docs/ideation/panel-layouts/implementation-notes-phase-1.html`
- `docs/ideation/panel-layouts/implementation-notes-phase-2.html`
- `ControlPanel.cpp`
- `LayoutFile.cpp`
- `Layouts.cpp`
- `ReferenceLap.cpp`

---

# Phase 1: Layouts, Save and Reset (prior map, built in `f7063ca`)

**Gates then**: 5/5 ready, GO. What was done differently is in `implementation-notes-phase-1.html`: unsaved changes compare a normal form, the page asks after a refused click, a double name is left out, the first "My layout" isn't saved by itself, and the list of layouts has at most three rows. A panel's menu left open during a switch is not handled.

## Gates (phase 1)

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file, signature, command and state key. All modified files exist and were read in the relevant parts; `Layouts.h/.cpp` don't exist yet. |
| Pattern familiarity | ready | Read `Layout.h/.cpp`, `PanelMessages.h/.cpp`, `main.cpp`, `ui/panel.html` (`arrange()`, `addButton()`, `renderOnBlur()`) and the mockup (design "b" is the chosen one). |
| Dependency awareness | ready | All users of `readLayout()`/`writeLayout()`, `syncStacks()`, `handleConfigChange()`, `parsePanelCommand()` and `panelStateJson()` were found with grep, see Dependencies. |
| Edge case coverage | ready | Concrete list below, including two places where the spec's comparison rule doesn't hold exactly. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `smoke layouts stacks move palette menu choices settings vrstacks`; on the Mac `bun test tests/panel-rules.test.js`. Test helpers were read. |

## Key Patterns (phase 1)

- `Layout.h:40-72`, `Layout.cpp` - pure code, no window or config dependency. Operations take `Layout&`, return false and change nothing when impossible. Reading (`readStacks()`, :87) skips an invalid entry with `continue`, never throws, and checks types with `is<>()` before `get<>()`. Ids: `getId()` (:17, 1 to `MAX_LAYOUT_ID` = 100000) and `nextId()` (:301, largest + 1, else the first free one). Both are `static`, so `Layouts.cpp` needs its own or they must be exposed.
- `Layout.cpp:139` `layoutFromJson( stacks, mates )` - for a saved layout pass `picojson::value()` as mates. `layoutToJson()` (:232) writes only the stacks. `orStartLayout()` (:381) gives the one-panel layout that New needs.
- `PanelMessages.cpp:79-254` - one `else if( cmd == ... )` per command, helpers `getStr`, `getBool`, `getIndex`, `getPanelId( o, out, key )`. `out` is written only on success. Optional keys: `if( o.count( "from" ) && !get... ) return false` (:191). `trim()` (:66) is static and only strips whitespace.
- `PanelMessages.h:18` enum, :91-119 list of all commands as comments, :68 `PanelState`. Extend all three.
- `main.cpp:149` `changeLayout()`, :187 `isLayoutCommand()`, :196 `convertLayout()`, :213 `syncStacks()`, :277 `handleConfigChange()`, :380 `buildPanelState()`, :642-754 command loop. Refused commands log `"Ignored an invalid window command: %s\n"` with `loggedCommand( json )` (:647); the smoke helper `Send-Ignored` waits for exactly that text.
- `ui/panel.html`: `setText` :450, `addElement` :510, `addButton` :517, `arrange` :611 (keeps the focused element in place), `setLabel` :621, `showAtOnce` :750, `inUse`/`setValue` :1003-1009, `render` :1012, `send` :1049, `renderOnBlur` :1063, sample state :1138.
- `docs/ideation/panel-layouts/mockup/panel-layouts.html` - CSS :64-80, markup of the bar :121-133, behaviour `act()` :137-157. Only copy look and behaviour: it uses `innerHTML`, which the real page must not. Texts: `Save the changes to "X"?` with Save, Discard, Cancel; `Delete "X"?` with Delete, Cancel. Save and Reset are disabled without unsaved changes. It also shows Share, Export and Import, which belong to later phases.

## Dependencies (phase 1)

- `Layout.stacks` / `Layout.mates` in the config - read through `OverlaySlipAngleFrontRear::readLayout()` (`OverlaySlipAngleFrontRear.h:69`) by `main.cpp` :151, 215, 256, 269, 398, 582, 652 and the overlay :84, 208, 274, 285, 293, 343; written through `writeLayout()` (:75) by `main.cpp` :183, 203, 585 and the overlay :300. `writeLayout()` sets only the keys `stacks` and `mates`, so `Layout.saved` and `Layout.open` beside them survive.
- `handleConfigChange()` / `syncStacks()` - called on status change, name change, commands, hotkeys and Move & resize. `syncStacks()` keeps an overlay whose stack id still exists. That is why `openPanels()` must delete all stack overlays first: ids repeat between layouts, and always between a layout and its duplicate.
- `VrPublisher::~VrPublisher()` (`VrPublisher.cpp:38`) sets `visible` and `heartbeatMs` to 0, reached through `Overlay::~Overlay()` -> `enable( false )`. Deleting an overlay hides its slot.
- `PanelMessages.*` - consumed by `main.cpp`, `ControlPanel.cpp` and `LapImport` (types), the overlay's menu, `ui/panel.html` and `tests/telemetry_tests.cpp`.
- `tests/telemetry_tests.cpp:537` checks that the state has exactly **20** top-level keys. With `layouts`, `openLayout` and `unsaved` it is 23.
- `loadSettings` (`main.cpp:662`) - used by the smoke helpers `Load-Settings` and `Set-Layout` (`tests/smoke.ps1:978-987`). `Set-Layout` removes the whole `Layout` section, so each call yields a fresh "My layout" without unsaved changes, if `ensureLayouts()` runs there.
- `tests/sim-pc.sh:11` `smoke_cases` feeds `tests/check.sh` through `cases`, so `check.sh` needs no change. The switch is at `tests/smoke.ps1:3207-3226`, without a `default` then.
- Later phases build on this: import and shared layouts use `addLayout()` and `freeLayoutName()`; phase 3 shares the open layout; phase 4 changes placement.

## Conventions (phase 1)

- **Naming**: C++ files in the root, PascalCase; free functions camelCase; constants UPPER_CASE; members `m_`. Commands and state keys camelCase. Page ids camelCase.
- **Similar names**: `Layout.h` / `Layouts.h`, `changeLayout()`, `isLayoutCommand()` and the new `openLayout()`, `saveLayout()` differ little. `isLayoutCommand()` means panel changes; the new commands need a branch of their own because they run `openPanels()`.
- **Project files**: no globbing. Add `Layouts.cpp` and `Layouts.h` next to `Layout.*` in `iron.vcxproj` (:161, :194), `iron.vcxproj.filters` (:29, :59) and `tests/telemetry-tests.vcxproj` (:81, :101, with `..\`).
- **Language level**: only `Garage61File.cpp` is built as C++17. Everything else must do without C++17 features such as structured bindings and `std::optional`.
- **Formatting**: `f( a, b )` spacing, Allman braces, short comments that say why.
- **Threads**: only the main thread touches `g_cfg`, overlays and picojson. No overlay is created or deleted from a window procedure.
- **Errors**: pure code returns false; `main.cpp` logs with `printf`. The spec wants a damaged saved layout to be logged as well; `Layouts.cpp` is pure, so report it to the caller, as `convertOldLayout()` does with `leftOut`.
- **Testing**: `CHECK()` in `tests/telemetry_tests.cpp`; a suite compares `g_failures` before and after and prints `suite layouts: ok` (pattern at :3754). Useful helpers: `layoutText` :2250, `reread` :2256, `oneStack` :2270, old-format builder in `test_metrics_convert` :2948.
- **Smoke helpers** (`tests/smoke.ps1`): `New-Stack` :960, `Get-LayoutJson` :975, `Set-Layout` :981, `Get-Layout` :990, `Get-StackText` :1008, `Wait-Rects` :1016, `Get-Overlay` :1021, `Click-Control` :1035, `Send-Ignored` :1038, `Get-VrPlaces` :2839, `Wait-VrPlaces` :2843. `Send-Key` (hotkey ids 101 right, 102 up) is local to `Test-VrStacks` :2854. A drag is `[Win]::Place( hwnd, x, y, w, h )`.
- **Docs to change**: `README.md:64` ("Every change is saved right away."), :116 (what is under `Layout`), `installer/README.txt:87`, `CLAUDE.md` (commands, how layouts are stored, smoke case list).

## Edge Cases (phase 1)

- No `Layout` at all, or an empty or invalid `stacks`: compare and seed with `readLayout()`, which includes `orStartLayout()`, not with the raw config value.
- A saved entry whose stacks are all invalid must be left out. Kept as empty, it would open as the start layout and always count as unsaved.
- Double ids and names, wrong types, more than 20 entries, `open` missing or unknown (becomes the first; the panels in use stay).
- Renaming to its own name must not give "Race (2)": leave the layout itself out of the check. The number must fit in 32 characters, cutting whole UTF-8 characters.
- New or Duplicate with `"unsaved":"save"` at 20 layouts: check the limit before saving, so that a refused command changes nothing.
- Duplicate copies the saved layout, so with `discard` the changes are gone from both.
- Deleting the open layout opens the one before it, or else the next; deleting another one leaves the panels alone; the only one stays.
- `setMate` and a changed own name write `mates` only and must not set the dot.
- Opening the layout that is already open: nothing to do without unsaved changes; the page shouldn't send it.
- Switching in Move & resize: `handleConfigChange()` places the new overlays before `enableUiEdit( true )` (:301-304). Keep that order, or a window saves its position on creation.
- A Debug build has `OverlayDebug` in the same vector: delete only `OverlaySlipAngleFrontRear` (`dynamic_cast`, as in `syncStacks()`).

## Risks (phase 1)

- **"A value in memory equals the same value read back" isn't always true.** `picojson.h:504` writes a whole number without decimals and any other with two. So 0.997 is "1.00" in memory and "1" after reading; -0.003 is "-0.00" and then "-0"; and -0 differs from 0. VR nudges are rounded to 3 decimals (`Overlay.cpp:527`), so such values are possible, mostly with a pinned height or a custom step. Compare a normal form instead: write, parse, write again for both sides, and treat -0 as 0. Add 0.997 and -0.003 to the tests beside the spec's 0.123.
- **Quick click after a panel change.** `drop()` changes the page's `state` at once, but `unsaved` arrives with the app's next state, up to 250 ms later. A switch clicked in between is sent without `unsaved` and the app refuses it. Let the page notice this, for example by setting `unsaved` in its own state after a drop or by asking when the new state arrives, or the click seems to do nothing. `showAtOnce()` also returns to `appState` after a second.
- **An open panel menu is a snapshot with panel ids.** After a switch, a command from a menu opened before it can hit another panel with the same id in the new layout. Today's protection only covers panels that are gone. It takes a menu left open during a switch, so it's unlikely, but it isn't in the spec.
- **`g_selectedStack`** holds a stack id across a switch. `selectStack()` falls back to the first only if the id is gone, so reset it to 0 in `openPanels()` unless keeping the number is intended.
- **`vrNudged`** stays true after `openPanels()` or Save has written the file. An extra save later is harmless, but clear it where the config is saved.
- **When to write the file.** `ensureLayouts()` doesn't need to save: without `Layout.saved` the next start gives the same result. A fresh install has no `config.json` until the first change, and `vrstacks` (:2888-2906) and `Send-Ignored` compare the whole file before and after, so a late extra save could break them.
- **Height of the bar.** The window is 960x1000 by default and at least 560x600 (`WindowSize.h`). Smoke `move` (:1549-1552) and `settings` (:1459) require that the page fits and that `#editor` keeps at least 230 px. One line should fit by a rough estimate. 20 layouts at 560 px can take about ten lines; look at that in the browser and consider a limited height that scrolls.
- **`data-at` is reserved.** `showDropAreas()` and `metricArea()` treat every `[data-at]` element as a drop area. Don't use that attribute in the bar.
- **Escape** already ends a drag on `window` (:935). The menu, question and rename field need their own handling that doesn't conflict.
- **"New curves" in the smoke case.** Check new window handles or the pixels. Don't rely on a higher texture generation: when all publishers are deleted and nothing else holds the mapping, `textureGen` starts at 0 again (`VrPublisher.cpp:26-30`).
- **Switch time.** Each overlay creates its own D3D device and swap chain on the main loop. Four at once must stay within a second; not measured.
- **Smoke time limit.** A case is cut off after 120 s (`tests/sim-pc.ps1:212`). The spec allows a separate case for the older formats; it then also goes in `smoke_cases` and the switch.
- **Names as text.** Layout names come from a file that can be edited by hand, and from teammates in phase 3. Use `textContent`, `title` and `aria-label` only. `maxlength` counts UTF-16 units, the app counts characters; the app decides.
- **Decision log.** "Built after feat/metrics-palette is merged": it isn't merged to `main`, but its commits are in this branch and John asked to build on top of it, so the reason (its panel format is there) holds. No logged decision contradicts the code. A PR against `main` would include the metrics work too.

## Relevant files (phase 1)

- `docs/ideation/panel-layouts/spec-phase-1.md`
- `docs/ideation/panel-layouts/contract.md` (criterion 3 defines the smoke case)
- `docs/ideation/panel-layouts/mockup/panel-layouts.html`
- `main.cpp`
- `Layout.cpp`
- `PanelMessages.cpp`
- `OverlaySlipAngleFrontRear.h`
- `ui/panel.html`
- `tests/telemetry_tests.cpp`
- `tests/smoke.ps1`
