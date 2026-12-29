# Implementation Spec: Layout auto-save - Phase 2 (Auto-save, Undo and the bar)

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

`Layout.stacks` stays the panels in use, and `Layout.saved` the named copies. New is one pure function, `keepChange()`, that copies the panels in use into the open layout when they differ, and remembers what was there before as an undo step. `main.cpp` calls it right after everything that can change the panels. Because it compares with the open copy, it doesn't matter who made the change, and a call without a change does nothing.

Everything that existed for unsaved changes goes: the commands `saveLayout` and `resetLayout`, `"unsaved"` in the commands, the refusal in `changeLayouts()`, the state `unsaved`, and on the page the dot, the Save/Discard question and `leaving`. Undo takes the place of Reset, but applies through `handleConfigChange()`, not `openPanels()`, so windows, curves and the selected stack stay.

`config.json` and `.sglayout` files keep their form. Undo steps are never saved.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Every change is saved in the open layout by itself** — rejected: changes kept only by Save, with a dot and Reset. John's request; it replaces his earlier choice in panel-layouts.
- **Undo one step at a time** — rejected: undoing everything since the layout was opened, or no undo. John's choice; one mistake shouldn't cost the good changes.
- **Export and Import on the bar, the rest in the "⋯" menu** — rejected: everything on the bar, or everything in the menu. John's choice.
- **Layout.stacks stays beside the saved copy in config.json** — rejected: keeping the panels only in the saved layout. Everything reads the panels there, and an older version can still read the file.
- **Changes are kept right after each command, and always before another layout is opened** — rejected: once in each pass of the main loop. A change and a switch can arrive in one pass, and the change would be lost.
- **Undo keeps the windows, their curves and the selected stack** — rejected: making all windows new, as Reset does. After Undo the VR keys would move the first stack instead of the one being placed.
- **The full smoke run is checked from its saved output** — rejected: starting the full run as the check. A check is stopped after 120 s, and the full run takes about 267 s.
- **Sharing by file only** — rejected: keeping Share with teammates. Done in phase 1.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the suite `autosave` in `tests/telemetry_tests.cpp`; for the page `ui/panel.html` in a normal browser; then the smoke case `layouts`.

**Why this approach**: the rules are pure code, so the unit tests cover all of them; only the wiring needs the real window.

## File Changes

### New Files

None. The code belongs in `Layouts.h/.cpp`.

### Modified Files

| File Path | Changes |
| --- | --- |
| `Layouts.h`, `Layouts.cpp` | `LayoutUndo`, `keepChange()`, `undoChange()`, `settleLayouts()`; `layoutsFromJson()` says whether the open id was found; the comments that speak of unsaved changes |
| `main.cpp` | `loadLayouts()`, `changeLayouts()`, `keepLayout()` and its calls, `canUndo` in the state |
| `Overlay.h`, `Overlay.cpp` | `applySavedPos()` returns whether the user had placed the window |
| `PanelMessages.h`, `PanelMessages.cpp` | Remove `SaveLayout`, `ResetLayout`, `PanelCommand::unsaved`, `PanelState::unsaved`; add `UndoLayout` and `canUndo` |
| `ui/panel.html` | The bar; remove the dot, the question about changes and `leaving`; the sample state |
| `tests/telemetry_tests.cpp` | The suite `autosave`; the command tests |
| `tests/smoke.ps1` | `Test-Layouts`, `Test-LayoutFile`, `Test-Zoom`, `Get-Bar` |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | How layouts are kept, Undo, the buttons |

### Deleted Files

None.

## Implementation Details

### Keeping changes and undo

**Pattern to follow**: `saveLayout()` and `hasUnsaved()` in `Layouts.cpp`

```cpp
static const size_t MAX_UNDO = 50;
static const double KEYS_APART = 1;     // seconds. Key presses closer together are one step.

// What the open layout was before each change since it was opened, the latest last. In memory only.
struct LayoutUndo
{
    std::vector<std::vector<Stack>> steps;
    double                          lastKey = -1e9;     // when the latest step got its last key press; long ago for other changes
};

// Puts the panels in use into the open layout if they differ, and what it had before into `undo`. keys: moved with the VR
// keys. False if there was nothing to keep.
bool keepChange( Layouts& l, const Layout& inUse, LayoutUndo& undo, bool keys, double now );

// Takes back the latest change, in the open layout and in the panels in use. Leaves the teammates alone. False without steps.
bool undoChange( Layouts& l, Layout& inUse, LayoutUndo& undo );
```

**Key decisions**:

- Compare with `hasUnsaved()`: it compares the text that would be in the file, so a rounded number is no change.
- With `keys` and `now - lastKey < KEYS_APART`, the change goes into the latest step: save, but add none. If the panels are then what that step holds (moved there and back), remove the step.
- A change without `keys` sets `lastKey` to long ago, so the next key press makes a step of its own. So does `undoChange()`.
- At `MAX_UNDO` the oldest step goes.
- Empty stacks in use are never kept (`saveLayout()` already refuses them).
- `now` is real time in seconds, not `clock_sec()`: it is about the user's fingers, not about driving. Pass it in, so the tests need no waiting.

**Implementation steps**:

1. Write the suite `autosave` (see Testing Requirements) and see it fail.
2. Implement both functions.

**Feedback loop**:

- **Playground**: the suite `autosave`
- **Experiment**: 0, 1, 50 and 51 changes; key presses 0.5, 0.99 and 1.0 s apart; a key burst that ends where it began; a drag between two bursts
- **Check command**: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep 'suite autosave: ok'`

### Loading settings

**Pattern to follow**: `ensureLayouts()` in `Layouts.cpp`

```cpp
// After reading the settings: makes the open layout and the panels in use the same, without losing either.
// openFound: whether Layout.open was the id of a layout that could be read. inUse: empty if there were no usable panels.
void settleLayouts( Layouts& l, bool openFound, Layout& inUse );
```

| Layouts | Open one found | Panels in use | Result |
| --- | --- | --- | --- |
| none | - | usable or not | "My layout" with the panels in use, or with the start layout |
| some | yes | usable | The panels in use win: `saveLayout()` |
| some | yes or no | not usable | The panels of the open layout (the first one if it wasn't found) |
| some | no | usable, the same as a saved one | Open that one |
| some | no | usable, others | Add them as "My layout" (with a number if taken) and open it. With 20 layouts already: open the first, and log that the panels in use were left out |

**Key decisions**:

- The rule applies at every load, not only after the update: nothing marks a first start. It also covers a crash between a drag, which saves the file by itself, and `keepLayout()`.
- `loadLayouts()` must read the panels with `layoutFromJson()` itself: `readLayout()` replaces unusable ones with the start layout, which would then overwrite a good layout.
- It still doesn't save the file. It writes the panels in use with `writeLayout()` only if they changed.
- It empties the undo steps, also for the test command `loadSettings`.
- A stack that can't be read inside otherwise usable panels is left out, as today, and the rest wins. Accepted.

**Feedback loop**:

- **Playground**: the suite `autosave`, with JSON text as input
- **Experiment**: one test for each row of the table; check the other layouts' JSON is unchanged each time
- **Check command**: `tests/sim-pc.sh unit`

### The main loop

**Overview**: `static LayoutUndo g_undo;` beside `g_layouts`, and

```cpp
// Puts what the user changed into the open layout. In memory only: callers save.
static bool keepLayout( bool keys = false );    // keepChange() and, if it did something, setLayouts()
```

**Implementation steps**:

1. Call `keepLayout()`:
   - after `applySavedPos()` returned true for any overlay (`main.cpp:829`), then `g_cfg.save()`. The main loop doesn't run during a drag, so a whole drag is one step. The window procedure must not call it: it runs inside the drag.
   - after a successful `changeLayout()`, before `g_cfg.save()`
   - with `keys` after a nudge that changed something (`main.cpp:1092`). No save there: as today, the file is written when the mode or the app ends (`keysUnsaved`)
   - at the start of `changeLayouts()`, in place of the refusal, so nothing is lost whatever came before
2. `changeLayouts()`: remove `SaveLayout`, `ResetLayout` and `unsaved`. Add `UndoLayout`, which calls `undoChange()`. Empty `g_undo` when another layout is opened (Open, New, Duplicate, Delete of the open one), not for Rename or Delete of another one. Clicking the open layout again must not empty it: the page doesn't send that, but treat `openLayout` with the open id as no change.
3. After `UndoLayout`: `writeLayout()`, `g_cfg.save()`, `keysUnsaved = false`, then `handleConfigChange()`, never `openPanels()`. If the selected stack is gone, `syncStacks()` and `selectStack()` already choose another; check that a stack that comes back can be selected.
4. `readLayout()` right before `writeLayout()` for the undo, so the current teammates are kept.
5. `buildPanelState()`: `canUndo = !g_undo.steps.empty()`.
6. Import (`addPortableLayout()`) neither opens a layout nor touches the steps.

**Feedback loop**:

- **Playground**: the smoke case `layouts`
- **Experiment**: change by page, drag and VR key; each followed by Undo; and a change with a switch in the same script call
- **Check command**: `tests/sim-pc.sh smoke layouts`

### Commands and state

`{"cmd":"undoLayout"}` without other fields. `saveLayout` and `resetLayout` become unknown and are refused. `"unsaved"` in a command is no longer read. State: `"canUndo":true` in place of `"unsaved"`. Update the comments in `PanelMessages.h`.

### The page

**Pattern to follow**: the bar and menu that are there (`ui/panel.html:246-275`)

**Overview**: the bar has the layouts, "Undo" (`undoLayout`, disabled without steps, title "Undo the last change to this layout"), "Export" (`exportLayout`), "Import" (`importLayout`) and "⋯" with New, Duplicate, Rename and Delete.

**Key decisions**:

- Keep the ids `exportLayout` and `importLayout`. Remove the line and both items from the menu.
- `ask` is only for Delete: `{ layout }`. Remove `askDiscard`, `leaving`, `askAfterRefusal()` and its call, and `leaveLayout()`: opening, New and Duplicate close an open question and send.
- Export and Import get a title: "Save this layout to a file" and "Add a layout from a file".
- When Undo becomes disabled while it has the focus, move the focus to `layoutMore`, so that the keyboard isn't lost.
- No name in the page may contain "unsaved", because the contract's check looks for it.
- With long names the bar must not push the buttons out: the layouts scroll, the buttons don't shrink. Check it at the smallest window size.
- The sample state gets `canUndo: true`.

**Implementation steps**:

1. Change the HTML and CSS, look at it in a browser at the smallest and the default window width, with 1 and 20 layouts.
2. Change the script.

**Feedback loop**:

- **Playground**: `ui/panel.html` in a browser
- **Experiment**: 1, 4 and 20 layouts; names of 32 characters; the smallest window (`WindowSize.h`); keyboard only
- **Check command**: `grep -q 'id="undoLayout"' ui/panel.html && { grep -nE 'id="(saveLayout|resetLayout|askDiscard)"|unsaved' ui/panel.html; test $? -eq 1; }`

### Smoke tests

**Implementation steps**:

1. `Get-Bar`: no "!" any more.
2. `Test-Layouts`:
   - From a file of the older version with unsaved changes: `Layout.saved` with two layouts, `Layout.open` = 2, and `Layout.stacks` that differ from the copy. The panels in use show, are still there after switching away and back, and layout 1 is unchanged in the file.
   - A panel change, a real drag (`[Win]::DragIn`) and a VR nudge: each is still there after switching away and back, without a question. The drag is one step.
   - Undo for each: on screen, in VR (`Get-VrPlaces`) and in `config.json`, both in `Layout.stacks` and in `Layout.saved`. The nudge reaches the file when the mode ends or with the undo.
   - Two nudges more than a second apart are two steps; three quickly after each other are one.
   - Nudge the second stack (select it with its hotkey), Undo, nudge again: the second stack moves, the first doesn't.
   - After Undo of a moved panel the curves go on: the window handle is the same, and the picture isn't empty.
   - `send({ cmd: 'removePanel', ... })` and a click on another layout in one script call: after switching back the panel is gone, and nothing asked.
   - Undo is disabled at the start, after the last step, after switching and after a restart. All changes are still there after the restart.
   - New and Duplicate don't ask; Duplicate has the latest changes. Delete asks.
   - The damaged layout between two others stays as a test.
3. `Test-LayoutFile`: assert that both buttons are outside `#layoutMenu` and visible while it is closed (`!el.closest('#layoutMenu') && el.offsetParent !== null`). Where it used `saveLayout` to clear the message, use another layout command.
4. `Test-Zoom`: in place of `state.unsaved`, the drag is in the open layout in the file, and zooming changes neither the layout nor `canUndo`.
5. Never use `Skip-Time` for the pause between key presses: it is real time.

**Feedback loop**:

- **Playground**: the Sim PC, one case at a time
- **Experiment**: the list above; also `SMOKE_FORCE_FAIL=1` once, to see that a failure is reported
- **Check command**: `tests/sim-pc.sh smoke layouts layoutfile zoom`

### Documentation

- `README.md`, "Layouts": every change is kept at once; "Undo" and its limits (since the layout was opened, up to 50 steps, gone after a restart); Export and Import on the bar. Also line 184, if it speaks of saving.
- `installer/README.txt`: the same, shorter.
- `CLAUDE.md`: the management window (the list of what is in it), "Layout commands", "Saved layouts" (`keepChange()`, `settleLayouts()`, where `keepLayout()` must be called: anything new that changes the stacks must call it), "Layout files".

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp`, new suite, prints `suite autosave: ok` | `keepChange()`, `undoChange()`, `settleLayouts()`, the commands |

**Key test cases**:

- A change is in the open layout and in no other; without a change there is no step
- Three different changes and three undos give the exact text of each state, in reverse order; a fourth undo returns false and changes nothing
- 51 changes: 50 undos, and the end is the state after the first change
- Numbers that change when they are written and read (`test_layouts_unsaved()` has the list) make no step
- Key presses 0.5 s apart: one step, with the state before the first; 1 s apart: two; a burst back to its start: none; keys, a drag, keys within a second: three
- Undo keeps `mates`
- Each row of the table for loading, with the other layouts unchanged
- `undoLayout` is accepted; `saveLayout` and `resetLayout` are refused; the state has `canUndo` and no `unsaved`

The tests for Save and Reset in `test_layouts()` and `test_layouts_commands()` go or change with the functions they test.

### Integration Tests

| Test File | Coverage |
| --- | --- |
| `tests/smoke.ps1` | `layouts`, `layoutfile`, `zoom` as described; then all cases |

### Manual Testing

- [ ] John, after the merge: in the headset, move a stack with the keys, and click Undo once

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Undo is clicked twice quickly with one step | The second command is ignored and logged, like any impossible one |
| `config.json` can't be written | As today: nothing new |
| 20 layouts and panels that belong to none | The first layout opens, and the log names what was left out |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| `keepLayout()` | A change is never kept | New code changes the stacks and forgets the call | It is lost when switching, not before | The call at the start of `changeLayouts()` catches it; noted in `CLAUDE.md` |
| `keepLayout()` | A drag becomes hundreds of steps | It is called from the window procedure | Undo looks broken | Only the main loop calls it; the smoke test drags and undoes once |
| Loading | A good layout is overwritten | A damaged `open` or `stacks` | Panels lost for good | `settleLayouts()` and a test for each row |
| Undo | The layout before a switch gets the steps of another | The steps aren't emptied | Panels of one layout in another | Emptied wherever another layout opens; tested |
| Undo | A panel comes back with an id that was used again meanwhile | Remove, add, undo twice | Curves of the other panel for a moment | Histories are kept by panel, graph and driver, and dropped with their panel; accepted |
| VR keys | A crash in Move & resize loses the nudges | A crash | The stack is where it was | As today; out of scope |

## Validation Commands

```bash
bun test tests/panel-rules.test.js
tests/check-test.sh
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke layouts layoutfile zoom

# Last, when no source file changes any more: the full run, saved for the contract's check
hash=$(git ls-files -coz --exclude-standard -- . ":!docs" ":!*.md" | LC_ALL=C sort -z | xargs -0 shasum 2>/dev/null | shasum | cut -c1-16)
mkdir -p x64 && tests/sim-pc.sh smoke all > "x64/smoke-full-$hash.txt" 2>&1; tail -3 "x64/smoke-full-$hash.txt"
```

The full run takes about 270 s plus the build, so run it in the background or with a timeout of 600 s. Any later change to a source file, also from a review, needs a new full run: the name of the file has the hash of the sources.

## Rollout Considerations

- **Rollback plan**: revert the commit. An older version reads the same `config.json`, and finds no unsaved changes in it.
- **Release notes** (only when John asks for a release): layouts keep changes by themselves, Undo replaces Reset, layouts are shared as files, and teammates should update.

---

_This spec is ready for implementation. Follow the patterns and validate at each step._
