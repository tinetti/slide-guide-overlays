# Implementation Spec: Reference Side - Phase 2: The strip

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

A new graph `referenceSide` ("Reference Side"), only for `me`, that is a strip at the top of a panel. Unlike all others it has no history: it draws `side_now()` (phase 1). It follows the corner delta wherever that is a special case. With both in a panel, Reference Side is above the corner delta. The curves get the rest.

## Rules for every phase

- Work only in the worktree `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-reference-side`, never in the main checkout, on the branch `ideation/reference-side`. Read `CLAUDE.md` first; it explains the terms used here.
- Tests first: each new test must fail before the code is written.
- Line numbers are from commit `e687db7`. Find the function by name if they moved.
- New source files go in `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Update `CLAUDE.md` in the same commit, short and in its style. No abstractions for one use, few comments. John asked for the least code complexity.
- `tests/sim-pc.sh` waits for other runs by itself. Never stop a program on the Sim PC that you did not start. If iRacing or the app runs there, the smoke tests refuse to start: report that, do not work around it.
- Never copy, commit or print the contents of John's recordings. Never change or delete them.
- In smoke tests never sleep for driving time: use `Skip-Time` and `Wait-Skipping`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Estimate the position from heading, speed and LapDistPct**: rejected: Read latitude and longitude. iRacing writes them only to .ibt files
- **Store the heading in laps**: rejected: Work it out from the yaw rate in existing laps. In the prototype this was off by up to 3 m typically, with the wrong side up to 43% of the time
- **Continue the path over the line without a correction**: rejected: Treat the reference's start and end as the same spot. They are up to 3 m apart sideways; the prototype had the wrong side in 12% of a Monza case until this was fixed
- **Bar colored by closing in or moving away, with chevrons from the middle (C6c)**: rejected: Lit halves, a small car, leaning lines and arrows, two rows, solid arrows, marks at the bar's end. John's choice from the mockups
- **Chevrons up to 100% of half the panel, at 12 degrees**: rejected: 45% or 80% at 6 degrees. John's choice
- **Chevrons show John's heading**: rejected: The reference's heading. They point into the bar while he closes in and away from it while he moves away
- **Inside the panel at the top**: rejected: Outside, above the panel. Outside it would cover the panel above, and windows and the VR image would have to grow
- **An own size slider**: rejected: Sharing the corner delta's, or a fixed size. John's choice
- **At least 95% correct side**: rejected: 99%. John's choice; stricter would hide the bar more often
- **Old best and saved laps stay; an old optimum starts again from new clean laps**: rejected: Keep optimums that are partly without a path, or keep a second set of laps. John asked for the least code complexity. Critic: the plan had promised that a new lap or import is enough, which isn't true for best laps and optimums
- **Everything is one tier**: rejected: MVP and Full. John chose all presets, and the checks need them; critic: an MVP couldn't have been accepted on its own
- **Accuracy is also measured with a reference sent through packets**: rejected: Only .ibt recordings. Critic: teammates' laps arrive at 20 samples a second with losses. The prototype still had the right side 100% of the time with 15% lost

## Feedback Strategy

**Inner-loop command**: `bun test tests/panel-rules.test.js` for the page's rules, `tests/sim-pc.sh unit` for the rest

**Playground**: unit tests for geometry and colors, `ui/panel.html` in a normal browser for the preview, the smoke case `side` for the overlay.

**Why this approach**: what is drawn is a pure function of a `Side` and the strip's size.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `SideDisplay.h` | Pure: bar, color, chevrons, height and limits of the setting |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Rows.h` | `GRAPHS` entry, `validMetric()` as for `cornerDelta`, comment of `graphValues()` |
| `OverlaySlipAngleFrontRear.h` | Drawing, note in the title, `readSideSize()` / `writeSideSize()`, sample for Move & resize |
| `PanelMessages.h/.cpp` | Command `sideSize`, state `sideSize`, as `cornerSize` |
| `main.cpp` | State and command, as `cornerSize` (lines 586 and 1069) |
| `ui/panel.html` | `GRAPHS`, `validMetric`, `LINES`, `drawPlot()`, the slider in Settings, every list of ids that has `cornerSize` |
| `testdata/metric_drops.json` | Cases for `referenceSide`, as those for `cornerDelta`: `me` is `Done`, `reference` and `mate1` are `Invalid` |
| `tests/telemetry_tests.cpp` | Suite `side-strip` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `side`; the list of graphs in the case `graphs` (line 3578) |
| `CLAUDE.md`, `README.md` | The metric, its setting and what it needs |

## Implementation Details

### Look (John's mockup C6c)

All in the strip's own coordinates, `w` wide and `h` high, on `#1b1f26`. Half = `w / 2`.

- **Middle mark**: 2 px, `#8b939e`.
- **Bar**: from the middle toward the reference. Length `min( |offset| / 3 m, 1 ) * 0.7 * half`: 70% of the half is a full bar, as in the mockup. Nothing under 0.2 m. Only if the position is known.
- **Bar's color**: orange `#ffa033` up to 0.4 degrees of heading difference, from there to 2 degrees mixed evenly toward green `#22e04a` if the user points toward the reference's side, or red `#ff3030` if away from it.
- **Chevrons**: white with a dark outline, from the middle toward the side the user points to compared with the reference, so into a green bar and away from a red one. Under 0.4 degrees a white upright line (4 px with a dark edge) instead. Length `0.8 h + min( |heading| / 12, 1 ) * ( half - 0.8 h )`, one chevron per `0.62 h`, at least one. The last one may not leave the strip.
- Chevrons show without a known position. Without a reference heading the strip is only the background and the middle mark, dimmed.
- Height: `cornerStripHeight( rowHeight, percent )`. Setting `General.reference_side_size`, 100 to 300, whole percents, default 150 (the height of the mockups). Not part of a layout. Both strips together never leave less than what `graphH` keeps today.

### Title notes

`"no reference lap"` without one; `"save or import a newer lap"` when the lap has no path (for a teammate's lap `"needs the new version"`); `"finding the position"` while the position isn't known but the lap has a path, on the track only. As short as `cornerNote()`.

### Move & resize without driving

A made-up `Side` that moves slowly from side to side, by `clock_sec()`, as `sampleRowData()` does.

### Page

`drawPlot()` draws a still example: a green bar to the right and chevrons on it, height as `FRONT_STRIP * sideSize / 100`, above the corner delta. Slider "Size of the reference side, %" right after the one for the corner delta, 100 to 300.

**Feedback loop**:
- **Playground**: suite `side-strip`.
- **Experiment**: offsets 0, 0.2, 1.5, 3 and 10 m on both sides; heading 0, 0.4, 2, 12 and 40 degrees both ways; narrow and wide strips; 100, 150 and 300%; the same function with the sizes of the window and of VR.
- **Check command**: `tests/sim-pc.sh unit`

### Smoke case `side`

`FakeSim` has no heading today, and its speed doesn't match its `LapDistPct` (`tests/smoke.ps1`, class `FakeSim`, `AddVar`). Add `YawNorth` for every case, and a plan `SidePlan`: a circle driven to the left, 10 s per lap. At pct `p` and `d` meters left of the middle line of radius 100 m: course `2 pi p` (counterclockwise), `VelocityX = 2 pi ( 100 - d ) / 10`, `VelocityY = 0`, `YawNorth = pi/2 - course` (plus a chosen heading difference, with `VelocityX/Y` turned so that the course stays right). A change of `d` must be driven, over at least 2 s, never a jump. A reset goes back to a spot that was driven, with the same heading and speed. `RowSize` and the offsets have to grow; check that all other cases still pass.

Read the pixels with new helpers in the style of `CornerStrip()`. Assertions, each starting with these words: `side left:`, `side right:`, `side color:` (green and red), `side heading:` (chevrons both ways), `side unknown:` (chevrons but no bar right after the start), `side reset:`, `side noheading:` (an `SGL3` lap: gray, and the note in the title or log), `side size:` (300% saved and drawn), `side preview:`. `side team:` comes in phase 3.

Budget: 20 s. A full run takes about 267 s of the 300 s limit. Measure `tests/sim-pc.sh smoke all` at the end of this phase. If it is over 290 s, first make this case shorter, then report it.

## Failure Modes

| Component | Failure | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Strip | Flickers between colors | Heading difference near 0 | Distracts | Even mix of the colors |
| Strip | Chevrons outside the strip | Narrow panel | Drawn over the border | Length limited, clipped by the panel's layer |
| Panel | No height for curves | Low row, both strips at 300% | Curves vanish | `graphH` minimum as today |
| Rules | Page and app differ | Only one `dropMetric()` changed | Drop jumps back | Shared cases in `metric_drops.json` |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit    # suite side-strip: ok
tests/sim-pc.sh smoke side graphs corners menu
tests/sim-pc.sh smoke all
```
