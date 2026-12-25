# Implementation Spec: Management Window - Phase 2

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Add the remaining everyday controls to the phase 1 window: Move & resize, VR on/off, scroll speed and team name. They extend the same command and state messages, and every change goes through the existing path of set value, `g_cfg.save()`, `handleConfigChange()`.

Move & resize also has to work with iRacing closed. Edit mode becomes part of the rule that decides whether an overlay exists, and overlays without live data draw a moving sample.

The threading rule from phase 1 still holds: only the main thread touches `g_cfg`, overlays, iRacing or team state, and picojson.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Sample data during Move & resize** — rejected: button enabled only while driving. Lets people set up before a race.
- **Everyday controls only** — rejected: toggles only, or every setting. Colors, thresholds, geometry, relay settings and hotkeys stay in `config.json`.
- **"See what you're switching" design** — rejected: Windows settings style, or compact button box.
- **Installers stop overwriting an existing team name or Teammate switch** — rejected: keep overwriting them on every install. These are now user-facing choices; the team key and relay address are still updated.
- **Separate window thread** — rejected: run the main loop from a timer while the window is dragged.
- **John does the acceptance walkthrough** — rejected: unaided teammate trial.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke settings`

**Playground**: the phase 1 smoke runner; open `ui/panel.html` in a browser for layout work.

**Why this approach**: the new behavior is visible only as real windows and saved settings.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `PanelMessages.h` | New command types and state fields |
| `PanelMessages.cpp` | Parse, validate and serialize them |
| `ui/panel.html` | Move & resize button and settings rows |
| `main.cpp` | One function for edit mode; edit mode in the enable rule; new commands |
| `Config.h` | `setString` |
| `Config.cpp` | `setString` |
| `OverlaySlipAngleFrontRear.h` | Sample data in edit mode |
| `OverlaySlipAngleRemote.h` | "Sample" label in the header |
| `TeamTelemetry.h` | Declare `sampleSlipInputs` |
| `TeamTelemetry.cpp` | Define `sampleSlipInputs` |
| `tests/telemetry_tests.cpp` | New command and sample data tests |
| `tests/smoke.ps1` | Cases `settings` and `move`; overlay check in `window` |
| `tests/sim-pc.ps1` | Test the setup override rule in `installer` |
| `installer/setup.ps1` | Keep an existing team name and Teammate switch |
| `installer/README.txt` | New controls |
| `README.md` | New controls |
| `CLAUDE.md` | Edit mode, sample data and override behavior |

## Implementation Details

### Messages

**Pattern to follow**: phase 1 `parsePanelCommand`

| Command | Rule |
| --- | --- |
| `{"cmd":"moveResize","on":true}` | Boolean |
| `{"cmd":"vr","on":true}` | Boolean |
| `{"cmd":"scrollSpeed","value":0.35}` | Finite number from 0.1 to 8 (`MIN_SCROLL_SPEED`, `MAX_SCROLL_SPEED`); reject anything else |
| `{"cmd":"teamName","value":"Jörg"}` | String; trim spaces; empty is allowed and means the iRacing name |

State adds `moveResize`, `vr`, `scrollSpeed` and `teamName`. Don't add new name-length rules: `cutToWireLimit` already trims to 32 characters when sending. The page uses `maxlength="32"`.

**Feedback loop**:
- **Playground**: `tests/telemetry_tests.cpp`, tests first.
- **Experiment**: speeds 0.1, 8, 0.09, 8.01, `"1"` and `1e999`; names empty, spaces only, `Jörg`, and one with quotes.
- **Check command**: `tests/sim-pc.sh unit`

### Main loop

1. Move the hotkey's edit-mode code (`main.cpp`, `Hotkey::UiEdit` branch) into one function that both the hotkey and `moveResize` use. It keeps the VR nudge hotkeys, the single save of VR nudges on leaving, and `giveFocusToIracing()`.
2. Pass edit mode to `handleConfigChange`. An overlay exists when its `enabled` setting is on **and** (edit mode is on **or** the current connection rule allows it). This must hold on every reload: dragging an overlay saves on each `WM_MOVING` (`Overlay.cpp:77`), the watcher reloads, and the old rule would close the overlay mid-drag.
3. Turning edit mode on or off calls `handleConfigChange` so overlays appear and disappear.
4. `vr` sets `OverlaySlipAngleFrontRear.vr_enabled`; `scrollSpeed` sets `scroll_speed` for `OverlaySlipAngleFrontRear` **and** `OverlaySlipAngleRemote`, so both graphs match; `teamName` sets `General.team_name`. Existing scroll hotkeys keep changing only the user's own overlay. The page shows the user's own value.
5. `Config::setString` uses `getOrInsertValue`, so a missing section can't fail.

### Sample data

**Overview**: `static SlipInputs sampleSlipInputs( double t )`, a pure function: 40 m/s forward with slowly varying yaw rate, lateral speed and steering, so front and rear traces differ and stay within about 10 degrees.

1. In `OverlaySlipAngleFrontRear::onUpdate`, when `readInputs` returns false and edit mode is on, use the sample with default geometry instead of zeros.
2. The user's own `readInputs` always returns true today. While edit mode is on and the car isn't on track, return false so the sample is used. Live data always wins. Confirm that `ir_IsOnTrackCar.getBool()` is safe and false when iRacing is closed.
3. The Teammate overlay (`OverlaySlipAngleRemote.h`) already returns false when neither a teammate nor the user is driving. In its `drawHeader`, show "Sample" when `m_driver` is empty and edit mode is on; the header background is only 33 px wide while `m_driver` is empty, so widen it for that label too.
4. Clear the trace history when edit mode ends, so sample curves never sit beside real data.

Put the function where `tests/telemetry_tests.cpp` can reach it without Direct2D (`TeamTelemetry.h` already holds `SlipInputs`).

**Feedback loop**:
- **Playground**: unit test for the function, then the `move` smoke case.
- **Experiment**: sample at t = 0, 1, 2 and 5 s: finite, not constant, front and rear differ.
- **Check command**: `tests/sim-pc.sh smoke move`

### Page

1. "Move & resize" is the primary button (white on slate) at the right of the status area. While on it reads "Done moving", and a line under the status says "Drag an overlay to move it. Drag its bottom-right corner to resize it."
2. Rows above Exit in the recessed footer: "Show in VR headset" (switch), "Scroll speed" (range 0.1 to 2, step 0.05), "Your name for teammates" (text, placeholder "Your iRacing name").
3. If the saved speed is above 2, raise the slider's maximum to that value instead of changing the setting.
4. Send the slider and name on `change`, not `input`, to avoid a save and reload per pixel or keystroke. Don't overwrite a control that has focus when new state arrives.

### Installer overrides

`setup.ps1` writes per-person values over the user's config on every run. Change this for the two settings the window controls only: keep an existing non-empty `General.team_name` and an existing `OverlaySlipAngleRemote.enabled`. Everything else, including `relay_host` and the team key, is still replaced.

Move the merge loop into a function in `setup.ps1`. The `installer` check loads just that function by parsing the file (`[System.Management.Automation.Language.Parser]`) and tests: empty config, existing name, empty existing name, existing switch off, and a changed `relay_host`.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | New commands, state JSON, `sampleSlipInputs` |

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | Cases `settings`, `move`, and an extended `window` |

- **settings**: start from a customized `config.json` (custom colors, hotkeys, `team_vars`, geometry). Set speed, VR and a non-ASCII name in the page, exit, restart, and assert the page shows them. Every key that was in the original file and wasn't changed keeps its value. Newly added default keys are fine.
- **move**: with both overlays on, click Move & resize and assert both `overlay` windows are visible. Capture one twice with `PrintWindow` (`PW_RENDERFULLCONTENT`) and assert the content changes. Move and resize it with `SetWindowPos` (the size change triggers the save), wait for the reload, assert it is still visible and `window_pos_x` / `window_pos_y` were saved. Click "Done moving" and assert both windows are gone.
- **window**: hide the window during Move & resize and assert the overlay windows stay.

### Manual Testing

- [ ] John's walkthrough (contract gate), including an on-track session and VR if available.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Out-of-range or wrong-type value | Ignore, log one line; the next state restores the control |
| `config.json` can't be saved | Existing log message from `Config::save()` |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Edit mode | Overlay vanishes mid-drag | Config reload while iRacing is closed | Can't position overlays | Edit mode is part of the enable rule; `smoke move` covers it |
| Edit mode | Unsaved VR nudges lost | Exit while in edit mode | Placement lost | Exit keeps saving pending nudges |
| Sample data | Mistaken for real data | Edit mode left on while going on track | Misleading trace | Live data wins; history cleared when edit mode ends |
| Page | Typing overwritten | State arrives while the name field has focus | Lost input | Skip focused controls |
| Setup | Default counted as a choice | An older config already holds `enabled: false` from a default | Teammate overlay stays off after a per-person install | Accepted: it can now be switched on in the window |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke toggles
tests/sim-pc.sh smoke window
tests/sim-pc.sh smoke settings
tests/sim-pc.sh smoke move
tests/sim-pc.sh installer
```

There is no linter or CI in this repo. Phase commits must include `docs/ideation/management-window/spec-phase-2.md` in the body.

## Rollout Considerations

- **Rollback plan**: revert the branch. No setting changes format.
- **After this phase**: John's walkthrough with a rebuilt installer.
