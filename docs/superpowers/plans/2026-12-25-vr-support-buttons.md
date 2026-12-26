# VR support buttons Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Install and remove the OpenXR layer from the Slide Guide window, and show there whether it's registered.

**Architecture:** `VrLayerSetup` (main thread) reads the registry, starts the existing scripts hidden and polls the process each frame. The page gets its state through the existing panel state and sends one new command. Scripts and installer don't change.

**Tech Stack:** C++ (Win32, picojson), the WebView2 page, PowerShell smoke tests.

**Spec:** `docs/superpowers/specs/2026-12-25-vr-support-buttons-design.md`

## Global Constraints

- Registered: a DWORD 0 value under `HKLM\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit` whose name ends in `XR_APILAYER_slideguide_overlay.json` (any case, like the scripts) and whose file exists.
- The command neither saves nor reloads settings, and is ignored while a script runs. `vr_enabled` never changes by itself.
- The main loop never waits for the script. The exit code isn't used.
- No test may start the real scripts: they show a UAC prompt.
- New sources go into `iron.vcxproj`, `iron.vcxproj.filters` and `tests/telemetry-tests.vcxproj` by hand.

## Review Focus

- The prompt is declined or a script is missing: "not changed", and the button works again (Task 1).
- The app is in a folder with spaces or non-ASCII characters: the script still runs (Task 1).
- A second click while a script runs: ignored, no second prompt (Task 1).
- Removed and installed again during one iRacing session: no restart hint is left (Task 1).
- The layer isn't registered on the test PC: the `settings` smoke case, which clicks the VR switch, still works (Task 2).

---

### Task 1: Command, state and `VrLayerSetup`

**Files:**
- Create: `VrLayerSetup.h`, `VrLayerSetup.cpp`
- Modify: `PanelMessages.h`, `PanelMessages.cpp`, the three project files
- Test: `tests/telemetry_tests.cpp`

**Interfaces (produced):**

```cpp
// PanelMessages.h: PanelCommand::VrLayer uses `on` (true = install); PanelState gets
bool        vrLayerInstalled = false;
std::string vrLayerStatus;          // VrLayerSetup::status()
// JSON: "vrLayer": { "installed": bool, "status": string }

// VrLayerSetup.h
struct VrLayerEntry { std::wstring name; DWORD type, value; };
bool vrLayerEntryCounts( const VrLayerEntry& e, const std::function<bool(const std::wstring&)>& fileExists );
bool vrLayerRegistered();           // reads the registry

class VrLayerSetup
{
public:
    VrLayerSetup( const std::wstring& scriptFolder, const std::function<bool()>& readRegistered );
    bool        run( bool install );        // false while a script is running
    void        tick( bool simRunning );    // every frame; never blocks
    bool        installed() const;
    const char* status() const;             // "running", "unchanged", "restart" or "idle", in this order of priority
};
```

- [ ] **Step 1: Write the failing tests**
  - `test_panel_command`: `{"cmd":"vrLayer","install":true}` and `false` parse to `VrLayer` with `on` set; rejected: no `install`, `"install":1`, `"install":"true"`, `"on":true` instead of `install`.
  - `test_panel_state`: `vrLayer.installed` and `vrLayer.status` are passed on; the object has 13 members.
  - `test_vr_layer_entry`: counts with type `REG_DWORD`, value 0, the file name in any case and an existing file. Doesn't count with value 1, type `REG_SZ`, another layer's name, a missing file, or text after `.json`.
  - `test_vr_layer_setup`: scripts of its own in `%TEMP%\slide guide t\u00e4st <pid>` that write a marker file, and a fake `readRegistered`. Checks: `idle` at first; `running` after `run()`, and a second `run()` returns false; the marker of the right script appears; an unchanged registration gives `unchanged`; a changed one gives `idle` without iRacing and `restart` with it; changing it back gives `idle`; `restart` ends when iRacing does; a missing script gives `unchanged`.
- [ ] **Step 2: Run them.** `tests/sim-pc.sh unit`. Expected: FAIL, `VrLayerSetup.h` not found.
- [ ] **Step 3: Implement.** `run()` starts `<system folder>\WindowsPowerShell\v1.0\powershell.exe -NoProfile -ExecutionPolicy Bypass -File "<folder>\install-vr-layer.ps1"` (or `uninstall-vr-layer.ps1`) with `CreateProcessW` and `CREATE_NO_WINDOW`; a failed start is `unchanged`. `tick()` polls with a zero timeout and reads the registration when the process has ended. "Restart" means the registration differs from what it was when iRacing started (or at app start), which `tick( false )` keeps up to date.
- [ ] **Step 4: Run them.** `tests/sim-pc.sh unit`. Expected: `All telemetry tests passed`.
- [ ] **Step 5: Commit** `add VR layer setup and its window messages`.

### Task 2: The row in the window

**Files:**
- Modify: `ui/panel.html`, `main.cpp`, `ControlPanel.cpp` (window height), `tests/smoke.ps1`, `tests/sim-pc.ps1`, `tests/sim-pc.sh`
- Docs: `CLAUDE.md`, `README.md`, `installer/README.txt`

**Interfaces:** consumes everything Task 1 produces. The page's elements are `#vrLayer` (text, `role="status"`) and `#vrLayerSet` (button).

- [ ] **Step 1: Write the failing smoke case** `vrlayer` (added to both `ValidateSet`s and to `sim-pc.sh`). It reads the registry itself and checks the text, the button label and that `#vr` is disabled exactly when the layer isn't registered. Then it renders each row of the spec's table by setting the page's `state` (the app only sends changes, so it stays) and checks text, label, button and switch, with `state.vr` still shown. A command without `install` is logged as invalid. It never clicks the button. In `settings`, a helper enables `#vr` before clicking it.
- [ ] **Step 2: Run it.** `tests/sim-pc.sh smoke vrlayer`. Expected: FAIL on the `#vrLayer` text.
- [ ] **Step 3: Implement.** Page texts are `VR support: ` plus `installed`, `not installed`, `waiting for Windows...`, `not changed`, or `installed, restart iRacing` / `not installed, restart iRacing`. The button says `Remove` when installed, otherwise `Install`, and is disabled while running. `main.cpp`: tick after `laps_tick()` with `status != DISCONNECTED`, handle the command next to `UseLap`, fill the state. Make the window as much higher as the row.
- [ ] **Step 4: Run it.** Expected: `PASS: smoke vrlayer`. Then check in a browser with a stubbed `chrome.webview` that the button sends the right command.
- [ ] **Step 5: Update the docs:** new files, command, smoke case, and that every install registers the layer again.
- [ ] **Step 6: Run everything.** `tests/sim-pc.sh build`, `unit`, `installer` and all 12 smoke cases. Expected: PASS.
- [ ] **Step 7: Commit** `add VR support row to the window`.
