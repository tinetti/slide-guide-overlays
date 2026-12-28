# Implementation Spec: Panel Layouts - Phase 4, Zoom

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

This branch is built on top of `feat/metrics-palette` (John, 2026-12-28), which is finished but not merged yet. Its code is in this worktree.

The zoom sits between what is saved and what is shown. Saved placements never change with it. The window and the VR panel are calculated from the saved placement and the zoom, and a drag is calculated back.

Two existing habits must change first. Every size change of a window in Move & resize is saved today, also one the app makes; and a plain move saves the size again.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **One zoom per PC, separate for screen and VR** — rejected: Fitting received layouts automatically, or resizing the open layout. John's choice; saved places are never recalculated, so nothing drifts
- **Zoom keys only in Move & resize mode** — rejected: Always. Global keys are taken from every other program, also zooming in a browser

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests for the calculations, then the smoke case with real keys and drags.

**Why this approach**: rounding is where this goes wrong, and it shows in numbers.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Zoom.h` | The calculations, pure |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Overlay.h`, `Overlay.cpp` | Placing with zoom, saving only what the user changed |
| `OverlaySlipAngleFrontRear.h` | The zoom from the settings |
| `StackLayout.h` | The smallest row height as a parameter |
| `main.cpp` | Keys, command, state |
| `PanelMessages.h`, `PanelMessages.cpp` | `zoom` command, `zoomScreen` and `zoomVr` in the state |
| `ui/panel.html` | Two rows in Settings, like Scroll speed |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new file |
| `tests/telemetry_tests.cpp` | Suite `zoom` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `zoom` |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Zoom and its keys |

## Implementation Details

### The calculations

**Pattern to follow**: `StackLayout.h`

```cpp
static const int MIN_ZOOM = 25, MAX_ZOOM = 200, ZOOM_STEP = 5;     // percent

// Around the middle of the screen. The row may get lower than MIN_ROW_HEIGHT, which counts for the saved one.
inline RowRect zoomRow( RowRect saved, int percent, int screenW, int screenH );
// After a drag. A move changes only x and y of `saved`, a resize also w and h.
inline RowRect unzoomRow( RowRect shown, bool resized, RowRect saved, int percent, int screenW, int screenH );
// Sideways and up around the default place (VrPlacement()); the distance and the turns stay.
inline VrPlacement zoomVr( VrPlacement saved, int percent );
```

- Zoom the anchor row, then `stackWindow()` with whole rows of that height, at least 8 pixels.
- A VR height of 0 follows the shape of the row. Take that from the saved row, not from the window, or the screen zoom would change it. `nudgeVr()` too.
- `nudgeVr()` changes the saved values, so a step looks smaller at a smaller zoom.
- At 100% every result is exactly what it is today.

**Feedback loop**:

- **Playground**: `test_zoom()`, printing `suite zoom: ok`
- **Experiment**: 25, 50, 75, 100 and 200%; a row 100 pixels high at 25%, moved; stacks that touch; negative `above()`; a second monitor on the left
- **Check command**: `tests/sim-pc.sh unit`

### Saving only what the user does

- `Overlay` knows when it places its own window (a flag around `SetWindowPos()` and the creation). `WM_SIZE` then only resizes, and doesn't save.
- `WM_MOVING` saves the position; `WM_SIZE` from the user saves the size as well.
- `applySavedPos()` still snaps to whole rows afterwards.
- Do this first, on its own, and run `move`, `stacks` and `layouts` before adding the zoom.

### Keys and Settings

- `General.zoom_screen` and `General.zoom_vr`, whole percents, default 100, limited when read.
- In Move & resize only: ctrl and `VK_OEM_PLUS` or `VK_ADD`, `VK_OEM_MINUS` or `VK_SUBTRACT` for the screen, with shift for VR. By key code in a table like `VrNudgeKeys`, because `parseHotkey()` takes + and - as separators. Holding a key repeats.
- Windows can send the number pad keys as others when shift is down. If so, offer only the main keys for VR, and say so in the README.
- A step changes the setting and calls `handleConfigChange()`; the file is saved on leaving the mode, like the VR nudges, and on exit.
- `{"cmd":"zoom","where":"screen","value":75}`, or `"vr"`; whole numbers from 25 to 200.
- The text on the panels keeps its size on screen.
- The headset shows the window's picture, so a small screen zoom makes the VR picture coarser. Say so in the README: with monitors off, leave the screen zoom at 100%.

**Feedback loop**:

- **Playground**: the smoke case; VR through the shared memory
- **Experiment**: out to 25% and back with the keys, comparing the saved text; a drag at 50%; the keys outside Move & resize
- **Check command**: `tests/sim-pc.sh smoke zoom`

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Placing | Zoom changes the layout | `WM_SIZE` from the app is saved | Unsaved changes, and drift | The flag; saved text compared in the smoke case |
| Placing | Wrong height after a move | A low row at a small zoom | The panel grows at 100% | A move never saves the size |
| Keys | Another program has the key | `RegisterHotKey()` fails | The key does nothing | Log it; Settings works |
| Screen | A stack outside the screen | 200% | Can't be dragged | Zoom out again; Settings works |
| Text | The title covers a low panel | 25% on screen | Hard to read | Accept; the text stays readable |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke zoom move stacks layouts vrstacks settings
tests/sim-pc.sh smoke all
tests/sim-pc.sh installer
```

## Manual Testing

- [ ] In the headset, VR zoom makes all stacks smaller and bigger together
- [ ] Switching between two layouts leaves no old panel behind
