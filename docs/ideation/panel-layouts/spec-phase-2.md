# Implementation Spec: Panel Layouts - Phase 2, Layout files

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

This branch is built on top of `feat/metrics-palette` (John, 2026-12-28), which is finished but not merged yet. Its code is in this worktree.

A layout gets a portable form: its name, its stacks and the screen size it was made on. It never holds teammates or other settings. Phase 3 sends the same thing over the relay.

The file dialogs run on the window's thread, which also reads and writes the file: a slow network drive must not stop the overlays. That thread passes the text on and never parses it, because picojson belongs to the main thread.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Sharing by file and through the app** — rejected: A code to copy and paste. John's choice
- **One zoom per PC, separate for screen and VR** — rejected: Fitting received layouts automatically, or resizing the open layout. John's choice; saved places are never recalculated, so nothing drifts
- **Layout files have a smoke case of their own** — rejected: Part of the layouts case. Critic finding: a case is stopped after 120 seconds

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests with texts of good and bad files; then the smoke case with the real dialogs.

**Why this approach**: the format is pure code; only the dialogs need the window.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `LayoutFile.h`, `LayoutFile.cpp` | The portable form, to and from text, and centering |

### Modified Files

| File Path | Changes |
| --- | --- |
| `ControlPanel.h`, `ControlPanel.cpp` | A picked file says what it is for; opening a layout; the save dialog |
| `main.cpp` | Export, import, `layoutNote` |
| `PanelMessages.h`, `PanelMessages.cpp` | `exportLayout`, `importLayout`, and `layoutNote` in the state |
| `ui/panel.html` | Export to file and Import file in the menu, and the note |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suite `layoutfile` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `layoutfile` |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Layout files |

## Implementation Details

### The portable form

```cpp
struct PortableLayout { std::string name; int screenW = 0, screenH = 0; std::vector<Stack> stacks; };

std::string layoutFileText( const PortableLayout& p );
bool        parseLayoutFile( const std::string& text, PortableLayout& out, std::string& error );    // error: for the user
void        centerStacks( std::vector<Stack>& stacks, int fromW, int fromH, int toW, int toH );     // moves, never resizes
```

```json
{"slide_guide_layout":1,"name":"Race","screen":[2560,1440],"stacks":[]}
```

- Extension `.sglayout`. At most 64 KB. Stacks go through `layoutFromJson()`, so its limits apply.
- Refused, each with its own text: not a layout, damaged, a higher `slide_guide_layout` number ("made by a newer version of Slide Guide"), too large, no usable panel.
- The screen is `GetSystemMetrics( SM_CXSCREEN / SM_CYSCREEN )`, as in `addStack()`. VR places don't change.
- A missing or impossible screen size means no centering.

**Feedback loop**:

- **Playground**: `test_layoutfile()`, printing `suite layoutfile: ok`
- **Experiment**: the largest layout; 2560 x 1440 to 1920 x 1080 and back; no name; a name of 33 characters; `config.json` itself; an empty file; 1e999
- **Check command**: `tests/sim-pc.sh unit`

### Dialogs

**Pattern to follow**: `showPicker()` in `ControlPanel.cpp`

```cpp
enum class PickFor { Ibt, Garage61, Layout };
struct PickedFile { PickFor what; std::wstring path; std::string text, error; };    // text: only for a layout
void panel_pickFile( PickFor what );
bool panel_pickedFile( PickedFile& f );                                             // main thread, once
void panel_saveFile( const std::string& name, const std::string& text );            // asks where, then writes
bool panel_savedFile( std::string& error );                                         // main thread, once; not when cancelled
```

- Both dialogs keep `FOS_NOCHANGEDIR`: `config.json` is read from the working directory. The save dialog also has `FOS_OVERWRITEPROMPT`.
- One dialog at a time, as today, and it closes with the app.
- The suggested file name is the layout's, without characters that Windows doesn't allow.
- Export writes the panels in use, with unsaved changes. Import adds the layout under a free name and doesn't open it, so nothing can be lost.
- `layoutNote` says what happened, for example `"Race" added`, or why not. The next layout command clears it. 20 layouts: "Delete a layout first".

**Feedback loop**:

- **Playground**: the smoke case, with the helpers that `Test-Import` uses for the open dialog
- **Experiment**: export, cancel, overwrite; import a good, a damaged and a wrong file
- **Check command**: `tests/sim-pc.sh smoke layoutfile`

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Dialogs | Settings in the wrong folder | The dialog changes the working directory | Layouts seem gone | `FOS_NOCHANGEDIR`; the smoke case checks where `config.json` is saved |
| Dialogs | A layout is read as a lap | The path without its purpose | A wrong error | `PickFor` |
| File | Half a file | Full disk | Can't be imported | Write a temporary file next to it, then rename |
| File | Code or markup in the name | A file from someone else | Runs in the page | `textContent` only |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke layoutfile layouts import
```
