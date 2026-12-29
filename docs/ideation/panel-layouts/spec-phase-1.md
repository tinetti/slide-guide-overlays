# Implementation Spec: Panel Layouts - Phase 1, Layouts, Save and Reset

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

This branch is built on top of `feat/metrics-palette` (John, 2026-12-28), which is finished but not merged yet. Its code is in this worktree.

`Layout.stacks` stays what it is: the panels in use, saved with every change. The saved layouts are stored beside it, so everything that reads the panels keeps working and unsaved changes survive a restart. A layout has unsaved changes when `Layout.stacks` differs from its saved copy.

The rules are pure code in a new `Layouts.h/.cpp`. `main.cpp` carries out the commands, and the page shows the bar from `mockup/panel-layouts.html`.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **Changes are kept only by Save, with a marker and Reset** — rejected: Saving every change right away with a reset point. John's later choice, replacing the first answer
- **Ask Save, Discard or Cancel when switching with unsaved changes** — rejected: Keeping unsaved changes per layout, or discarding them. John's choice
- **Switching only in the Slide Guide window** — rejected: A hotkey, the panel menu or the tray menu. John dropped the hotkey when choosing to be asked about unsaved changes, and didn't pick the others
- **Layouts as buttons on one line with Save, Reset and "...", and Share in that menu** — rejected: A drop-down list, or the actions on a line of their own. John's choice after trying both
- **Built after feat/metrics-palette is merged** — rejected: Building on the format of today. That branch replaces the panel format, and its Teammate 1 and 2 are what makes a layout work for someone else

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: the unit tests for the rules, `ui/panel.html` in a normal browser for the bar (it shows sample state there), then the smoke case.

**Why this approach**: most mistakes are possible in the rules, which need no window.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Layouts.h`, `Layouts.cpp` | The saved layouts and what can be done with them |

### Modified Files

| File Path | Changes |
| --- | --- |
| `main.cpp` | Commands, state, `openPanels()`, `ensureLayouts()` after `convertLayout()` |
| `PanelMessages.h`, `PanelMessages.cpp` | The commands below, and `layouts`, `openLayout` and `unsaved` in the state |
| `ui/panel.html` | The bar, its menu, the question and the rename field |
| `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj` | The new files |
| `tests/telemetry_tests.cpp` | Suite `layouts` |
| `tests/smoke.ps1`, `tests/sim-pc.sh` | Case `layouts`; `default { throw "no test for $Case" }` in the switch over the cases |
| `README.md`, `installer/README.txt`, `CLAUDE.md` | Layouts, Save and Reset. README says "Every change is saved right away" today. |

## Implementation Details

### The rules

**Pattern to follow**: `Layout.h`: pure functions that return false and change nothing when it's impossible

```cpp
static const size_t MAX_LAYOUTS = 20, MAX_LAYOUT_NAME = 32;    // characters

struct SavedLayout { int id = 0; std::string name; std::vector<Stack> stacks; };   // id: unique, > 0. name: UTF-8, unique.
struct Layouts { std::vector<SavedLayout> all; int open = 0; };                    // never empty after ensureLayouts()

Layouts         layoutsFromJson( const picojson::value& saved, const picojson::value& open );   // leaves out what is invalid
picojson::value layoutsToJson( const Layouts& l );
bool ensureLayouts( Layouts& l, const Layout& inUse );      // without any: "My layout" with the panels in use. True if it changed something.
bool hasUnsaved( const Layouts& l, const Layout& inUse );
std::string freeLayoutName( const Layouts& l, const std::string& wanted );  // "Race", "Race (2)"..., cut to the limit with its number

bool saveLayout( Layouts& l, const Layout& inUse );
bool openLayout( Layouts& l, int id, Layout& inUse );       // also Reset, with the open one. Leaves inUse.mates alone.
bool addLayout( Layouts& l, const std::string& name, const std::vector<Stack>& stacks );    // as the last one, without opening it
bool renameLayout( Layouts& l, int id, const std::string& name );
bool deleteLayout( Layouts& l, int id, Layout& inUse );     // the open one opens the one before it, or else the next. Not the only one.
```

**Key decisions**:

- Config: `Layout.saved` = `[{"id":1,"name":"Race","stacks":[...]}]` and `Layout.open` = 1. `Layout.mates` stays one setting for all.
- `hasUnsaved()` compares the serialized `layoutToJson()` of both. picojson writes 2 decimals, so a value in memory equals the same value read back from the file.
- An `open` that doesn't exist becomes the first layout. The panels in use stay, and may then count as unsaved.
- Names are trimmed, 1 to 32 characters and without control characters. Equal means the same bytes.

**Feedback loop**:

- **Playground**: `test_layouts()`, printing `suite layouts: ok`
- **Experiment**: no layouts, 1 and 20; both older panel formats; a damaged entry between two good ones; double ids and names; 32 four-byte characters with "(2)"; a VR value of 0.123 written and read; a change undone by hand
- **Check command**: `tests/sim-pc.sh unit`

### Commands and state

```
{"cmd":"openLayout","layout":2,"unsaved":"save"}      "save" or "discard"; may be left out without unsaved changes
{"cmd":"newLayout","unsaved":"discard"}               the same. "New layout", with one slip angle panel, and opens it
{"cmd":"duplicateLayout","unsaved":"save"}            the same. Copies the saved layout and opens the copy
{"cmd":"saveLayout"}   {"cmd":"resetLayout"}
{"cmd":"renameLayout","layout":2,"name":"Race wet"}
{"cmd":"deleteLayout","layout":2}
state: "layouts":[{"id":1,"name":"Practice"}], "openLayout":1, "unsaved":true
```

- With unsaved changes and no `unsaved` in the command, the app ignores and logs it: the page didn't know about them yet.
- Reset doesn't ask; losing the changes is what it is for. Delete always asks.
- `openPanels()` in `main.cpp`: write the panels, save, delete all stack overlays, then `handleConfigChange()`. New overlays have no old curves, whatever the ids, and in Move & resize they are placed before that mode is switched on for them. Only from the main loop, like `syncStacks()`.
- `loadSettings` also runs `convertLayout()` and `ensureLayouts()`, because the smoke tests write only `Layout.stacks`.

### The bar

**Pattern to follow**: `arrange()`, `addButton()`, `renderOnBlur()` in `ui/panel.html`

- As in the mockup: between the status lines and the palette; layout buttons left and wrapping; Save, Reset and "..." right. The open one is pressed, with the dot when there are unsaved changes, and "unsaved changes" in its title and accessible name.
- The menu closes on Escape, on a choice and on a click elsewhere, and works with the arrow keys. In this phase it has New, Duplicate, Rename and Delete.
- The question is a row in the page: Save, Discard, Cancel, or Delete, Cancel. Escape cancels. It goes away if the app's state makes it pointless.
- Enter and the Rename button rename; Escape and Cancel don't. A name in use gets a number, from the app.
- Names only through `textContent`. Nothing is rebuilt while it has the focus.

**Feedback loop**:

- **Playground**: the page in a browser, with sample state for 1, 4 and 20 layouts
- **Experiment**: 560 and 960 pixels wide; 32 wide characters; the question open while a new state arrives
- **Check command**: `tests/sim-pc.sh smoke layouts`

## Testing Requirements

Smoke case `layouts`, with `FakeSim`: criterion 3 of the contract. Read VR places with `Get-VrPlaces`. Switch between a layout and its duplicate to check for new curves. Start once with each older `config.json` format. At most 120 seconds; if it gets near that, move the older formats to a case of their own.

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Rules | Always unsaved | Rounding, or a key order that differs | The dot never goes away | Compare serialized text; test through the file |
| Rules | Layouts lost | One damaged entry | All layouts gone at the next save | Leave out only that entry, and log it |
| Switching | Changes lost | A click before the page knows about a change | Work is gone | The app refuses without `unsaved` |
| Switching | Old panel stays in the headset | A slot that isn't released | A frozen panel | Deleting an overlay hides its slot; checked in shared memory |
| VR nudge | Not saved | Switching in Move & resize before leaving it | The nudge is lost in spite of Save | Saving a layout saves the config |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh smoke layouts stacks move palette menu choices settings vrstacks
```
