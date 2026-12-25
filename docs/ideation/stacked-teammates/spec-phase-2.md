# Implementation Spec: Stacked Teammates - Phase 2

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Add the two ways to change the stack: a menu button on the overlay and Off, Above and Below choices in the management window. Both send the same command through the management window's existing queue, so there is one code path that saves the choice.

A native menu blocks the thread it runs on. It therefore opens on the management window's thread, which already runs the tray menu, and never on the main loop that draws overlays and sends telemetry. The threading rule still holds: the window thread never touches `g_cfg`, team state or picojson. It receives a ready-made list and returns a command.

Then remove the separate Teammate overlay everywhere.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Open the menu on the management window's thread** - rejected: open it from the main loop. It would freeze overlays and telemetry.
- **Same choices in the management window** - rejected: offer nothing there. The overlay isn't on screen until the user is on track.
- **Menu button always visible, dimmed** - rejected: only on mouse-over. Easier for a new user to find; the cost is a faint icon in VR.
- **Keep the user's own relayed data as a menu entry** - rejected: drop it. The user wants to check the connection without a teammate online.
- **Save one position per teammate** - rejected: separate above and below lists.
- **Remove the separate overlay in this phase, together with its switch** - rejected: remove it in phase 1.
- **Build between the management window's phases 1 and 2** - rejected: after it, or before it. Overtaken: its phase 2 was finished first, so this phase changes that code instead of its plan.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke menu` (for page layout, open `ui/panel.html` in a browser)

**Playground**: the simulated session and fake relay from phase 1.

**Why this approach**: the risk is in real clicks, focus and threads.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Overlay.h` | `virtual bool isButton( int x, int y ) const` and `virtual void onButton()` |
| `Overlay.cpp` | Route clicks to the button |
| `OverlaySlipAngleFrontRear.h` | Draw the button; request the menu |
| `ControlPanel.h` | `panel_showStackMenu` |
| `ControlPanel.cpp` | Show the menu and queue the choice |
| `PanelMessages.h` | `Stack` command; stack entries in the state |
| `PanelMessages.cpp` | Parse and serialize them; drop the old overlay name |
| `ui/panel.html` | Teammate choices replace the switch |
| `main.cpp` | Handle `Stack`; build the entries; remove the old overlay |
| `TeamTelemetry.h` | Remove `team_viewedDriver` and `viewedPeer` once unused |
| `TeamTelemetry.cpp` | Same |
| `iron.vcxproj` | Remove `OverlaySlipAngleRemote.h` |
| `iron.vcxproj.filters` | Same |
| `installer/users/austin.json` | Remove the `OverlaySlipAngleRemote` section |
| `installer/users/john.json` | Same |
| `installer/users/pauly.json` | Same |
| `installer/README.txt` | Describe stacking |
| `README.md` | Same, including what happens near the top of the screen |
| `CLAUDE.md` | Stack settings, row rule, menu thread, removed overlay |
| `tests/telemetry_tests.cpp` | New command and state tests; drop tests of removed functions |
| `tests/smoke.ps1` | Cases `menu` and `choices`; update `toggles`, `status`, `window`, `settings`, `move` |
| `tests/sim-pc.sh` | Accept the new cases |
| `tests/sim-pc.ps1` | Accept the new cases; drop the Teammate switch cases in the installer test |
| `installer/setup.ps1` | Drop the rule that keeps an existing Teammate switch |
| `installer/build-installer.ps1` | Update the comment about that rule |

### Deleted Files

| File Path | Reason |
| --- | --- |
| `OverlaySlipAngleRemote.h` | Replaced by stacked rows |

## Implementation Details

### Messages

**Pattern to follow**: `toggle` in `parsePanelCommand`

- Command: `{"cmd":"stack","name":"Pauly","pos":"below"}`. `name` is a non-empty string of at most 128 bytes (32 characters in UTF-8); `pos` is exactly `off`, `above` or `below`. Reject anything else.
- State: replace the old overlay's entry with `"stack":[{"name":"Pauly","pos":"below","me":false}]`. Keep `teammate`.
- `toggle` accepts only `OverlaySlipAngleFrontRear`.
- `std::vector<StackEntry> stackEntries( names, saved, myName )` is pure: every name heard from, every saved name and the user's own, without duplicates, sorted by name with the user last.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp`, tests first.
- **Experiment**: each position; `"pos":"left"`; missing, empty, non-string and 129-byte names; names with quotes, `&`, `<` and non-ASCII; a saved name never heard from; a name both heard and saved.
- **Check command**: `tests/sim-pc.sh unit`

### Main loop

`Stack` sets or removes the value in `StackedTeammates`, then `g_cfg.save()` and `handleConfigChange()`, like `toggle`.

### Menu button

1. Draw three lines in a 28 x 28 px box, 5 px from the lower left corner of the **user's own row**. 35% opacity, 90% while the mouse is over it. Check `GetCursorPos` once per frame; no mouse tracking messages are needed.
2. `windowProc` ignores everything outside Move & resize today. Handle `WM_LBUTTONUP` on the button before that early return. In Move & resize, `WM_NCHITTEST` returns `HTCLIENT` over the button instead of `HTCAPTION`, so it works there too.
3. `onButton` calls `panel_showStackMenu` with the current entries.

### Overlay menu

```cpp
struct StackMenuItem { std::string name, label, pos; };   // UTF-8
void panel_showStackMenu( const std::vector<StackMenuItem>& items );  // main thread; returns at once
```

1. Copy the items behind the existing mutex and post a message to the window thread. Ignore a request while a menu is open.
2. One submenu per teammate, "Stack Pauly", with Off, Above and Below and a radio mark on the current one. The user's own entry reads "Stack my relayed data".
3. With no entries, show one disabled line: "Team sharing isn't set up on this PC", or "No teammates heard from yet". The main thread chooses the text.
4. Names come over the network: use the wide menu functions and double every `&`.
5. Open it at `GetCursorPos()` read **on the window thread**. That thread is DPI aware and the overlay isn't, so coordinates from the overlay would be wrong on a scaled display.
6. Follow `showTrayMenu` for `SetForegroundWindow` and `TPM_RETURNCMD`.
7. The window thread can't use picojson. Build the command by hand, escaping quotes, backslashes and control characters in the name.
8. When the menu closes, give focus back to iRacing (`giveFocusToIracing`), but only if this app still has the foreground. Clicking another program to dismiss the menu must not pull the user back.

**Feedback loop**:
- **Playground**: `smoke menu`.
- **Experiment**: choose each position; press Esc; click elsewhere; close the management window first, then use the menu; run without the WebView2 runtime.
- **Check command**: `tests/sim-pc.sh smoke menu`

### Management window page

1. Replace the Teammate switch with a "Teammates" group: one row per entry with the name and three native radio buttons (Off, Above, Below) in a `fieldset` with the name as `legend`. Keep the "{name} is driving now" line.
2. The user's own entry reads "My relayed data" with "Checks your connection to the team".
3. With no entries: "Team sharing isn't set up on this PC", or "No teammates heard from yet".
4. Names through `textContent` only. Rebuild rows only when the list of names changes, so keyboard focus isn't lost four times a second.
5. While iRacing is connected, the user isn't on track and someone is stacked, the status detail reads "Your overlay is showing so you can watch your teammates". Keep today's text otherwise. Change "No teammate is driving, so this shows your own data" to "No teammate is driving".

**Feedback loop**:
- **Playground**: `ui/panel.html` in a browser, with sample entries.
- **Experiment**: 0, 1 and 5 teammates; a 32-character name; keyboard only.
- **Check command**: `tests/sim-pc.sh smoke choices`

### Management window features already built

The management window's phase 2 is finished, so its code changes here instead of its plan. Leave `docs/ideation/management-window/` alone: it records what was built.

1. The "Sample" label goes away with `OverlaySlipAngleRemote.h`. Stacked rows already show sample data in Move & resize (phase 1).
2. `PanelCommand::ScrollSpeed` in `main.cpp` sets only `OverlaySlipAngleFrontRear`; all rows use it.
3. `Merge-Overrides` in `installer/setup.ps1` drops the `OverlaySlipAngleRemote.enabled` exception, and `tests/sim-pc.ps1` its test cases for it. Keep the `team_name` rule and its tests. Update the comments there and in `installer/build-installer.ps1`.
4. `smoke move` covers one overlay window with a stacked row, not two windows. `smoke settings` drops the old overlay's section.
5. The Teammates group goes where the Teammate switch is now, above the settings rows. The page must still fit its window or scroll with several teammates.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `stack` command, `stackEntries`, state JSON |

Use a made-up overlay name in the "unknown overlay" test; the contract's search rejects the old name anywhere in code.

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | Cases `menu`, `choices`, and updated `toggles`, `status`, `window`, `settings`, `move` |

- **menu**: on track in the simulated session, with a fake teammate sending changing data. Click the button with real mouse input and wait for a `#32768` window. While it is open for 3 s, count packets at the fake relay (at least 40 at 20 a second) and check that a stacked row's picture keeps changing. Choose Below by clicking the item (`GetMenuItemRect`, from a DPI-aware thread). Assert `config.json`, the window height, and that it survives a restart. Repeat with Off.
- **choices**: click each radio button and wait for `config.json`; edit `config.json` and wait for the page.
- **toggles**, **status**, **window**, **settings**, **move**: drop the old overlay; keep every other assertion.

### Manual Testing

- [ ] John reads `README.md` and `installer/README.txt`.
- [ ] John's walkthrough: on track, teammate online, headset on.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Invalid `stack` command | Ignore it and log one line, like other commands |
| Menu can't be created | Log one line; the management window still works |
| Web view runtime missing | The menu still works, because the window thread runs without it |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Menu | App hangs on exit | Exit hotkey while the menu is open | Process stays | `panel_stop` posts `WM_CANCELMODE` before the quit message; add this to `smoke menu` |
| Menu | Teammate leaves while it's open | List is a snapshot | Choice for an absent teammate | Fine: they get a flat row |
| Menu | Broken command | Name with quotes or backslashes | Choice ignored | Escaping, and a smoke teammate with such a name |
| Button | Clicks meant for the game are taken | Mouse steering or black box use over the overlay | Menu opens by accident | Small target. The overlay already takes clicks today |
| Page | Focus lost while choosing | State arrives | Keyboard users can't choose | Rebuild only when names change |
| Existing installs | Teammate view gone after upgrade | Old section ignored | User must pick once | Accepted in the contract; README says so |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke stack
tests/sim-pc.sh smoke menu
tests/sim-pc.sh smoke choices
tests/sim-pc.sh smoke toggles
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke window
tests/sim-pc.sh smoke settings
tests/sim-pc.sh smoke move
tests/sim-pc.sh installer
```

There is no linter or CI in this repo. The phase commit body must include `docs/ideation/stacked-teammates/spec-phase-2.md`.

## Rollout Considerations

- **Rollback plan**: revert the branch.
- **After this phase**: rebuild the per-person installers, then John's walkthrough.
