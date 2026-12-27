# Context Map: panel-stacks

**Phase**: 4
**Gates**: 5/5 ready
**Verdict**: GO

Extends the maps of phases 1 to 3. Scouted at commit `8317025`, branch `feat/panel-stacks`, clean tree. All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-panel-stacks`. Nothing was built or run. The Sim PC answered over SSH with an active Remote Desktop session for john, and neither iRacing nor the app running.

The earlier phases at the end are shortened to what still matters. Their full text, with the old line numbers, is in `git show 8317025:docs/ideation/panel-stacks/context-map.md`.

## Gates

| Gate | Phase 1 | Phase 2 | Phase 3 | Phase 4 | Evidence (phase 4) |
| --- | --- | --- | --- | --- | --- |
| Scope clarity | ready | ready | ready | ready | The spec names 15 modified files and no new ones, with a concrete change for each. All code to change was read. Small gaps have a suggested choice under Risks. |
| Pattern familiarity | ready | ready | ready | ready | Read all of `VrShared.h`, `VrPublisher.*`, `xr_layer/layer.cpp`, `Overlay.*`, the relevant parts of `main.cpp` and the overlay, and the smoke helpers. |
| Dependency awareness | ready | ready | ready | ready | Every user of the header, publisher and VR functions was found with `rg` (see Dependencies). |
| Edge case coverage | not-ready | ready | ready | ready | Concrete list below. |
| Test strategy | ready | ready | ready | ready | `tests/sim-pc.sh build`, `unit`, `smoke vrstacks`, `vrlayer`, `stacks`, `move`, `settings`, `installer`. The layer in a headset stays John's manual check. |

## Key Patterns

### `VrShared.h` (59 lines)

- `VrSharedHeader` 20-55. Offsets worked out from the fields: `heartbeatMs` 8, `frameSeq` 16, `textureGen` 20, `texName` 32, `visible` 224, `posX/Y/Z` 228/232/236, `yawDeg` 240, `pitchDeg` 244, `widthM` 248, `heightM` 252, `texName2` 256, `latestTex` 448, `bufferedGen` 452, size 456. They match the spec's asserts. `offsetof` needs `<stddef.h>`.
- Mapping size 4096 at line 58. The existing assert on 59 is replaced by the slot asserts.
- The present showing rule is in `layer.cpp:453-456`: magic, version, `visible`, and hidden when more than 1000 ms old. So 1000 shows and 1001 doesn't.

### `VrPublisher.cpp`

- Constructor 7-34: `existed` comes from `GetLastError()` directly after `CreateFileMappingW`. It maps only `sizeof(VrSharedHeader)` (17). It keeps `textureGen` if the magic is valid, zeroes the header, and sets `bufferedGen = gen`. Zero only the own slot.
- Destructor 36-47: `visible = 0`, `heartbeatMs = 0`, then unmaps `m_header`. It must unmap the base pointer instead.
- Texture names at 84; the publish order (barrier, then `textureGen` or `frameSeq`) at 109-118 and 142-146 must stay.
- `printStats()` 182-196: one line every 30 s; add the slot.
- `VrPublisher.h:22` says "Only one publisher can exist per process"; no longer true.

### `xr_layer/layer.cpp`

- `SessionState` 110-143. Per slot: `swapchain`, `images`, `swapWidth/Height`, `hasImage`, `acquiredIdx`, `imageReady`, `nextSwapchainAttemptMs`, `openedGen`, `lastSeq`, `buffered`, `texWidth/Height`, `sharedTex[2]`, `sharedMutex[2]`, `loggedWaitError`. Per session: the rest, including `swapFormat`, `failed`, `nextMapAttemptMs`, `loggedFirstSubmit`.
- Functions to give a `SlotState&`: `destroySwapchain` 201, `releaseSharedTextures` 213, `createSwapchain` 264, `openOneTexture` 323, `openSharedTexture` 338, `copyLatestFrame` 374, `prepareFrame` 445. `resetSessionState` 222 must release all slots before `g_s = SessionState()`.
- `openMapping()` 240-262 logs "connected to slide-guide-overlays shared memory", at most one attempt a second. It opens with `FILE_MAP_READ`.
- `hook_xrEndFrame` 502-560 has two paths with the same timing code: without a quad it passes the original `info`; with one it builds `quad` and a `layers` vector. The vector of pointers may stay; the quads go into the fixed array.
- Stats 152-199: `quads` counts frames with a quad today; it becomes a total divided by `frames`.

### `Overlay.cpp`

- `enable( false )` deletes `m_vr` (231). `configChanged()` 265-300 creates it at 285. `releaseVr()` 302-309. `update()` 316-369: the Move & resize frame is drawn at 342-355, before the VR copy at 358-366, so an outline drawn there also shows in the headset.
- `windowProc` 37-105: buttons are handled first (41-45), and everything else is skipped outside Move & resize (47). Add `WM_ENTERSIZEMOVE` to the `switch`, and still call `DefWindowProc`.
- `nudgeVr()` 452-494 reads the config, writes it in memory only, and works for a disabled overlay too.

### `OverlaySlipAngleFrontRear.h`

- `canShowInVr()` 302-307 returns true only for the first stack; it becomes true for all. `stackId()` 56. Placement 230-250 is already per stack.

### `main.cpp`

- `Hotkey` enum 48-58 (`UiEdit` 0 ... `Exit` 4, `VrFirst` 100). `registerVrNudgeHotkeys()` 84-93. `syncStacks()` 181-205 deletes before it creates. `handleConfigChange()` 208-236, with "Only one can publish" at 217-219. Startup log 360-367. `setUiEdit` 402-435. Layout commands 546-552. Hotkeys 630-669, nudges for all overlays at 641-650.

### Smoke (`tests/smoke.ps1`)

- Useful helpers: `New-Stack`, `Set-Layout`, `Get-LayoutJson`, `Get-Stack`, `Get-StackText`, `Wait-Rects`, `Get-Overlay`, `Click-Control`, `Switch-Move`, `Switch-Vr` (700-776), `[Win]::PostHotkey`, `PressCtrlShift`, `ClickIn`, `DragIn` (227-275).
- `System.IO.MemoryMappedFiles` is already used by `FakeSim` (390-403).
- `Switch-Vr` clicks the VR switch even when it is disabled because the layer isn't registered.
- `Test-Move` (1103) shows how to start without a simulator: Move & resize shows every stack while disconnected.
- A new case goes in the `ValidateSet` (line 5) and the `switch` near the end, in `tests/sim-pc.sh` lines 3, 7 and 15, and in `tests/sim-pc.ps1:5`.

### Unit tests

- `tests/telemetry_tests.cpp`, suites near the end of `wmain()`. Print exactly `suite vrslots: ok`, only if `g_failures` didn't change. `VrShared.h` already arrives through `StackLayout.h` -> `VrPublisher.h`; a direct include is clearer. No project file change is needed.

## Dependencies

- `VrShared.h` - consumed by `VrPublisher.h`, `xr_layer/layer.cpp`, and through `StackLayout.h` by `Overlay.h` and the tests. The installed DLL and the exe can be different builds.
- `VrPublisher` constructor - called only at `Overlay.cpp:285`. `VrPlacement` is also used by `Layout.*`, `StackLayout.h` and the tests; leave it alone.
- `canShowInVr()` - called in `Overlay.cpp` 278, 304, 421, 440, 454; overridden only by the slip overlay. `OverlayDebug` keeps false.
- `releaseVr()` - called at `main.cpp:219` and `Overlay.cpp:277`. Once every stack shows in VR it has no purpose; remove it with its comments.
- `nudgeVr()` - called only at `main.cpp:648`.
- `handleConfigChange()` - called from startup, status changes, reloads, commands and hotkeys. All are in the main loop or `setUiEdit`.
- `vr_enabled` - `Overlay.cpp:282`, `main.cpp:319` and `596`, shared by all stacks. Unchanged.
- `stacks`, `graphs`, `lineup`, `menu` and `choices` run with several stacks and `vr_enabled` on by default, so they will now run several publishers.
- Installer: `setup.ps1:191` already waits for iRacing to close, because it locks the DLL. No new files to package.
- Docs: `README.md` 107-126 (one stack "for now", step 4, key list, "first entry of `stacks`"); `installer/README.txt` HOTKEYS and VR; `CLAUDE.md` smoke case list and lines 113 ("Only the first stack is shown in VR"), 132 (single publisher), 133 (one quad, 1 ms wait), 136 (protocol), 250 (hotkeys).

## Conventions

As in the earlier phases, plus:

- **Layer**: no project headers, static functions, `next_` for the runtime's functions, `logf()` only for events, never per frame. Only 1.0 core OpenXR functions.
- **Shared memory**: append fields only, 0 means not set, don't change the version. Write data, then `MemoryBarrier()`, then the counter.
- **Comments** explain why, especially about what may not block.
- **Docs**: `installer/README.txt` and all PowerShell are ASCII only.

## Edge Cases

- Heartbeat 0, 1000 and 1001 ms old, and newer than `nowMs`. Read the volatile value once into a local.
- `maxLayers` 0, equal to and below the number of app layers; `wanted` 0.
- Slots 1 to 3 never written (older exe), or left by a crash.
- Slot reused after a stack is removed: `textureGen` must continue, or the layer keeps an old texture.
- The stack in slot 0 removed while others stay; then a new stack takes slot 0.
- One slot resized while the others are steady; two stacks of the same size (same texture generation).
- Swapchain creation or texture opening fails for one slot; several images not ready in one frame.
- Session destroyed or created again with several slots active.
- VR switched off and on; overlays off and on by switch or hotkey; stacks hidden off track while a stack with a teammate stays.
- Selection: selected stack removed; its id reused; only one stack left; select key with no stacks; stack order changed by hand in the file; new stack added from the window or a menu while already in Move & resize.
- Nudge after a drag, and a drag after a nudge: both saves write the whole layout.

## Risks

1. **The startup log can save an empty hotkey.** `getString()` inserts its default when the key is missing (`Config.cpp:156-165`). The log lines pass `""`, which works only because `registerHotkeys()` ran first. The select key is registered only in Move & resize, so its log line must pass `"ctrl-shift-n"`, or the key is stored as empty and never works.
2. **Unknown hotkeys save and reload.** The last `else` in the hotkey handler (651-668) does that for every id. Handle the select key in its own branch before it. Add its enum value after `Exit` so that existing ids stay: `menu` posts id 4, and `PostHotkey` in the new case needs the select id and 100 + index.
3. **How `onSelect()` reaches `main.cpp`.** The overlay has no link to main, and the spec only says that it records the id. Suggestion: record it in the overlay class and let the main loop take it over before drawing and before handling nudges.
4. **A drag blocks the main loop.** Windows runs its own message loop inside the window procedure, so the other stacks aren't updated. After 1 s their heartbeats are stale and they disappear in the headset until the button is released. The outline of the previously selected stack also changes only then. This happens today with one panel; now it is visible. Accept it, or record it as a follow-up.
5. **A click without dragging.** `WM_ENTERSIZEMOVE` should arrive when the title area is pressed, but this wasn't tested here. Clicking a panel's menu button doesn't select, because it is handled as a client click. Check a plain click with `ClickIn`.
6. **What "newly added" means.** `syncStacks()` also returns every stack as new at startup, after a reload and so on. Select the new stack where the `at == "new"` command succeeds (`layout.stacks.back().id`), and fall back to the first stack whenever the selected one is missing.
7. **Wait budget wording.** The spec allows one 1 ms timeout per frame, but successful waits of just under 1 ms in four slots would add up to almost 4 ms. Safest: only the first wait in a frame gets 1 ms and all later ones get 0, or keep the time that is left. This also fits "one 1 ms wait per frame in total".
8. **Swapchain retries.** `openSharedTexture()` calls `createSwapchain()` (361) without setting `nextSwapchainAttemptMs`, so a failure is retried on the next frame once before the one-second limit applies. Set the time there too.
9. **Room for quads.** Work out `vrQuadRoom()` before copying, so that no time is spent on slots that can't be shown. Today `prepareFrame()` runs before the layer count is checked (512).
10. **Read-only view in the layer.** It is mapped with `FILE_MAP_READ`; a write would crash iRacing. `vrSlot()` takes `void*` and returns a non-const pointer, so assign it to `const VrSharedHeader*` at once, or add a const overload.
11. **Slot assignment isn't testable in `main.cpp`.** The contract wants a unit test that each stack gets its own slot. Suggestion: a small pure function for the lowest free slot next to the other slot rules in `VrShared.h`.
12. **VR textures over Remote Desktop.** Nobody has checked that shared textures work in the current session. If creation fails, `publish()` returns before setting `visible`, and `vrstacks` can't pass. The app log then has "VR: could not create shared texture". Check this first.
13. **Reading the mapping in the smoke test.** Open it read-only and close it after each read: a handle that stays open keeps the memory alive after the app ends. A missing mapping throws and counts as no visible slot. Heartbeats are `GetTickCount64()` values, which .NET Framework doesn't offer; import the function in the C# helper.
14. **Comparing positions.** The config file is written with 2 decimals, and the slot holds the center of the whole stack (`stackVr()`), not the anchor row. Use stacks of one panel, or calculate the expected value, with a tolerance.
15. **"Saved once".** Nudges are in memory until Move & resize ends, but any other change saves everything. Don't add, remove or drag between nudging and that check. A file change from outside also discards unsaved nudges, as today.
16. **Orange outline in captures.** `CountTrace()` counts orange as the front trace. `move` captures two stacks in Move & resize and would then pass "draws both traces" more easily; its check for movement still works. `stacks` expects changing pixels there, which a steady outline doesn't affect.
17. **`tests/sim-pc.sh build` builds only Release and doesn't check the export.** Building Debug and checking `xrNegotiateLoaderApiLayerInterface` (for example with `dumpbin /exports`) are separate steps on the Sim PC.
18. **Changing the select key during Move & resize.** `handleConfigChange()` calls `registerHotkeys()`, not the nudge registration, so a new key works only after entering the mode again. Fine, or register again when in that mode.
19. **Frame rate.** Each overlay has its own device and waits in `Present( 1, 0 )`. Phase 2 measured about 32 frames/s with four stacks over Remote Desktop. Now each also copies a texture; watch the packet rate check in `stacks` (at least 16 a second).
20. **120 s limit per smoke case** (`tests/sim-pc.ps1:130`), and the cases use John's desktop.

Decision log: no logged reason is contradicted by the code. "An older layer still shows the first stack" holds as long as the stack in slot 0 exists; the spec accepts the exception.

---

# Phase 3 (shortened)

**Gates**: 5/5 ready. **Verdict**: GO. Scouted at commit `442928f`. Implemented in `8317025`; deviations are in `implementation-notes-phase-3.html`.

## Phase 3: Key Patterns

- The menu button is drawn in every panel. `buttonRect()` and `buttonAt()` use the same rows as `onUpdate()`; `onButton( x, y, down )` now gets coordinates.
- Menu tree from `showMenu()`, built on the main thread and shown only through `panel_showStackMenu()`. Commands are JSON strings from the builders in `PanelMessages.h`.
- `fillMenu()` in `ControlPanel.cpp` grays an entry without a command and children.
- Smoke: `Open-Menu`, `Select-Path`, `Get-MenuText`, `Get-Menus`. `MenuItems()` adds `*` when checked and `-` when disabled.

## Phase 3: Dependencies

- `isButton()` / `onButton()` are called only by `windowProc`.
- Menu commands go through `queueCommand()` -> `panel_poll()` -> `parsePanelCommand()` -> `changeLayout()`, then save, `handleConfigChange()`, and `setUiEdit( true )` for `at == "new"`.
- `syncStacks()` deletes overlays from the main loop, never inside a window procedure.

## Phase 3: Conventions

- Overlay header: the upper half has spaces inside parentheses, the drawing half doesn't.
- Smoke: real mouse only through `[Win]`; `Wait-Until` for anything asynchronous; `$script:flip` once per case; ASCII only.

## Phase 3: Edge Cases

- Press and release on different buttons; panel gone or moved at release; panel removed while its menu is open.
- One panel, 5 panels, 4 stacks; last panel removed from the menu; new panel while Move & resize is already on.
- Low rows and narrow windows; without WebView2; exit hotkey while a menu is open.

## Phase 3: Risks that still apply

- A menu is a snapshot, and a reused id could make an old menu act on a new panel; very unlikely.
- The mouse resting on a button changes its pixels, which can matter between two captures.
- `ClickIn` clicks whatever window is on top; keep stacks apart.
- `PostHotkey` needs a visible overlay window to find the thread.
- About 32 frames/s over Remote Desktop: base limits on packets and captures, not on frame counts.
- README VR table: placement is in each entry of `Layout.stacks`; `vr_enabled` stays under `OverlaySlipAngleFrontRear`.

---

# Phase 2 (shortened)

**Gates**: 5/5 ready. **Verdict**: GO. Scouted at commit `74191f5`. Differences are in `implementation-notes-phase-2.html`: vsync fallback not used, `Overlay::releaseVr()` added, page height reduced.

## Phase 2: Key Patterns

- `Layout.h`: `Panel`, `Stack{id,row,vr,top,panels,above(),below()}`, `Layout{stacks}`, `MAX_STACKS` 4, `MAX_PANELS` 5. Operations return false and change nothing when impossible.
- Ids are "largest + 1", so removing the newest stack or panel and adding another reuses its id.
- `Config`: `getValue()` inserts nothing, `setValue()` creates or repairs the section; `setInt/setFloat/setBool` need the section to exist; getters insert their default.
- `windowProc`: `WM_MOVING` and `WM_SIZE` save only in Move & resize. `SetWindowPos` inside `configChanged()` sends `WM_SIZE` at once, so a save can happen in the middle of it.
- `onUpdate()` draws from members set in `onConfigChanged()`, not from the config.
- The first `handleConfigChange()` comes from the first status change. `ir_tick()` waits up to 16 ms, so an empty layout doesn't make the loop spin.

## Phase 2: Dependencies

- `Overlay.h` virtuals: used by the slip overlay and `OverlayDebug` (Debug only).
- `PanelMessages.h` may include `Layout.h`; `ControlPanel.h` must not, because `ControlPanel.cpp` has its own `struct Panel`.
- The section `OverlaySlipAngleFrontRear` is also read by `TeamTelemetry.cpp` and `ReferenceLap.cpp` (geometry).

## Phase 2: Conventions

- Only the main thread touches `g_cfg`, the layout, overlays and picojson.
- Invalid commands are logged as `Ignored an invalid window command: ...`; smoke tests look for that text.
- Page: names through `textContent` only, no external resources.
- `$LapsSetting` in every config used with `FakeSim`.

## Phase 2: Edge Cases

- Empty layout; first stack removed while others remain; ids reused; stack order changed by hand.
- `at:"new"` while Move & resize is on, or while "Show panels" is off.
- Overlays disabled and enabled again during Move & resize; the user's name changes; Debug builds have `OverlayDebug` in the same vector.

## Phase 2: Risks that still apply

- Placement must be read, changed and written whole: start from `readPlacement()` and replace only the row or only the VR part.
- `syncStacks()` must leave `OverlayDebug` alone, and `getName()` is the same for all stacks.
- Base `readPlacement()` inserts missing keys: keep the VR keys behind `canShowInVr()`.
- Order for new instances: `enable`, `configChanged()`, then `enableUiEdit( true )`.
- `Test-Move` asserts that the page fits its window without scrolling.
- PowerShell 5.1 unrolls single-element arrays; use `@( )` and enough `-Depth`.
- "Only the first stack in VR" and "two publishers on one mapping break the picture" were true until this phase.

---

# Phase 1 (shortened)

**Gates**: 4/5 ready (edge case coverage not-ready, because of the contradiction below). **Verdict**: GO. Scouted at commit `4db782a`.

## Phase 1: Key Patterns

- `Rows.h`, `StackLayout.h` and `Layout.*` are pure code. `Place ==` ignores `linedUp`.
- `StackLayout.h`: `stackWindow()`, `stackRow()`, `stackVr()`, `MIN_ROW_HEIGHT` 30. `above` or `below` can be negative, and their sum can be 0 although the panel has moved.
- `VrPlacement` defaults: 0, -0.25, -0.6, yaw 0, pitch 20, width 0.3, height 0 (follow the window).
- `parsePanelCommand()` fills a local command and assigns it only on success.

## Phase 1: Dependencies

- `stackVr()` - `Overlay.cpp` (publish) and the tests. `stackWindow()` / `stackRow()` - `Overlay.cpp`, the slip overlay and the tests.
- Project files list sources by hand: `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj`.

## Phase 1: Conventions

- PascalCase types and files, camelCase functions, `UPPER_CASE` constants, `m_` members; `#pragma once`; 4 spaces; braces on their own line; LF line endings.
- Pure code returns false or a default and doesn't log; the caller logs. Check `is<>()` before `get<>()`.
- Tests: `static void test_*()` with `CHECK(cond)`; config in memory only, never `g_cfg.save()` or `load()`.

## Phase 1: Edge Cases

- Damaged JSON of every kind, too many stacks or panels, huge or duplicate ids, unknown ids, the anchor row without a panel, small screens.

## Phase 1: Risks and decisions that still apply

- **Middle panels**: rows are contiguous, so adding or removing in the middle of a stack moves the panels on one side by a row. Implemented that way; see `implementation-notes-phase-1.html`.
- `picojson.h` writes fractions with 2 decimals; use a tolerance after a save and reload.
- `picojson::value( double )` throws for NaN and infinity.
- Unknown keys in the layout are lost on the next save.
- The Mac has no compiler for this project, so every check is a round trip to the shared Sim PC.
