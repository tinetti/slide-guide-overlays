# Context Map: management-window

**Phase**: 2 (extends the phase 1 map; phase 1 sections are kept at the end)
**Gates**: 5/5 ready
**Verdict**: GO

Static scout from the Mac at commit `89a8275`. Nothing was built or run for phase 2. Not verified: Sim PC state, `PrintWindow` on the DirectComposition overlays, and whether the taller page fits the fixed window.

## Gates

| Gate | Phase 2 | Phase 1 | Evidence (phase 2) |
| --- | --- | --- | --- |
| Scope clarity | ready | ready | `spec-phase-2.md` names 17 modified files with concrete changes, and all exist. One is missing from its list: `tests/sim-pc.sh` whitelists smoke cases (`:3`, `:7`, `:15`), so `settings` and `move` are rejected until it changes. |
| Pattern familiarity | ready | ready | Read `parsePanelCommand`, the main loop, `Config` setters, both slip overlays, `Overlay.cpp`, `ui/panel.html`, `smoke.ps1`, `sim-pc.ps1` and `setup.ps1`. |
| Dependency awareness | ready | ready | Callers of `handleConfigChange`, `enableUiEdit`, `readInputs`, the config setters, `scroll_speed` and `team_name` were found by search (see Dependencies). |
| Edge case coverage | ready | ready | Spec tables plus code-derived cases under Risks, including three that would break the spec's own tests. |
| Test strategy | ready | ready | `tests/sim-pc.sh build`, `unit`, `smoke status`, `toggles`, `window`, `settings`, `move`, and `installer`. |

## Key Patterns (phase 2)

- `PanelMessages.cpp:13-49` - `parsePanelCommand`: find the key, check `is<T>()`, fill local `c`, assign `out` only on success. `getStr` (`:4`) is reusable; add number and bool handling the same way. `panelStateJson` is at `:51-63`.
- `main.cpp:294-299` - `exitApp`, a lambda capturing loop state. The shared edit-mode function fits the same shape, since it needs `overlays`, `status`, `uiEdit` and `vrNudged`.
- `main.cpp:414-435` - the edit-mode code to move. `main.cpp:364-388` - panel command dispatch; its final `else` assumes Toggle, so new types need branches before it.
- `main.cpp:133-149` - `handleConfigChange` and the enable rule. `main.cpp:222-231` - `buildPanelState`.
- `Config.cpp:187-204` - setters use `m_pj[component].get<object>()`, which throws if the section is missing. `setString` should use `getOrInsertValue(...)` and `set<std::string>`. For `setBool`/`setFloat`, call the matching getter first, as `main.cpp:382` does.
- `OverlaySlipAngleFrontRear.h:56-66` (`readInputs`), `:113-132` (`resizeHistory`), `:148-154` (the no-data fallback to replace in edit mode).
- `OverlaySlipAngleRemote.h:26-40` - `drawHeader`: background is 33 px wide when `m_driver` is empty, 255 px otherwise; text starts at x=40.
- `ui/panel.html:113-167` - `render()`, `send()`, and the browser-only sample state, which needs the new fields too.
- `tests/telemetry_tests.cpp:310-356` - command and state tests. New `test_*` functions must be called from `main()`.
- `tests/smoke.ps1:158-199` (`Test-Toggles`) and `:236-301` (`Test-Window`) - case structure; helpers `Wait-Until`, `Invoke-Page`, `Exit-App`, `[Win]::Find($pid, 'overlay')`.
- `tests/sim-pc.ps1:64-71` - existing AST parsing, the model for loading one function from `setup.ps1`. `installer/setup.ps1:210-215` - the merge loop to extract.

## Dependencies (phase 2)

- `main.cpp:133` `handleConfigChange` - called at `main.cpp:319`, `358`, `385`, `462`. Every call must pass edit mode.
- `Overlay::enableUiEdit` (`Overlay.cpp:245`) - called only at `main.cpp:418`. It sets the flag and calls `update()` immediately.
- `Overlay::m_uiEditEnabled` - protected, so both slip overlays can read it. `Overlay.*` needs no change.
- `readInputs` - defined in `OverlaySlipAngleFrontRear`, overridden in `OverlaySlipAngleRemote`, called only at `OverlaySlipAngleFrontRear.h:150`.
- `MIN_SCROLL_SPEED` / `MAX_SCROLL_SPEED` (`OverlaySlipAngleFrontRear.h:107-108`) - used there and at `main.cpp:127`. `PanelMessages.cpp` is also compiled into the test project and must stay free of Direct2D, so it shouldn't include that header. Put the limits somewhere both can include, or duplicate them with a `static_assert` in `main.cpp`.
- `PanelState` / `PanelCommand` - used by `main.cpp`, `PanelMessages.cpp` and the tests. `telemetry_tests.cpp` asserts the state has exactly 4 keys; it becomes 8.
- `TeamTelemetry.cpp` - in both the exe and the test project, so `sampleSlipInputs` needs no project file changes. No new source files are needed.
- `General.team_name` - read in `team_init()` (`TeamTelemetry.cpp:351`), which `handleConfigChange` already calls. Trimmed to 32 characters at `:598`.
- `vr_enabled` - read in `Overlay::configChanged()` (`Overlay.cpp:287`), only while the overlay exists.
- Smoke case names - `tests/sim-pc.sh:3,7,15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and its `switch` at `:312-316`, plus `CLAUDE.md:32`.
- `installer/users/austin.json`, `john.json`, `pauly.json` - tracked override files that feed the merge. They don't need to change.

## Conventions (phase 2)

- **Naming, formatting, errors, PowerShell**: unchanged from phase 1, below. PowerShell files stay ASCII; build non-ASCII names with `[char]`, as `smoke.ps1:219` does.
- **Page**: plain JS, `textContent` only, `setText` to avoid repeated announcements, native inputs with `role=switch`.
- **Testing**: new page controls are driven with `Invoke-Page`; setting `.value` from script fires no `change` event, so dispatch one.
- **Commits**: the phase commit body must include `docs/ideation/management-window/spec-phase-2.md`.

## Risks (phase 2)

**Will break the spec's own tests if missed**
- `1e999` crashes instead of being rejected. picojson's `value(double)` throws `std::overflow_error` on infinity (`picojson.h:262`, reached from `:927` and `:997`), and nothing catches it. `parsePanelCommand` must catch it.
- Speed 0.1 is rejected by a naive check: as a double, `0.1 < 0.1f` is true. Convert to `float` before comparing with the limits.
- `setup.ps1:206` and `:209` use `Get-Content -Raw` without `-Encoding UTF8`. PowerShell 5.1 then reads the BOM-less file as CP-1252 and `:221` writes it back as UTF-8, so a kept name like `Jörg` is corrupted. Add `-Encoding UTF8` to both. `smoke.ps1` has the same gap at `:111`, `:178` and `:185`, which matters for the non-ASCII `settings` case.

**Edit mode**
- Suggested order on entering: `handleConfigChange` with edit mode on, then `enableUiEdit(true)`. The reverse makes each newly created window handle `WM_SIZE` in edit mode, which writes its position and triggers a reload (`Overlay.cpp:77-91`).
- On leaving: `enableUiEdit(false)`, save nudges if any, `handleConfigChange`, then `giveFocusToIracing()`.
- Overlay objects keep their history while their window is closed, so sample curves would reappear later. Resetting the history in `onUpdate` whenever it switches between sample and other data covers leaving edit mode, going on track, and a teammate starting to drive. `resizeHistory(n)` returns early for an unchanged size, so clear the vectors first; neutral is `y = 1.0`.
- `ir_IsOnTrackCar.getBool()` is safe with iRacing closed: `checkIdx()` requires `isConnected()` and otherwise it returns false (`irsdk/irsdk_client.cpp`).
- Use elapsed time, not frame count, for the sample's `t`; the 30 Hz mode updates less often.
- The arrow keys are global hotkeys in edit mode, so they won't move the page's slider or text cursor while it is on. This follows from the existing design.
- With `vr_enabled` on, the user's own overlay also publishes its sample to the headset in edit mode.
- `Overlay.cpp:77` runs in a modal drag loop on the main thread, so the reload happens after the drag ends. The enable rule still has to cover it.

**Config**
- `config.json` numbers are saved with 2 decimals (`picojson.h:139`, `:504`). Any save rounds finer hand-edited values, such as geometry of 1.325. This already happens with hotkeys, but it conflicts with a strict reading of "every other key is unchanged". Use values with at most 2 decimals in the `settings` case and report the limit. Don't change the global format casually.
- `scroll_speed` for the Teammate overlay may have no section yet; call the getter before `setFloat`.
- A hand-edited speed outside 0.1 to 8 is clamped only when drawing (`OverlaySlipAngleFrontRear.h:97`). Decide what the page shows.

**Page**
- `switches` (`panel.html:114`) is looped using `data-overlay`. Don't add the VR switch to it.
- The skip-if-focused rule also stops a rejected value from being restored while the control keeps focus. A slider keeps focus after dragging, so hotkey speed changes won't show until it loses focus.
- A name typed but not committed is lost if the window is closed, because the web view is destroyed. Clicking Exit is fine: `change` fires first.
- The window is a fixed 560x720 (`ControlPanel.cpp:30-31`) and that file is not in the spec's list. Check that three extra rows and the hint line fit, or scroll acceptably.

**Smoke tests**
- The exe's main thread is not DPI aware on purpose (`ControlPanel.cpp:472`), so saved overlay positions are in virtualized pixels. On a scaled display, call `SetWindowPos` from a thread set to DPI-unaware or the saved values may not match.
- `SetWindowPos` must change the size: a move alone sends no `WM_MOVING` and saves nothing.
- Overlays use `WS_EX_NOREDIRECTIONBITMAP` with DirectComposition. `PrintWindow` with `PW_RENDERFULLCONTENT` should work but is unproven here. Assert the capture isn't blank, or a black image could mislead.
- Each smoke run must finish within 120 s (`sim-pc.ps1:104`), including the longer `window` case.

**Installer**
- Keep `OverlaySlipAngleRemote.enabled` when the key exists, including when it is `false`; a truthiness test would lose it. Keep `team_name` only when non-empty.

**Docs and working tree**
- `SLIP_ANGLE_FRONT_REAR.md` and `relay/README.md` have uncommitted edits that replace console wording with the log path. They predate this phase and are not in its file list, so leave them out of the phase commit or ask.
- Places to update: `README.md:46,52-58`, `installer/README.txt:10-15,35`, `CLAUDE.md:32,80-83,103,111-112,227,262-264` and its installer paragraph. `CLAUDE.md:264` says positions are saved on mouse release, but they are saved on every move message.

**Adjacent, not in scope**
- `decodePacket` parses with the same picojson code, so a correctly signed packet containing `1e999` would also throw. Only key holders can send one.

**Decision log check**: no contradictions. `setup.ps1:210-215` still overwrites both per-person settings, as the decision says.

---

# Phase 1 (retained)

**Gates**: 5/5 ready. **Verdict**: GO. Line numbers in this part predate the phase 1 commit; for `main.cpp` and the installer scripts use the phase 2 references above.

Static scout from the Mac. Nothing was built or run. Not verified at the time: Sim PC reachability, a logged-in desktop session there, the WebView2 runtime, the MSBuild path, and the WebView2 SDK 1.0.4443.33 download.

## Gates (phase 1)

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | `spec-phase-1.md` names 11 new and 15 modified files with a concrete change for each. |
| Pattern familiarity | ready | Read `decodePacket`, the main loop and hotkey paths, the test harness, the `CopyFileToFolders` pattern in `xr_layer/xr_layer.vcxproj:87-98`, and the installer scripts. |
| Dependency awareness | ready | Consumers of `HRCHECK`, `TeamTelemetry.h`, `$binFiles`, `$Files`, `Wait-Closed` and the console text were found by grep. |
| Edge case coverage | ready | The spec's Failure Modes and Error Handling tables, plus code-derived cases. |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `smoke status`, `smoke toggles`, `smoke window`, `installer`. |

## Key Patterns (phase 1)

- `TeamTelemetry.cpp:105-205` - `decodePacket` with its `getNum`/`getObj` helpers. Parse, reject on error or non-object, check `is<T>()` before `get<T>()`, assign `out` only on success. `get<T>()` on the wrong type throws (`picojson.h:381`). The helpers are file-static.
- Hotkey toggle: `setBool`, then `g_cfg.save()`, then `handleConfigChange( overlays, status )`. Panel toggles do the same.
- Exit path: save if `vrNudged`, then `quit = true`. Panel and tray Exit share it.
- Shutdown: `panel_stop()`, delete overlays, then `team_shutdown()`.
- `team_viewedDriver` is the shape for `team_teammateName()`, which uses `drivingPeer` because `viewedPeer` falls back to this PC's own echo.
- `tests/telemetry_tests.cpp` - `CHECK` macro, one `static void test_*()` per topic, each called from `main()`. Non-ASCII text is written as `\x` byte escapes.
- `xr_layer/xr_layer.vcxproj:87-98` - `CopyFileToFolders`, used for `webview2\WebView2Loader.dll` in `iron.vcxproj`.
- `installer/build-installer.ps1` `$binFiles` and `installer/setup.ps1` `$Files` - two file lists that must agree.
- `app.rc` - icon resource 1, plus the page as `RCDATA`.

## Dependencies (phase 1)

- `main.cpp` - entry point, no consumers. Overlay names are config section names: `OverlaySlipAngleFrontRear` (default on) and `OverlaySlipAngleRemote` (default off). Debug builds add `OverlayDebug`.
- `util.h` (`HRCHECK`) - used by `Overlay.cpp` and `OverlayDebug.cpp`, all on the main thread. Also included through `Config.h` and `iracing.h` into the test project.
- `TeamTelemetry.h` - consumed by `main.cpp`, both slip overlays, `TeamTelemetry.cpp` and `tests/telemetry_tests.cpp`.
- `iron.vcxproj` - in `slide-guide-overlays.sln` with `xr_layer` and `tests`. The solution builds x64 only.
- `tests/telemetry-tests.vcxproj:78-88` - explicit source list. It stays a console program.
- `Wait-Closed` in `installer/setup.ps1` and `installer/uninstall.ps1` - called for both iRacing and the app; only the app prompt mentions the tray icon.
- `config.json` - read and written through `g_cfg`; the format does not change.

## Conventions (phase 1)

- **Naming**: PascalCase files at the repo root; `module_verb` free functions (`ir_tick`, `team_init`, `panel_start`); `g_` globals, `m_` members; file-local helpers are `static` or in an anonymous namespace.
- **Formatting**: 4 spaces, Allman braces, spaces inside parentheses `f( x )` (the slip overlay header uses `f(x)`), `#pragma once`, LF line endings, ASCII source.
- **Imports**: system headers first, then quoted local headers. In `TeamTelemetry.cpp`, `winsock2.h` comes before `windows.h`.
- **Error handling**: `bool` returns plus one `printf` line; `HRCHECK` only for fatal DirectX calls, never for WebView2 failures.
- **Types**: plain structs with default member initializers; `Microsoft::WRL::ComPtr`; MultiByte character set, so call `W` APIs explicitly.
- **Build**: toolset v145, static CRT, `PICOJSON_USE_RVALUE_REFERENCE=0`. New files are added by hand to `iron.vcxproj` and `.filters`.
- **Testing**: assert-style executable, exit code 0 or 1. No linter or CI.
- **PowerShell**: 5.1, ASCII only, `$ErrorActionPreference = 'Stop'`, no `&&`.
- **Commits**: the phase 1 commit body includes `docs/ideation/management-window/spec-phase-1.md`.

## Risks (phase 1)

**Environment**
- `tests/sim-pc.sh` depends on SSH to `john@skytech.local`. If `BatchMode=yes` fails on host verification, report it rather than disabling the check.

**Threads and shutdown**
- `HRCHECK` calls `exit(1)`, which runs static destructors; a joinable static `std::thread` would call `std::terminate`.
- Dragging an overlay in edit mode runs a modal loop on the main thread, so panel commands wait until the drag ends. Never have the window thread block on the main thread.
- The main loop is paced by `waitForData(16)` in `ir_tick()`, so throttle state publishing by time, not frame count.

**Text and JSON**
- `toWide` in `util.h` widens byte by byte and corrupts UTF-8. Use `MultiByteToWideChar( CP_UTF8, ... )`.
- picojson passes UTF-8 bytes through and does not escape `<`. That is safe only because the page uses `textContent`.

**Config**
- `setBool` throws if the section is missing, so call `getBool` first.
- When `config.json` fails to parse, the changed flag stays set. Phase 1 made the main loop retry once a second. Smoke edits should write complete UTF-8 files without a BOM.
- `telemetry-latency.log` is written to the working directory and triggers a reload about every 30 s while driving. Don't add more writers there.

**Smoke tests**
- The team key is used as raw text bytes, not hex-decoded.
- The app sends its 1 Hz keepalive only when it has a name, so seed `General.team_name`. Its source address is where the fake relay replies.
- Fake packets need `v`, `name`, a strictly increasing `seq`, and complete `slip` and `geom` objects. A teammate counts as driving for 1 s after the last packet.
- With iRacing closed and edit mode off, no overlay window exists in Release.
- The log path in `%TEMP%` is shared by every copy.

**Runner and installer**
- Synced files, including `ui/panel.html` (which reaches the exe only through `app.rc`), must trigger a rebuild.
- `git ls-files -co --exclude-standard` includes any untracked file that isn't ignored, so keep secrets out of the worktree.
- `build-installer.ps1` rejects paths containing spaces.
- `uninstall.ps1` must handle a WebView2 folder in `%LOCALAPPDATA%` without a settings folder in `%APPDATA%`.

**Decision log check (phase 1)**: no contradictions found.
