# Implementation Spec: Automated Updates - Phase 2: One-click install

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

Phase 1 left an `Updater` (`Update.h/.cpp`) that knows the newer version, its size and its SHA-256. This phase adds an Update button: the app downloads the normal installer package from the release, checks it, starts it in update mode and exits. `setup.ps1` then does its usual two stages without asking anything, and starts the app again.

Update mode is an environment variable, `SLIDE_GUIDE_UPDATE=1`, because the IExpress package can't be relied on to pass arguments on, while its child processes inherit the environment. The elevated stage doesn't inherit it and gets a `-Update` switch.

This runs with administrator rights on teammates' PCs. Whatever goes wrong, a working app must be left: the old files complete, and the app running again.

## Decisions Considered and Rejected

- **The user starts each update with one click** - rejected: installing on exit or start, downloading ahead, or only a link. An unrequested administrator prompt is easy to mistrust, and a background download could happen during a race.
- **An update keeps the VR layer as the user left it** - rejected: registering it on every update. Running the installer by hand still registers it.
- **Manifest signed with John's own key** - rejected: HTTPS with a checksum only. Start only a file whose size and checksum match the signed manifest.
- **Only dev builds accept test overrides** - rejected: no stated way to test. Don't add any others.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh installer` for the scripts, `tests/sim-pc.sh smoke updateinstall` for the app

**Playground**: The functions of `setup.ps1`, loaded on their own as `Test-TeamKey` in `tests/sim-pc.ps1` does, against scratch folders and a scratch HKCU key. For the app, `FakeUpdateServer` with a harmless stand-in package.

**Why this approach**: The administrator prompt can't be clicked by a script, so everything around it is tested apart.

**Sharing the Sim PC**: other sessions use the same build folder and desktop. Before every `tests/sim-pc.sh` run: `while pgrep -f '^bash tests/sim-pc.sh' >/dev/null; do sleep 5; done`. If another run started during yours, repeat yours, also when it passed. Don't change code because of locked or missing files.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `Update.h` | Download and start; more states |
| `Update.cpp` | Their implementation |
| `main.cpp` | The command, `simRunning`, exit after the start |
| `PanelMessages.h` | Command `installUpdate`, more update state |
| `PanelMessages.cpp` | Parse and write them |
| `ui/panel.html` | Update button, progress, messages |
| `installer/setup.ps1` | Update mode, all-or-nothing file replacement |
| `tests/telemetry_tests.cpp` | File check, command, state |
| `tests/smoke.ps1` | Case `updateinstall` |
| `tests/sim-pc.sh` | Case `updateinstall` |
| `tests/sim-pc.ps1` | Case `updateinstall`; tests of the new `setup.ps1` functions |
| `installer/README.txt` | User docs |
| `CLAUDE.md` | Developer docs |

## Implementation Details

### Download and start

**Pattern to follow**: `LapImport` for the thread, `VrLayerSetup::run()` for the process

- URL: `<base>/download/v<version>/SlideGuideOverlaysSetup.exe`, from the signed version, never from an address in the manifest.
- To `%LOCALAPPDATA%\SlideGuideOverlays\update\`, never the settings folder (its watcher is recursive). Clear that folder at each start of the app; ignore errors, because the package may still be running.
- Stop as soon as more bytes arrive than the signed size.
- Then open the file sharing only reading, check size and SHA-256 through that handle, and keep it open until the process has started, so the checked file is the one that runs. Do this on the download thread; start the process on the main thread.
- `CreateProcessW` with the environment plus `SLIDE_GUIDE_UPDATE=1`. On success call `exitApp()`, which saves pending VR moves.
- Check first that iRacing isn't running, again right before starting. Reuse the `simRunning` that `vrLayer.tick()` gets.
- Status: `available`, `downloading` with percent, `failed` with a message. A failed one can be tried again.
- Messages: download failed; the download was damaged; Windows blocked it (`ERROR_VIRUS_INFECTED`, `ERROR_VIRUS_DELETED`, or the file is gone), which names antivirus software; could not start (with the error number).

```cpp
// Main thread. False if there is nothing to install, or it is already busy.
bool install();
// The checked package is ready: starts it. True if the app should exit now.
bool startPackage( bool simRunning );
```

**Feedback loop**:
- **Playground**: smoke case with a small stand-in exe (`Add-Type -OutputAssembly`) that writes the value of `SLIDE_GUIDE_UPDATE` to a file in the run folder.
- **Experiment**: good; one byte changed; cut short; longer than signed; a signed file that isn't an exe; 404.
- **Check command**: `tests/sim-pc.sh smoke updateinstall`

### Page

Command: `{"cmd":"installUpdate"}`, no other fields. The button `Update` is on the version line. While iRacing runs it is disabled and the line says `close iRacing to update`. Text goes in with `textContent`.

### setup.ps1

- The installer is the same for everyone and asks for the team key if there is none (`Get-KeyState`, `Read-TeamKey`, `Save-TeamKey`). Update mode never asks for it and never writes config.json: whoever has no key chose that.
- User stage in update mode: no intro dialog. Desktop shortcut as it is now. Wait up to 20 s without a dialog for the app to exit, then the existing `Wait-Closed`. Keep the iRacing check. Start the elevated stage with `-Update`.
- After it, whatever the result: start the app through Explorer as today, if the exe is there. No final dialog on success. If the prompt was declined, just start the app. If the elevated stage failed, it has already said why.
- The 64-bit relaunch at the top must pass on `-Update` too.
- Elevated stage: with `-Update`, run `install-vr-layer.ps1` only if the layer was registered and enabled before. Read that before replacing files.
- `Install-Files($src, $dest, $files)`, for both modes: copy everything as `<name>.new` first, then for each file rename the old one to `<name>.old` and the new one into place. On any error undo the renames, remove `.new` files and throw. At the end remove `.old` files; ignore errors there and clean up leftovers next time.
- `Test-LayerEnabled($key, $manifest)`: the DWORD value exists and is 0.
- ASCII only, Windows PowerShell 5.1.

**Feedback loop**:
- **Playground**: `tests/sim-pc.ps1` loads both functions by AST.
- **Experiment**: fresh folder; replace all; the last file locked by an open handle (all old contents still there, no `.new` left, it throws); a new file missing in the source; leftovers of an earlier `.old`. Layer: value 0, value 1, no value, no key.
- **Check command**: `tests/sim-pc.sh installer`

## Testing Requirements

- Smoke `updateinstall`: button disabled with the simulated iRacing and enabled after it; every failure above gives its message, the app is still running, and trying again works; a good package starts with the variable set and the app exits. It must stay within 120 s.
- The installer test asserts, from the parsed script, that no dialog function (`Show-Dialog`, `Read-TeamKey`) runs in update mode before the elevated stage, except waiting for a program that stays open.
- Don't run the real elevated stage or change the real install on the Sim PC.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Download or check fails | Message, app keeps running, button works again |
| Prompt declined | Old version starts again, and offers the update again |
| File can't be replaced | Roll back, message, old version starts again |
| VR layer script fails | Existing setup message; the app files stay updated |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Start | File swapped after the check | Another program writes to it | Foreign code runs elevated | Handle without write or delete sharing stays open |
| Start | Defender removes the package | Unsigned exe, flagged before | No update | Message; app keeps running |
| Start | Package needs elevation itself (error 740) | Windows guesses from the word Setup | Can't start | Check with the real package from the installer test that `CreateProcessW` isn't refused; if it is, stop and report |
| setup.ps1 | Mixed old and new files | Locked file midway | Broken app | `Install-Files` rolls back |
| setup.ps1 | App isn't started again | Early `exit 1` | Teammate thinks it's gone | One place at the end starts it for all outcomes in update mode |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite update: ok'
tests/sim-pc.sh installer
tests/sim-pc.sh smoke update
tests/sim-pc.sh smoke updateinstall
tests/sim-pc.sh smoke window
tests/sim-pc.sh smoke settings
```

The real update, with the administrator prompt, is John's step after all phases.
