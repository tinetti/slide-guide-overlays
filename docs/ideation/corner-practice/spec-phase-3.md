# Implementation Spec: Corner Practice - Phase 3: Corner list, and room in VR

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

`OverlayCornerList` is the first overlay beside the stacks. It uses the base class for its window, saved place and VR image, and draws a table from `corners_board()`. The base class and `main.cpp` assume in several places that every overlay is a stack; those places are changed for any overlay, without a framework around it. Phase 4 adds two more overlays the same way.

VR gets eight slots. The exe and the layer can be different builds, and a mapping of the old size can still be open, so both sides must cope with four.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-corner-practice` (never in the main checkout), on the branch `ideation/corner-practice`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `f91462b`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **The app counts corners itself, by rules that the user can change, when a reference is loaded**: rejected: Correcting single numbers per track, or a table of official numbers. John's choice; the rules work on every track without maintenance
- **Colors follow the corner live and are fixed at the next corner**: rejected: Only a final color, or judging the corner without its straight. Quick, and a slow exit still counts
- **Single passes count, from full laps and Active Reset**: rejected: Only corners of complete laps. John practises both ways
- **The list shows three times and one difference**: rejected: Differences only, or columns that can be chosen. John's choice; fewer settings
- **Green and red shades by the size of the difference**: rejected: Racing colors with purple. Shows how much, not only which way
- **Flashes 0.25 s apart by default, adjustable**: rejected: 1 s, 0.5 s or fixed distances. John's choice
- **BEST is the best clean pass of this session**: rejected: Best ever, or the corners of the best lap. Shows whether today's practice works, also with Active Reset
- **The app keeps the driven times by track position for the session, and cuts them into corners again when the corners change**: rejected: Keeping one best and last time per corner. With the best lap as reference, every new best lap would otherwise empty the list
- **List and marker are overlays of their own**: rejected: A new kind of panel in a stack. Everything in a stack assumes a graph over time with rows of equal height
- **Eight VR slots, falling back to four when an older mapping is still open**: rejected: Sharing the four slots. The list or marker would silently be missing next to four stacks
- **The list and the marker are off until the user switches them on**: rejected: On by default. Teammates who update shouldn't get three new windows
- **One smoke case for all three features**: rejected: One case each. A full run takes about 267 s of the 300 s limit
- **A reference without times by position (a lap saved by an old version, or imported from Garage 61 before this) gives corners and the marker, but no times; the list says to import or save it again**: rejected: Estimating the times from the speed. The car's line is longer or shorter than the track's middle, so an estimate can be off by more than the 0.05 s that count as equal
- **The bar, list and marker use the new rules; the optimum laps keep cornerBorders() with its fixed values. Both share the search for full-throttle stretches**: rejected: The adjustable rules for the optimum laps too. Critics: the contract didn't say which; this is the smaller change, and settings for the display don't affect lap times
- **The distance before the lift is calculated from the reference's speed and times**: rejected: Reading the track's length from iRacing. Critic: the app doesn't know the length; laps already have speed
- **Corner delta is only for the user (me)**: rejected: Every driver, like all other metrics. Critic: corner times for teammates are out of scope, so it would have no meaning for them
- **Hide panels and the switches for monitors and VR also control the list and the marker**: rejected: Switches of their own for each place. Critic: new overlays would ignore them; for the user they are all panels
- **In the fallback with four slots, stacks go first, and the window says that iRacing must be restarted for the rest**: rejected: Leaving something out without a word. Critic: the list or marker would silently be missing
- **Phase 1 first checks in a recorded .ibt what Active Reset does to time, position and incident count**: rejected: Simulating it from a guess. Critic: the simulated reset could pass while the real one fails
- **The acceptance check reads the saved output of a full smoke run on the same code**: rejected: Running all cases in the check. Critic: the verifier stops a command after 120 s
- **The VR slot tests get a new suite, vrslots-eight**: rejected: Extending the suite vrslots. Critic: its line is already printed today, so the check would pass without the feature

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke corners`

**Playground**: the unit tests (`tests/telemetry_tests.cpp`) for pure code, the smoke case `corners` for what is drawn, and `ui/panel.html` in a normal browser (sample state) for the page.

**Why this approach**: most risk is in windows, switches and slots, which only the real app shows.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `OverlayCornerList.h` | The list |

### Modified Files

| File Path | Changes |
| --- | --- |
| `CornerDisplay.h` | Rows and texts of the list, and which rows show |
| `Overlay.h`, `Overlay.cpp` | Shared switches for all overlays, a VR slot that can be missing, log texts |
| `OverlaySlipAngleFrontRear.h` | Only what the changes in the base class need |
| `main.cpp` | Creating the list, slots, enable rule, selection for the VR keys, command and state |
| `VrShared.h` | Eight slots, size of the mapping |
| `VrPublisher.h`, `VrPublisher.cpp` | Mapping with fallback |
| `xr_layer/layer.cpp` | Mapping with fallback, eight slots |
| `PanelMessages.h`, `PanelMessages.cpp` | `toggle` for `CornerList` (115), state |
| `ui/panel.html` | Switch, and the message about VR |
| `iron.vcxproj`, `iron.vcxproj.filters` | New file |
| `tests/telemetry_tests.cpp` | Suites `corner-display` and `vrslots-eight`; the old numbers at 6070 |
| `tests/smoke.ps1` | Case `corners`; `vrstacks` where it assumes four slots |
| `CLAUDE.md` | The list, eight slots, what applies to all overlays |

## Implementation Details

### 1. The list

```cpp
struct CornerListRow { std::string number, ref, best, last, delta; unsigned color; bool current; };
// One row per corner, then the lap
std::vector<CornerListRow> cornerListRows( const CornerBoard& board, float refLap, float bestLap, float lastLap );
// The first corner to show when only `room` fit: the current one stays in view
int firstShownCorner( int corners, int room, int current );
```

- Columns: number, REF, BEST, LAST, difference. Corner times with two decimals, laps as `lapTimeText( t, 2 )`; `-` for none.
- Each row is colored by the difference of LAST to REF with `cornerColor()`: the difference cell has it as background, the rest of the row stays dark, so the numbers stay readable.
- The corner the car is in has a mark, and its LAST and difference run live. The others show their last finished pass.
- LAP: the reference's time, the best clean lap of this session, and the last lap. A finished lap comes up to 3 s after the line, because the app waits for iRacing's time and for incidents.
- The header and LAP always show. If the corners don't fit at a readable size (12 px, or what the VR image needs), show as many as fit around the current corner.
- The text's size follows the window's size. `opacity` applies. The zoom, text size and `show_text` settings don't: they are for the stacks, and the list can be resized itself. Say so in `CLAUDE.md`.
- Without a reference or corners it shows the header and the reason. If `hasTimes()` is false: `Import or save the reference again`.
- In Move & resize without driving it shows made-up rows.
- Default place: 320 x 260 px at the left edge of the main screen, above the left corner marker. VR: 0.25 m wide, left of the default place of the stacks.
- It shows only while driving, and in Move & resize.

**Feedback loop**: **Playground** suite `corner-display`. **Experiment**: 0, 1, 3 and 40 corners; room for 1, 5 and all rows; the current corner first, last and unknown; missing best or last. **Check command**: `tests/sim-pc.sh unit`

### 2. Overlays beside the stacks

- `enabled` of the section `CornerList` is the list's own switch, false by default and written only when switched. `enabled`, `monitor_enabled` and `vr_enabled` of `OverlaySlipAngleFrontRear` ("Hide panels", monitors, VR) apply to it as well. Today `handleConfigChange()` (`main.cpp:413`), `updateOnMonitors()` and `isVrOn()` read the overlay's own section.
- Command `{"cmd":"toggle","overlay":"CornerList","on":true}`. The state's `overlays` lists it. The page has a switch "Corner list" in the group "Corners".
- The keys that move things in VR work on a selected stack (`selectStack()` `main.cpp:390`, `selectNextStack()`, the nudge keys, `takePressedStack()`). Extend the selection to every overlay that shows in VR: stacks first, then the list. The mark shows if there is more than one.
- Opening another layout doesn't touch the list (`openPanels()` deletes only stacks). Its place isn't part of a layout.

### 3. Eight slots

- `VR_SHARED_SLOTS` 8, `VR_SHARED_MAPPING_SIZE` 8192. The stride and the header don't change, nor does `VR_SHARED_VERSION`. Keep the old values as named constants for the fallback.
- **Exe**: iRacing's layer can hold a mapping of 4096 bytes open, also after the app was updated and restarted. `CreateFileMappingW` then gives that one, and mapping 8192 bytes fails. Map 4096 then.
- **Layer**: an older exe makes 4096 bytes. Try 8192, then 4096. Look only at the slots that are mapped.
- Never touch a slot beyond what is mapped, on either side. Put `vrMappedSlots( bytes )` in `VrShared.h` for both.
- Stacks go first: slots 0 to 3 are only for stacks (`vrFreeSlot()` for them looks there), and other overlays use 4 to 7. So an older layer still shows every stack, and no overlay can take a stack's slot.
- An overlay whose slot isn't mapped isn't published. Log it once, and the page shows "Restart iRacing to see the corner list in VR" while VR is on. The exe can also be newer than the layer with a mapping of the full size; it can't see that, so `CLAUDE.md` says that a new layer needs a restart of iRacing.
- `vrQuadRoom()` already limits the quads. Stacks come first there too, because they have the lower slots.

**Implementation steps**: tests in the new suite `vrslots-eight`; `VrShared.h`; exe; layer; then the list on top.

**Feedback loop**: **Playground** the unit tests with a real mapping of 4096 and of 8192 bytes under a name of their own. **Experiment**: new exe with old mapping, new layer code with old mapping, all eight slots in use, slot 7 with only four mapped. **Check command**: `tests/sim-pc.sh unit`

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | `suite vrslots-eight: ok`: eight slots, offsets of the first four unchanged, fallback, stacks in 0 to 3 and others in 4 to 7. List rows in `corner-display` |
| `tests/smoke.ps1`, case `corners` | A config without the settings shows no list; the switch, "Hide panels" and the monitor switch; times of a full lap and of a corner repeated with a reset; number of rows after a rule changed; moved, resized and restarted; with four stacks the list has a slot of its own |

The case `corners` may take at most 15 s in all after this phase. To compare times, read what the list shows from the log or from the state (add the rows to the state only if a test or the page needs them), and check by pixels only that it is drawn and colored.

### Manual testing (John, after the last phase)

- [ ] New layer installed, iRacing restarted: four stacks and the list show in the headset
- [ ] App updated while iRacing still runs with the old layer: all stacks still show

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Exe | Mapping too small | iRacing holds the old one open | No VR at all | Fallback to 4096 |
| Layer | Reads beyond the mapping | Old exe | iRacing crashes | Count of mapped slots, tested |
| Layer | More work in iRacing's frame | Seven quads | Frame time | The 1 ms limit for all slots together stays |
| List | Rows of the wrong reference | Reference changes while drawing | Wrong numbers | One thread; read the board once per update |
| List | Shows for everybody after an update | Default on | Annoys teammates | Off unless switched on, tested |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite vrslots-eight: ok'
tests/sim-pc.sh smoke corners toggles window settings move stacks vrlayer vrstacks zoom layouts
```
