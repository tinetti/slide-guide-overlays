# Implementation Spec: Corner Practice - Phase 4: Corner marker

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Two overlays of one class, `OverlayCornerMarker`, for the left and the right side of the screen. The pure part, `MarkerTimer` in `CornerDisplay.h`, gets the car's position each frame and says which number shows now. Flashes start at positions, not at times: where the reference was two intervals, one interval and no time before its lift. The third flash is then at the right spot whatever the user's speed.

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

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests (`tests/telemetry_tests.cpp`) for pure code, the smoke case `corners` for what is drawn, and `ui/panel.html` in a normal browser (sample state) for the page.

**Why this approach**: when a flash comes is pure and exact in the unit tests; the app only has to show it.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `OverlayCornerMarker.h` | One side of the marker |

### Modified Files

| File Path | Changes |
| --- | --- |
| `CornerDisplay.h` | Flash positions and `MarkerTimer` |
| `Corners.h`, `Corners.cpp` | The reference's times that the positions need |
| `Overlay.h`, `Overlay.cpp` | Windows that let clicks through |
| `main.cpp` | Creating both, commands, state |
| `PanelMessages.h`, `PanelMessages.cpp` | `toggle` for `CornerMarker`, `cornerMarkerAt`, `cornerFlash` |
| `ui/panel.html` | Three controls in the group "Corners" |
| `iron.vcxproj`, `iron.vcxproj.filters` | New file |
| `tests/telemetry_tests.cpp` | Suite `corner-display` |
| `tests/smoke.ps1` | Case `corners` |
| `CLAUDE.md` | The marker and its settings |

## Implementation Details

### 1. When it flashes

```cpp
struct Flash { int bin; int corner; int count; };       // count: 1 to 3
std::vector<Flash> cornerFlashes( const std::vector<Corner>& corners, const std::vector<double>& refTimes, double interval, bool atBrake );

class MarkerTimer
{
public:
    // Returns the corner whose number shows now, or -1. `t`: clock_sec()
    int update( const std::vector<Flash>& flashes, float pct, double t );
};
```

- The target is the reference's lift or, with `atBrake`, its brake point; without a brake point the lift.
- Times come from the reference by position, estimated with `binTimes()` if the lap has none: the marker then still works. Positions wrap at the line with the lap's time.
- A flash that would come at or before the third flash of the corner before is left out. The third one never is.
- A flash starts when the car drives past its position, by the same rule for driving on as in phase 1. A jump past it shows nothing and ends a flash that shows.
- It shows for half the interval, at most 0.12 s, but for at least two updates. If the next one starts earlier, it takes over.
- Nothing on pit road.

**Feedback loop**: **Playground** suite `corner-display`. **Experiment**: interval 100, 250 and 2000 ms; two corners 0.3 s apart; a corner right after the line; faster and slower than the reference; a jump past and into; 30 Hz. **Check command**: `tests/sim-pc.sh unit`

### 2. What it shows

- The number of the corner as large as fits, white with the dark outline of the titles (`drawOutline()`), no background. On the side the corner turns to it has the window's full size, on the other 55% of it, centered. With `turn` 0 both have 75%.
- Sections `CornerMarkerLeft` and `CornerMarkerRight` hold the places. One switch for both: `enabled` in the section `CornerMarker`, false by default. "Hide panels", the monitor and VR switches and `opacity` apply as for the list.
- Default place: 220 x 220 px at the left and right edge of the main screen, in the middle of its height. VR: 0.15 m wide, 0.45 m to the left and right, straight ahead.
- In Move & resize without driving both show a 1, the left one large.
- Between flashes the window is empty and must not take the mouse. Outside of Move & resize it lets clicks through (`WS_EX_TRANSPARENT` with `WS_EX_LAYERED`), through a virtual function in `Overlay` that is false for the others. Check that it still draws with `WS_EX_NOREDIRECTIONBITMAP`.
- VR slots: two of 4 to 7. Selection for the VR keys as for the list.

### 3. Settings

| Command | Key in `General` | Values |
| --- | --- | --- |
| `{"cmd":"cornerMarkerAt","at":"lift"}` | `corner_marker_at` | `lift` (default), `brake` |
| `{"cmd":"cornerFlash","value":250}` | `corner_flash_ms` | 100 to 2000, default 250 |

In the group "Corners": "Corner marker" (switch), "Last flash at" ("Lift" or "Brake point"), "Time between flashes, ms".

### 4. Full smoke run

When everything is final, run all cases once and save the output. The contract's check reads this file, and any later change to code or tests makes it invalid, so do it last, after the review's fixes. `x64/` is ignored by git. Commit nothing from it.

```bash
mkdir -p x64
hash=$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16)
tests/sim-pc.sh smoke all > "x64/smoke-full-$hash.txt" 2>&1
```

If it is over 300 s, make the case `corners` faster. Don't raise the limit or remove checks from other cases; report it if that isn't enough.

## Testing Requirements

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Suite `corner-display`: positions and timer, with the experiments above; commands |
| `tests/smoke.ps1`, case `corners` | Off by default; three flashes with the right number for a left and a right corner; larger on the turn's side; at the lift and at the brake point; clicks go through; with four stacks the list and both sides have a slot of their own |

A `dev` build logs each flash, `marker: corner 2, flash 3 at 41.2%`, so that the smoke test can count them while time is skipped. A versioned build doesn't. For the sizes set the interval to 2000 ms and compare pixels in real time. The case may take at most 25 s in all.

### Manual testing (John)

- [ ] The flashes are noticed without looking away from the road, on the monitor and in the headset
- [ ] Four stacks, the list and both sides show in the headset, with the new layer and iRacing restarted

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| `MarkerTimer` | Flash missed | Several bins in one update | Two flashes instead of three | Compare the range driven since the last update, across the line too |
| `MarkerTimer` | Flash repeated | Position goes back slightly | Extra flash | Only while driving forward |
| Window | Blocks the mouse | Empty window over other programs | Clicks lost | Lets clicks through, tested |
| Marker | Stays on | Leaving the car during a flash | A number stays | Ends by the clock, and the overlay is disabled when not driving |
| 30 Hz mode | Flash too short to be drawn | `performance_mode_30hz` | Missed | At least two updates |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite corner-display: ok'
bun test tests/panel-rules.test.js
tests/sim-pc.sh smoke corners toggles settings move vrstacks
# last: the full run of section 4
```
