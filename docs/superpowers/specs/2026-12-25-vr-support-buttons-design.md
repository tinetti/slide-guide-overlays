# VR support buttons: design

**Why:** registering or unregistering the OpenXR layer means finding two scripts in Program Files. Make it possible from the Slide Guide window, and show there whether the layer is registered.

## Approaches

- **A. Row under the VR switch in the window footer (chosen by John).** Explains a missing headset panel where people look. Costs a permanent row.
- **B. Tray menu.** Keeps the window clean, but is hard to find and has no room for status.
- **C. Notice only when the layer is missing, removal in the tray.** Cleanest day to day, but splits the two actions and needs a way to dismiss it.

## What the user sees

| State | Row under "Show in VR headset" | Button |
|---|---|---|
| Registered | VR support: installed | Remove |
| Not registered | VR support: not installed | Install |
| Script running | VR support: waiting for Windows... | disabled |
| Finished, registration unchanged | VR support: not changed | Install or Remove |
| Changed while iRacing runs | VR support: installed (or not installed), restart iRacing | Install or Remove |

"Show in VR headset" is disabled while the layer isn't registered. Its saved value (`vr_enabled`) doesn't change. Remove doesn't ask for confirmation: Windows' administrator prompt does that, and Install undoes it.

## How it works

- **State:** registered means an enabled (DWORD 0) value under `HKLM\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit` whose name ends in `XR_APILAYER_slideguide_overlay.json` and whose file exists. Reading it needs no admin rights.
- **Command:** `{"cmd":"vrLayer","install":true}`, checked by `parsePanelCommand()`. It changes no setting, so it neither saves nor reloads. Ignored while a script is running.
- **Running it:** new `VrLayerSetup.h/.cpp` starts the existing install or uninstall script from the exe's folder in a hidden PowerShell with `CreateProcess`. The script asks for elevation itself. The main loop only polls the process handle, so drawing and sending never wait. Calling `ShellExecuteEx` with `runas` directly was rejected because it blocks until the prompt is answered.
- **Result:** the registry is read again when the script ends. The exit code isn't used, because the script doesn't pass on a failure of its elevated half.
- The scripts and the installer don't change.

## Consequences

- Every install or update of the app registers the layer again, also after Remove.
- Running a build from another folder and choosing Install moves the registration to that folder, as the script does today.

## Tests

- Unit, written first: command parsing (valid, missing or wrong `install`), the state JSON, and which registry entries count as registered.
- Smoke, new `vrlayer` case: the row matches the PC's real registration, and the switch is disabled when it's missing. It doesn't click the button.
- By hand on the Sim PC: Install, Remove and a declined prompt, including that the prompt comes to the front although its parent process is hidden.

## Not included

Tray or overlay menu entries, a hotkey, and remembering Remove across updates.
