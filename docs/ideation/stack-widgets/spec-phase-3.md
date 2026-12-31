# Implementation Spec: Stack Widgets - Phase 3: Reference Side and corner time

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

Both are new parts on what phase 2 built. Reference Side moves: its drawing (bar and chevrons, `SideDisplay.h`) stays as it is, only its place changes from a strip inside a panel to a live widget. Corner time is new and small. A ninth VR slot lets all five live widgets float at once.

This phase ends with the full smoke run that the contract's checks read.

## Corrections after Reference Side (checked at 1c672ad)

These win over the rest of this spec.

- The size of Reference Side is 150 by default, also when the setting is missing. Read it with `readSideSize()`, and test missing, 100, 150 and 300. A height of 24 is what 150% looks like today: the height at 100% is 16 for a row of 120, so don't multiply 24 by the size.
- `limitTopStrips()` and `DEFAULT_SIDE_SIZE` are in `SideDisplay.h`, which changes too, like the suite `side-strip`.
- The steps `size` and `preview` of the case `side` test the slider and the plot, which go. Drop them; the others keep their names. The log line `reference side: ...` stays, because the case waits for it.
- The full smoke run took 292 s before this project, not 284 s.
- #76 changed what Reference Side shows: no bar, but chevrons or a dash on the side where the car is (`sidePlace()`, `sideChevrons()`). Where this spec says bar, it means those. Without a known position they are in the middle and still count, so that reason must not replace them.

## First: what the review of phase 2 found

Do these before the widgets, the tests first.

1. **Panels jump** when a widget comes or goes while no item is in the anchor row (`insertItem()` and `eraseItem()` in `Layout.cpp`): `top` changes by a row, although a widget has a height of its own. Example: with `top` 1 and only panel 2 left, the corner list placed above it moves panel 2 down by 140 (rows of 120, list of 260), also in VR. The item next to which something is added or removed must stay put on screen and in VR, for example by first making a neighbor the anchor (`keepInPlace()`). Unit tests: `top` 1, and `top` equal to minus the number of items; place a widget above and below each panel, remove it again, and compare `itemSpots()` of the panel beside it.
2. **Slots when a stack changes its kind** have no live test: with a second stack present, remove the only panel beside a widget, and its slot becomes the widget's; place a panel on it, and it gets one from 0 to 3 again. Add this to `vrstacks` or `widgets`.
3. In the first run of `widgets` in phase 2, a click on a panel's button opened no menu. It never came back in about 15 runs, and the cause is unknown. If it happens again, copy the whole output of that run and the app's log from it, if there is one, to a file in `x64/` before anything else runs there. Report it in the summary with the file's name, even if a later run passes, and look for the cause.

Don't install or register the changed VR layer. Don't push, open a pull request or release.

**The smoke limit** is 360 s, John's decision of 2026-12-30, which wins over what is said below about 300 s. Don't raise it further, don't set `SMOKE_LIMIT` for a full run, and don't remove checks from other cases to save time, except where this spec moves them. Phases 1 and 2 took 291 s. If a full run is over the limit, say so in the summary with the time of each case. That is not a pass.

**Runs on the Sim PC** take turns through the lock in `tests/sim-pc.sh`, so a run can wait a long time before it starts. Start each one in the background and wait for it to end; a foreground command is stopped after 10 minutes at most. Waiting isn't a failure. Never go around the lock, never stop another run, and leave `C:\Users\john\slide-guide-check` and `slide-guide-v2` alone. Use the PC only through `tests/sim-pc.sh`, and install nothing there. If a smoke run refuses to start because iRacing or an app is running, don't close it: report that as the reason for the failure. Another project's VR layer (`C:\Program Files\Slide Guide\vr-layer`) can be registered there. Leave it, but consider it if a VR case fails unexpectedly.

## Rules for every phase

- Work on branch `ideation/stack-widgets` in its worktree. Nothing is released until all three phases are done.
- Pure code goes in headers without `Overlay` or config, with unit tests written first (they must fail before the change).
- New source files go into `iron.vcxproj`, `iron.vcxproj.filters` and, if tested, `tests/telemetry-tests.vcxproj`.
- Print the exact lines that the contract checks: `suite <name>: ok` and `ok: widgets <step>: ...`.
- Update `CLAUDE.md` and `README.md` in the phase that makes them wrong. Simple words, no marketing.
- Line numbers below are of `main` at 11ce40a. Look again before you edit.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Scrolling strips always belong to a panel; live widgets look the same everywhere** — rejected: A strip when attached and a value when floating, or strips or values everywhere. John's choice. A strip only makes sense lined up with curves
- **Strips are only outside the panel; old layouts are converted, corner delta above and gear below** — rejected: Inside and outside as a choice, or inside at the top or bottom. John's choice; one way to do it, and the curves get their height back
- **The stack gets taller by its strips and widgets** — rejected: Same height with lower graphs. John's choice
- **A stack is a list of panels and live widgets that share an abstraction** — rejected: Widgets as windows that stick to a panel's edge, only at a stack's outer edges. John's idea; then Undo, Export, zoom and VR work without code of their own
- **A floating live widget is a stack with one item** — rejected: Windows with their own sections in the config, as now. Follows from John's model and removes the second way to place things
- **Vertical only** — rejected: Sticking to the sides as well. John's choice; sides make the geometry much more complex
- **Placed in the window and the menu** — rejected: Snapping to an edge while dragging. John's choice
- **Live widgets belong to the layout** — rejected: One place for all layouts. John's choice. The current list and marker are copied into every saved layout
- **A live widget keeps its own size in a stack, centered; only the zoom applies there. It is resized while it floats** — rejected: Taking the panel's width, or a size setting for each. John chose its own size. Resizing while floating needs no new setting
- **Start after Reference Side is merged** — rejected: Stopping that project after phase 1. John's choice; he can use it sooner
- **Whether a live widget is on is whether it is in the layout; the switches in Settings go** — rejected: Keeping the switches next to the layout. Two switches for one thing would contradict each other. A removed widget comes back at its default place, or with Undo
- **The form of layout files goes up to 2** — rejected: Keeping 1. An older version would import the panels and leave out strips and widgets without a word
- **At most 4 stacks with panels, plus one for each floating live widget. Stacks with panels use VR slots 0 to 3; one with only live widgets uses the fixed slot of its first widget by slot number. Dropping a panel on a floating widget is refused while there are 4 stacks with panels. If a stack's last panel goes, its widgets stay** — rejected: One limit of 4 for all stacks. Critic (blocker): with 4 stacks, the list and both markers, the conversion would have lost widgets
- **No release until all phases are done. One conversion, from what is on main after Reference Side; layout form 2 means only the final form** — rejected: Releases between the phases, each with its own conversion. Critic: that would be three migrations through forms nobody needs
- **Reference Side stays as it is, inside the panel at the top, until phase 3** — rejected: Moving it outside as a strip in phase 1 first. Critic: that work would be thrown away in phase 3
- **The bell rings and flashes are logged once for the layout, whichever marker is in it** — rejected: Only the left marker rings, as now. Critic: with only the right marker, the bell would be silent
- **Clicks go through a corner marker only in a stack without panels** — rejected: Letting clicks through in every stack. Critic: this works per window, and panels need clicks for their menu
- **The new smoke case gets at most 20 s, with time saved by moving the list and marker steps out of the case corners** — rejected: Raising the limit of 300 s. Critic: a full run took up to 284 s, before Reference Side added a case
- **Corner time stays in the first release** — rejected: Leaving it for later, which would also save the ninth VR slot. John's choice; critic: it needed a reason of its own, which the problem now states

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests, then the smoke cases `side` and `widgets`.

**Why this approach**: what is drawn is decided by pure code; the smoke cases read it from the screen.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `ReferenceSidePart.h` | Reference Side as a live widget |
| `CornerTimePart.h` | Corner time |

### Modified Files

| File Path | Changes |
| --- | --- |
| `Layout.h/.cpp` | Two kinds of widget; the reader turns the metric `referenceSide` into the widget |
| `Rows.h`, `testdata/metric_drops.json` | `referenceSide` is no longer a metric; its cases become `Invalid` or go |
| `GraphPart.h` | Without the strip at the top, `limitTopStrips()` and what is left of the shift below it |
| `CornerDisplay.h` | What corner time shows |
| `VrShared.h`, `VrPublisher.cpp`, `xr_layer/layer.cpp` | Nine slots |
| `PanelMessages.h/.cpp`, `main.cpp`, `ui/panel.html` | Without the size setting of Reference Side; both widgets in palette, menu and state |
| `tests/*`, `iron.vcxproj*`, `CLAUDE.md`, `README.md` | As in the rules |

## Implementation Details

### Reference Side

- `referenceSide`: 512 x 24 at 100%, 0.4 m wide in VR, floating at the top center of the main screen.
- **Reader**: the first `referenceSide` found in a layout's panels, in front or back, becomes a widget directly above that panel, with the width of the row and the height the strip had at 100%. Others in the same layout are left out. If the panel has nothing else, the widget takes its place. If the layout then has no panel, `orStartLayout()` adds one.
- **Size**: a one-time step next to the one of phase 2. If the size setting of Reference Side isn't 100, multiply the height of the widget in all layouts by it, set it to 100 and save. Then the setting, its command and its slider go.
- The reasons that were in the panel's title (no reference, a lap without heading, position not known yet) show in the widget itself, small and in the middle, instead of the bar.
- Without a border and with the solid background of the panels, so that it looks the same everywhere.

### Corner time

- `cornerTime`: 200 x 56 at 100%, 0.12 m wide in VR, floating below the middle of the main screen.
- It shows the pass in progress: the corner's number and its live difference, for example `5  +0.21`, from `corners_board()`: `pass()`, `cornerOf()` and `delta()`. A corner includes the straight after it, so the result of a corner can be read there until the next one starts.
- Background `cornerColor()`, text `cornerTextColor()` and `cornerDeltaText()`, as in the corner delta. One size for all numbers, by the room for `88 +8.88`, so nothing jumps.
- Without a difference only the number, on dark gray. Without a corner, reference or times: the reason of `cornerNote()`, small. In Move & resize without driving: corner 1 with `-0.12`.

```cpp
struct CornerTimeView { std::string corner, delta, note; unsigned color, textColor; };
CornerTimeView cornerTimeView( const CornerBoard& board, bool hasReference );
```

### Nine slots

- `VR_SLOT_REFERENCE_SIDE` 7, `VR_SLOT_CORNER_TIME` 8, `VR_SHARED_SLOTS` 9, `VR_SHARED_MAPPING_SIZE` 12288 (whole pages). `vrMap()` tries 12288, 8192, then 4096. The distance between slots and `VR_SHARED_VERSION` stay.
- An older layer holds a mapping of 8192 bytes until iRacing restarts: then only corner time has no slot, and the window says "Restart iRacing to see the corner time in VR".
- An older layer that opens the new mapping shows the slots it knows. The app can't see that. `README.md` says to restart iRacing after this update.
- Check every place in the layer that has an array or a loop over the slots. The limits per frame stay (1 ms for all).

### The last step

1. Finish the case `widgets`: `contents` for all five, `restart` with a mapping of 8192 bytes made by the test (as in `corners`, `tests/smoke.ps1:4291`).
2. Change the case `side` to the widget. Its steps keep their names.
3. Add a widget to the layout that `layoutfile` exports and imports.
4. Run every case and save the output under the hash that the contract's check calculates:

```bash
f="x64/smoke-full-$(git ls-files -coz --exclude-standard -- . ':!docs' ':!*.md' | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16).txt"
mkdir -p x64 && tests/sim-pc.sh smoke all | tee "$f"
```

If the total is over 360 s, report it. Don't raise the limit and don't drop checks.

## Testing Requirements

| Suite | Coverage |
| --- | --- |
| `vrslots-nine` | Nine slots within the mapping; mappings of 12288, 8192 and 4096 bytes; each widget has a slot of its own; offsets of older builds. Replaces the parts of `vrslots-eight` that say there are 8 |
| `widget-convert` | `referenceSide` in front, behind, in two panels, alone in a panel, alone in the layout; the size 100 and 300 |
| `stack-items` | All five widgets floating next to 4 stacks |
| `corner-display` | `cornerTimeView()`: faster, slower, equal, no times, no reference, corner 10 and up |

### Manual Testing

- [ ] John drives a few laps on the monitor and in VR, with strips above and below, one widget between panels and one floating (the contract's judgment)
- [ ] After the update, with iRacing still running from before: the message shows; after a restart all widgets show in VR

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Slots | Writing past an older mapping | The app was updated while iRacing runs | Crash | `vrMappedSlots()` and `hasSlot()`; suite `vrslots-nine` |
| Layer | Too many quads | 9 stacks showing and a low limit of the runtime | The last widgets are missing in VR | Accepted: stacks go first (`vrQuadRoom()`) |
| Reference Side | Shown twice, or lost | Old layouts with it in several panels | Confusing | The first one counts; a test |
| Size step | Applied twice | The app ends before saving | Too high | Setting and layouts are saved together |
| Corner time | Flickers between numbers | Active Reset | Short distraction | Accepted: it is a new pass |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke widgets side corners layoutfile vrstacks
tests/sim-pc.sh smoke all
node /Users/tinetti/.claude/plugins/cache/nicknisi/ideation/0.26.1/scripts/verify.mjs docs/ideation/stack-widgets/contract-data.json
```
