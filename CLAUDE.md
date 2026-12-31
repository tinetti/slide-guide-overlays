# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

**slide-guide-overlays** is a lightweight Windows overlay application for iRacing that shows front and rear axle slip angles for understeer/oversteer analysis, and other graphs, for the user, teammates and a reference lap. The user arranges them as panels in stacks, each stack an overlay window. Live widgets go between the panels or float: a list of the times in corners, a marker that flashes before each corner, the side of the reference and the time in the current corner.

This project is a fork of the original **iRon** by **L. E. Spalt** (https://github.com/lespalt/iRon). The original iRon project provided the foundation overlay system and iRacing SDK integration. Its original overlays (relative, DDU, inputs, standings, cover) and this fork's body slip angle overlay have been removed; they can be recovered from git history (before the `feat/streamline` branch).

The codebase is designed to be small, easy to modify, and free of external dependencies beyond what ships with Windows and iRacing.

## Build System

This project uses Visual Studio 2022 and MSBuild.

**Building the project** (solution is `slide-guide-overlays.sln`; the project file is still named `iron.vcxproj`):
```powershell
# From a Visual Studio Developer PowerShell / Command Prompt (msbuild is not on the plain PATH)
msbuild slide-guide-overlays.sln /p:Configuration=Release /p:Platform=x64
```

There are no linters or CI. The unit tests cover the team telemetry codec, the layout, saved layouts, layout files and rows (`Layout.h`, `Layouts.h`, `LayoutFile.h`, `Rows.h`, `LapTrace.h`, `StackLayout.h`, `StackShape.h`), gears (`Gear.h`), incidents (`Incidents.h`), the zoom (`Zoom.h`), the text size and the VR image (`TextSize.h`), the opacities (`Opacity.h`), the window's size (`WindowSize.h`), reference laps (`ReferenceLap.h`), recorded sessions (`SessionLog.h`), corners and optimum laps (`OptimumLap.h`), the corner delta, the corner list, corner time and when the corner marker flashes (`CornerDisplay.h`), its bell (`Bell.h`), the corners of the reference and the times in them (`Corners.h`), the side of the reference (`SidePosition.h`) and what shows of it (`SideDisplay.h`), names and colors of drivers (`DriverStrip.h`), laps from `.ibt` and Garage 61 files (`IbtFile.h`, `Garage61File.h`, `LapImport.h`), the VR slots (`VrShared.h`), the VR layer setup (`VrLayerSetup.h`, with scratch registry keys), updates (`Update.h`) and the management window's messages (`tests/telemetry-tests.vcxproj`, also in the solution; it checks the HMAC against `testdata/hmac_vector.txt`, shared with the relay's Rust tests, and the update signature against `testdata/update_vector.txt`, made with `sign-update.sh` and a throwaway key):
```powershell
msbuild tests\telemetry-tests.vcxproj /p:Configuration=Release /p:Platform=x64 && x64\Release\telemetry-tests.exe
```

The page's copy of the rules for dropping a metric is tested on the Mac, with the cases in `testdata/metric_drops.json` that the unit tests use for `dropMetric()`:
```bash
bun test tests/panel-rules.test.js
```

`tests/check.sh` on the Mac shows a list of all checks (unit, installer, Defender scan, the release script's self-test, each smoke case), runs the ones that are ticked and ends with PASS or FAIL. It also takes their names, or `all`. `tests/check-test.sh` tests it with stand-ins; run that after every change to it.

It uses `tests/sim-pc.sh`, which syncs the working tree (not HEAD, never ignored files) to `C:\Users\john\slide-guide-ci` on the Sim PC over SSH, builds it there and returns the result. Runs on the Mac wait for each other, also from other worktrees, so don't check for others first (`SIM_PC` overrides the host):
```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
tests/sim-pc.sh side            # how often the side of the reference is right, on John's recordings there (testdata/side_recordings.txt)
tests/sim-pc.sh smoke all       # every case with one build, also after a failure; ends with FAIL and the cases that failed, or if the cases took over 360 s
tests/sim-pc.sh smoke toggles   # one or more of toggles, status, window, settings, move, palette, stacks, graphs, gear, metrics, lineup, menu, choices, reference, drivers, corners, side, widgets, vrlayer, vrstacks, zoom, layouts, layoutfile, import, coach, update, updateinstall: drives the real window; SMOKE_FORCE_FAIL=1 proves failures are reported
tests/sim-pc.sh installer       # builds the MSI for test versions, and checks its version, exact files and hashes, and that it runs no script
tests/sim-pc.sh scan            # has Defender scan a dev MSI, the exe and the DLL
tests/sim-pc.sh package 2020.1.2   # builds that version's MSI, without tests, and copies it to x64/ here (used by installer/release.sh)
```
The smoke cases (`tests/smoke.ps1`) run as a temporary scheduled task in John's logged-in desktop session with a scratch `config.json`. `stacks`, `graphs`, `gear`, `metrics`, `lineup`, `menu`, `reference`, `drivers`, `corners`, `side`, `widgets`, `layouts`, `import` and `coach` simulate an iRacing session through its shared memory (`FakeSim`; its config needs `$LapsSetting`, or its laps and sessions end up in John's real folders, where the limit for sessions also deletes files; every case fails if the real sessions changed), and `palette`, `gear`, `lineup`, `menu`, `choices`, `reference`, `vrstacks`, `widgets`, `zoom` and `update` use the real mouse. `zoom` also presses real keys. `vrlayer` compares the VR support row with the PC's real registration, checks that nothing is made for VR without the layer, and never clicks its button, because that shows a UAC prompt. Cases with teammates use a simulated relay (`FakeRelay`), which refuses what the real one refuses (`verify()` and `handle()` in `relay/src/lib.rs`; keep them the same). End such a case with `Assert-Relay`. `vrstacks` reads the shared memory that the VR layer reads; nothing tests the layer itself. `reference` and `drivers` drive the laps of `LapPlan`, which differ per corner; the brake says which lap a corner is from. `FakeRelay.DrivePlan()` drives them for a teammate, with a car and incidents; `DriveLap()` sends neither, like older versions. `corners` drives the laps of `CornerPlan`, whose gears change within each corner; `FakeSim.Reset()` is an Active Reset as John's recordings show it. `side` drives a circle (`SidePlan`), the only plan whose heading, speed and position agree; `FakeRelay.DriveSide()` drives it for a teammate, and only there the relay sends a heading. `update` and `updateinstall` run a fake releases page on loopback (`FakeUpdateServer`). `updateinstall` puts an MSI in the package's place that installs nothing and only runs a small program (`TestMsi`), so there is no administrator prompt; it downloads to the real update folder, because the app has no setting for that, and deletes its files. They refuse to start while iRacing or the app is running, and never stop a process they didn't start.

A run with every case, however it was started, fails if the cases take over 360 s together, without the build and the wait for the PC. It ends with `== TOTAL 291 s, limit 360 s`, and `== OVER LIMIT` says that the limit was the reason. A run of single cases has no limit and ends with `== TOTAL 19 s`. `SMOKE_LIMIT=<seconds>` sets the limit of any smoke run.

**Driving time is skipped, not waited for** (`Clock.h/.cpp`, `TestClock` in `smoke.ps1`). `clock_sec()` is real time plus an offset that the test raises in steps of 1/60 s. The app and both simulators take each step, so nothing sees a gap, but nothing is drawn until the end. The app takes the clock from `SLIDE_GUIDE_TEST_CLOCK`, only in a `dev` build. Teammates' data and expiry, the samples of the graphs and laps follow it. The page's state (each 250 ms), VR, the window and the packets' `seq` stay on real time.
- In new cases, never sleep for something that takes driving. `Skip-Time 1.5` skips a fixed time, for example until a curve has scrolled out. `Wait-Skipping` and `Wait-TextSkipping` skip until something is true, for example a lap that counts. They need the case's `$sim`. A few long skips are faster than many short ones, because each ends with about 0.1 s of real time
- Change something, skip, then check. `Wait-Skipping` checks before it skips, so a state from before would pass at once
- Wait in real time (`Wait-Until`, `Wait-Text`) for the app's answer to a click, a window, a file, the mouse, a drawn frame or a rate, and to prove that the app does nothing. After a skip the page can still show the state from before: wait for it before clicking a switch again, or the click changes nothing
- Never skip while a menu is open or during a drag, so never in `menu`
- `Skip-Time` fails the case if the app lost a lap meanwhile

Anything else is verified by building and running the exe against a live iRacing session (most overlays only render while DRIVING).

**Build configurations:**
- Debug|x64 - Debug build with debug symbols, MultiThreadedDebug runtime; also appends every session YAML string to `sessionYaml.txt` in the working directory (useful for finding YAML paths to parse)
- Release|x64 - Optimized release build with MultiThreaded runtime, profiling enabled
- Win32 configurations exist in the project but lack `PICOJSON_USE_RVALUE_REFERENCE=0`; use x64

**Installer:** after building Release|x64, run `installer\build-msi.ps1`. It writes `x64\SlideGuideOverlays.msi` from `installer\package.wxs` and builds nothing itself. It gets WiX 5.0.2 from nuget.org the first time (needs `dotnet`; 5.0.2 is the last version without a maintenance fee). The MSI installs for all users to `%ProgramFiles%\Slide Guide Overlays`, with a Start menu and a desktop shortcut, and removes what the script installer before it left. A first install registers the VR layer by running the app's exe with `--install-vr-layer`; an update keeps the layer and the desktop shortcut as the user left them. Uninstalling removes the layer's registration (`--remove-vr-layer`) and its files, also copies that the script installer renamed to `.old*`, and keeps settings and laps. Since Program Files isn't writable, the app's `chooseConfigFolder()` (`main.cpp`) switches the working directory to `%APPDATA%\SlideGuideOverlays` whenever the starting working directory isn't writable.

- The package must run no scripts: Defender's machine-learning detection flagged the exe (`Sabsik.FL.A!ml`) and the script installer before this one (`Wacatac.C!ml`). Files and package are unsigned, so SmartScreen warns about them
- It is the same for everyone and must never hold the team key, because anyone with it could extract the key and join the relay. Users enter the key in the window
- Never change `UpgradeCode`. Windows Installer allows no four-part versions, so 2026.12.27.1 is 26.12.27001 there; the real version is in the exe and in the package's description
- There is no message while iRacing runs, on purpose: Restart Manager is off because it would offer to close iRacing, and the older check can't read the modules of `iRacingSim64DX11`. iRacing keeps the old layer until its next start
- `RemoveExistingProducts` runs inside the transaction, so a failed update puts the old version back

**Version:** `/p:AppVersion=2026.12.27` (or `2026.12.27.1` for another one on that day; no leading zeros) builds a version into the exe: `appVersion()` (`Version.cpp`) and the `VERSIONINFO` in `app.rc`. Without it the build is `dev`. `build-msi.ps1` takes the version from the exe, and refuses a dev build unless `-AllowDev` is given, because such an app never updates.

**New source files must be added to `iron.vcxproj`** (and `iron.vcxproj.filters`) by hand — the project does not glob.

**App icon:** `app.rc` embeds `icon/app.ico`, which is committed, so building needs no image tools. After editing `icon/app.svg` (48px and up) or `icon/app-small.svg` (40px and below, less detail), regenerate it (needs librsvg and ImageMagick):
```bash
t=$(mktemp -d)
for s in 16 20 24 32 40; do rsvg-convert -w $s icon/app-small.svg -o $t/$s.png; done
for s in 48 64 128 256; do rsvg-convert -w $s icon/app.svg -o $t/$s.png; done
magick $t/{16,20,24,32,40,48,64,128,256}.png icon/app.ico
```

**Important preprocessor definitions:**
- `NOMINMAX` - Prevents Windows min/max macros from interfering
- `_CRT_SECURE_NO_WARNINGS` - Disables security warnings for standard C functions
- `PICOJSON_USE_RVALUE_REFERENCE=0` - Disables rvalue references in picojson for compatibility

## Architecture Overview

### Core Components

**Main Loop (`main.cpp`)**
- Entry point that initializes overlays and runs the main update loop
- Manages global hotkeys for toggling overlays and UI edit mode
- Runs at ~60Hz by default, optional 30Hz performance mode available

**iRacing SDK Integration (`iracing.cpp/h`)**
- Wraps the iRacing SDK (in `irsdk/` directory) which uses shared memory to communicate with iRacing
- Provides `ir_tick()` function called every frame (~16ms) to refresh telemetry data
- Manages connection status: UNKNOWN → DISCONNECTED → CONNECTED → DRIVING
- Exposes all telemetry variables as `irsdkCVar` objects (e.g., `ir_Speed`, `ir_FuelLevel`)
- Parses YAML session data to build the `Session` structure: the track, the user's car and name, and the session's number. Nothing about other cars
- The list of `irsdkCVar`s has every variable, also those that nothing uses, as a reference

**Management window (`ControlPanel.cpp/h`, `PanelMessages.cpp/h`, `ui/panel.html`)**
- The "Slide Guide" window: a WebView2 page (embedded as `RCDATA` by `app.rc`) with a button to hide or show all panels, the layouts (switch, Undo, Export, Import, and under "⋯" New, Duplicate, Rename, Delete), a palette of metrics to drag onto the panels of each stack (add, move, remove) and of live widgets to drag between them, the two teammates, Move & resize, monitors on/off, VR on/off, installing or removing the VR layer, seconds shown, the two zooms, the two text sizes, the four opacities, the size of the corner delta, the text on/off, the rules for corners, where and how fast the marker flashes, its bell on/off and its volume, team name, recording sessions (on/off, folder, space), iRacing/teammate status and Exit, plus a tray icon. Closing it hides it and shuts the web view down (no `msedgewebview2` processes left); opening it recreates the web view
- **Threading rule:** the window runs on its own STA thread. Only the main thread touches `g_cfg`, `ir_session`, team state, overlays and picojson. The threads exchange opaque UTF-8 JSON strings: `panel_poll()` returns commands from the page or tray, `panel_setState()` sends state (built at most 4 times a second, sent when it changes). Post, never send, between them
- Commands are validated by `parsePanelCommand()`. Setting commands do what a hotkey does: set the value, save, `handleConfigChange()`. The panel commands (`addPanel`, `movePanel`, `placePanel`, `removePanel`, `dropMetric`, `setMate`; from the page or a panel's menu) go through `changeLayout()` in `main.cpp`; impossible ones, for example for a panel that is gone, are ignored and logged. `addPanel`, `placePanel` and `dropMetric` with `"at":"new"` also turn Move & resize on. `reference` picks the reference lap's preset (`General.reference`). `useLap` and `useImported` save a lap and, only if that worked, set `General.reference` to `saved`. `vrLayer` (`"install":true` or `false`) registers or removes the VR layer (see VR) and changes no setting either; it's ignored while one is running. `moveResize` and the hotkey share `setUiEdit()` in `main.cpp`. The page doesn't overwrite or rebuild a control while it has focus. The page shows names with `textContent` only, because they arrive over the network
- **Layout commands** (`openLayout`, `newLayout`, `duplicateLayout`, `undoLayout`, `renameLayout`, `deleteLayout`) go through `changeLayouts()` in `main.cpp`. It starts with `keepLayout()`, because a change and a switch can arrive in the same pass. Only Delete asks, and only the page does that. After `undoLayout` only `handleConfigChange()` runs, so windows, curves and the selected stack stay. When another layout was opened, `openPanels()` deletes all stack overlays before `handleConfigChange()` makes new ones: ids are the same in a layout and its copy, and an overlay that stays would keep its curves
- **File dialogs** (`chooseFile()` in `ControlPanel.cpp`) run on the window's thread, one at a time, and close with the app (`WM_PANEL_QUIT`). `PickFor` says what a picked file or folder is for. That thread also reads and writes layout files (a temporary file, then a rename), and passes the text on without parsing it. All must keep `FOS_NOCHANGEDIR`, because `config.json` is read from the working directory
- The page's editor draws each panel with sample curves (`SAMPLE` and `LINES`) in the overlay's default colors; a new graph needs an entry in `GRAPHS` and `LINES`. `drawPlot()` draws what is inside a panel's border, and `drawStrips()` the strips above and below it, with the colors of gears in `GEARS`. The places for strips show only while one is dragged. A drop changes the page's `state` at once and goes back to the app's state after a second if the app refused: for a metric with `dropMetric()`, which must follow the same rules as the one in `Layout.cpp`, and for a panel with `placed()`, which must match `placePanel()` / `splitPanel()`. When a rule for metrics changes, change both `dropMetric()` functions and `testdata/metric_drops.json`; the test finds the page's copy by the `Metric rules` comments. The panels aren't rendered during a drag
- **Window size:** `General.window_w` and `window_h`, the client area at 96 dpi (`WindowSize.h` is the pure part). The main thread reads them once and gives them to `panel_start()`. After the user resized the window, its thread sends a `windowSize` command through the same queue as the page's, and the main loop saves it without `handleConfigChange()`. A size that was cut to fit the screen isn't saved
- Two tabs, Panels (the palette, the editor and the reference lap) and Settings. Only the open one can take the focus, which matters in smoke tests; `click()` and `textContent` work on both
- `ui/panel.html` opened in a normal browser shows sample state, for layout work
- `webview2/` holds the vendored SDK header and x64 loader DLL (1.0.4443.33). The DLL is loaded at run time from the exe's folder, copied to the output folder by `iron.vcxproj`, and must be in `package.wxs`. Without the loader or runtime there is one message box; overlays, hotkeys and the tray icon keep working
- Browser data is in `%LOCALAPPDATA%\SlideGuideOverlays\WebView2`
- The window thread is per-monitor DPI aware; the process isn't, because that would move and resize everyone's overlays

**No console, single instance (`main.cpp`)**
- Windows subsystem with `int main()`; `printf` goes to `%TEMP%\slide-guide-overlays.log`, truncated at each start. Fatal DirectX errors (`HRCHECK`) also show a message box
- A second copy brings up the first one's window and exits (mutex `Local\SlideGuideOverlays`)

**Configuration System (`Config.cpp/h`)**
- JSON-based configuration stored in `config.json` (created on first use)
- `save()` writes `config.json.tmp` and renames it (`saveFile()` in `util.h`, also for laps and layout files). A file that couldn't be read or parsed is renamed to `config.damaged.json` before the first save. A value of the wrong type counts as missing: the getters replace it with the default
- `keepOldFile()`: the next save first copies the file to `config.before-widgets.json` (or `-2`, `-3`..., never over an older copy) and saves nothing if that fails. Whenever a save failed, `notSaved()` has the reason, which the window shows on both tabs until one works. `convertLayout()` asks for it if `needsConversion()` (`Layouts.h`) finds something that older versions show and that is saved in another form. After that save it must find nothing, or each start would make another copy
- Read once, at startup: editing the file while the app runs has no effect, and the next save overwrites the edit. The smoke tests change settings in a running app with the page command `loadSettings` (`Load-Settings`, `Set-Layout`). Code that changes a setting applies it with `handleConfigChange()`. A window that the user moves or resizes is saved by its window procedure (`placedByUser()`: a move saves only the position). When the app places it, nothing is saved (`isPlacing()`). The main loop then calls `applySavedPos()`, which snaps it to whole rows and gives its history the new length
- Hierarchical structure: component name → key → value
- Supports bool, int, float, float4 (RGBA colors), string, and any JSON value (`getValue()` / `setValue()`)
- Global instance: `g_cfg`

**Overlay Base Class (`Overlay.cpp/h`)**
- Abstract base class for all overlay windows
- Each overlay is a transparent, layered window using DirectX composition
- DirectX pipeline: D3D11 device → DXGI swap chain → D2D1 render target → DComposition visual
- UI edit mode, labeled "Move & resize" for users (ctrl-shift-m by default), allows dragging and resizing overlays
- Window positions/sizes saved to config automatically
- Derived classes implement `onUpdate()` for rendering logic
- An overlay with a VR slot (`canShowInVr()`: all of them now) follows the switches of the section `PANELS_SECTION` (`OverlaySlipAngleFrontRear`): `enabled` ("Hide panels"), `monitor_enabled` and `vr_enabled`. `isSwitchedOn()` is its part of the enable rule.

### Overlay Implementations

Each overlay is a class inheriting from `Overlay`. There is one: a stack.

- **OverlaySlipAngleFrontRear.h** - Front and rear axle slip angles for understeer/oversteer analysis (header-only): the stack, with its window, placement, VR, the box and the mouse. What it shows is drawn by its parts, see **Parts**. The user's own data comes from `localRowData()` (irsdk vars, straight from iRacing and also what `sendPacket()` sends; false while the car isn't on track, which draws a neutral sample, or `sampleRowData()` in UI edit mode)
  - **Layout:** `Layout.stacks` in the config: up to 4 stacks with 1 to 5 panels each, and live widgets in them or in stacks of their own. An item of a stack (`Panel`) is a graph panel or a widget (`isWidget()`). There is always at least one panel: `readLayout()` gives a layout without any one stack with the user's slip angle (`orStartLayout()`, saved with the first change), and `removePanel()` refuses the only one. A panel has an `id` (unique in the layout) and metrics: 1 to 5 curves in `front`, the foreground, up to 5 in `back` (older versions read only the first 3 and 2), and up to 5 strips each in `above` and `below`, top to bottom. `metricsOf()` has all four lists, which anything that looks for a metric needs. A metric is a `graph` (an id from `GRAPHS`) and `who` (`me`, `reference`, `mate1` or `mate2`; `cornerDelta` only `me`, see `validMetric()`). `Layout.mates` has the names of the two teammates, empty = nobody yet, never the same one twice. No metric is twice in a panel, and none clash in front (`metricsClash()`: the same graph, or `inputs` with one of its lines). `Layout.h/.cpp` is pure code: `layoutFromJson()` leaves out whatever is invalid, and the operations (`addStack()`, `addPanel()`, `movePanel()`, `placePanel()`, `splitPanel()`, `removePanel()`, `setMate()`...) return false and change nothing when impossible. Always read, change and write the whole layout with `readLayout()` / `writeLayout()`
  - **Live widgets** (`WIDGETS` in `Layout.h`): `cornerList`, `cornerMarkerLeft`, `cornerMarkerRight`, `referenceSide` and `cornerTime`, saved as `{"id":2,"widget":"cornerList","w":320,"h":260}`. Each is in a layout at most once; if it is there, it is on, and there is no other switch. In a stack with panels it has its own width and height, in the middle, and only the zoom applies to it. It doesn't count as one of the 5 panels. **Floating** is a stack with only widgets, which doesn't count as one of the 4 (`canAddStack()`), isn't zoomed and is resized itself (`resizeWidgets()`). A panel dropped on one makes it a stack with panels, which is refused if there are 4; when the last panel of a stack goes, its widgets stay and float. `insertItem()` and `eraseItem()` keep what is in the anchor row where it is; with nothing there, an item next to the one that comes or goes (`keepNeighbor()`). `placeWidget()` is everything that can be done with one but removing, which is `removePanel()`. Count panels with `panelCount()`, never `panels.size()`, and in the page with `panelCount()` too
  - **Parts** (`StackPart.h`): one `StackPart` for each item, kept by its id as long as it is in the stack, so curves stay: `GraphPart.h`, `CornerListPart.h`, `CornerMarkerPart.h`, `ReferenceSidePart.h` or `CornerTimePart.h`. `sample()` runs once in each update, `draw()` only draws, on a `Canvas` and in a `PartRect`. The stack puts its opacity around all of them. A part must not know the stack or other parts. `StackSettings` has the readers of settings that stacks and parts share. A new widget needs an entry in `WIDGETS` and in `WIDGETS` of `panel.html`, a slot in `vrSlotOf()`, and a part in `newPart()`
  - **Metrics:** `dropMetric()` (`Layout.cpp`) is everything that can be done with a metric: add, move, remove, or make a new panel with it. Its `DropResult` says what happened or why not. A metric that clashes in front goes to the back, and a panel whose foreground becomes empty moves up its first background metric, or goes if it has none, together with its strips
  - **Strips** (`isStrip()` in `Rows.h`: `gear` and `cornerDelta`) are only in `above` and `below`, and curves never. `DropAt::StripAbove` and `StripBelow` put one at the outside of that side; every other place refuses it. `layoutFromJson()` moves the strips of older layouts out of `front` and `back` (corner delta above, gears below), and `settleStrips()` gives those of a panel without curves to the one above, or to the next one if it is the first. This is saved with the next change. A new strip needs `isStrip()`, a height in `stripShapes()`, its drawing in `GraphPart::draw()`, and `STRIPS` and `drawStrips()` in `panel.html`
  - **Gear** (`Gear.h`, pure code): a history of whole numbers (`Trace::gears`), never averaged. `gearSections()` gives what the strip shows (a neutral under half a second belongs to the gear before it), and `gearDifferences()` where the panel's second gear, from the top down, isn't the first one, which tints the panel. The first one has the higher strip with the numbers, and at each change a line inside the panel that fades out away from the strip
  - **Corner delta** (`CornerDisplay.h`, pure code): a strip with one section per pass of a corner. `Trace::passes` holds the numbers of `CornerBoard::pass()`, and color and text are looked up when drawing (`delta()`, `cornerOf()`), so the current section changes as a whole. Gray up to 0.05 s, full green or red from 0.3 s, darker gray without a time. The title says why there are no differences (`cornerNote()`). `General.corner_delta_size` (100 to 300, default 100, `readCornerSize()`; whole percents, not part of a layout) is its height, for the window, VR and the page's preview: `cornerStripHeight()`, at 100% the same as `gearStripHeight()`. Its text grows with it, and `cornerTextPx()` makes it smaller in a narrow section, but not smaller than at 100%. `LINES.cornerDelta` in `panel.html` has the same colors
  - **Conversion:** `convertLayout()` (`main.cpp`) turns settings from before panels had several metrics into the new form (`convertOldLayout()`) and saves them. It must run right after the settings are loaded, before any `readLayout()`, which counts old panels as invalid. The first two teammates get the slots; panels for others are left out and named in the log. `convertOldWidgets()`, at the end of `loadLayouts()`, adds the corner list and marker of older settings to the panels in use and to every saved layout, as floating widgets at their old places (`oldWidgets()` and `convertWidgets()` in `Layouts.h`). Then it sets `CornerList.enabled` and `CornerMarker.enabled` to false, so it happens once; nothing else reads those sections. Reference Side was a metric before it was a widget: whenever a layout is read, also from a file, `settleSides()` puts the widget above the first panel that had it, as high as it was there at 100%, or in the panel's place if it had nothing else. Its size was a setting for all, `General.reference_side_size` (missing = 150). `convertOldSideSize()`, after `convertOldWidgets()`, multiplies the height in every layout by it once (`convertSideSize()`) and sets it to 100, which has to stay in the config
  - **Saved layouts** (`Layouts.h/.cpp`, pure code): `Layout.stacks` is the panels in use and is saved with every change. Named copies are in `Layout.saved` (`[{"id":1,"name":"Race","stacks":[...]}]`, at most 20, never none), and `Layout.open` is the id of the open one. `Layout.mates` is one setting for all. `main.cpp` holds them in `g_layouts`, and `setLayouts()` changes them there and in the config. Every change goes into the open copy by itself: `keepChange()` compares it with `Layout.stacks`, and stores what it was before in a `LayoutUndo` (`g_undo`, at most 50 steps, in memory only, emptied when another layout is opened or the settings are read). **Anything new that changes the stacks must call `keepLayout()`** (`main.cpp`) right after it, from the main loop, never from a window procedure, or a drag becomes many steps. VR keys less than a second apart (real time) are one step. `hasUnsaved()` compares the text both would have in the file after reading and writing it again, because the first text of a number can differ from the second ("1.00" and "1"). `loadLayouts()` makes the panels in use and the open layout the same with `settleLayouts()`, without saving, and logs how many damaged ones it left out: usable panels in use win, also over what an older version hadn't saved; without them the open layout is shown; and if `Layout.open` is unknown, they become a layout of their own
  - **Layout files** (`LayoutFile.h/.cpp`, pure code): a `PortableLayout` has a name, the stacks and the size of the screen it was made on, never teammates. `.sglayout` files hold it as `{"slide_guide_layout":2,"name":"Race","screen":[2560,1440],"stacks":[...]}`, at most 64 KB. Form 1, from before strips and live widgets, is still read; raise the number only when older versions can't read the new form. `exportLayout` writes the panels in use. `importLayout` moves the stacks with `centerStacks()` and adds the layout without opening it (`addPortableLayout()` in `main.cpp`). `layoutNote` in the state says what happened, until the next layout command
  - **Stacks:** one overlay instance for each stack. `syncStacks()` (`main.cpp`, called by `handleConfigChange()`) creates and deletes them, only from the main loop. They share the config section `OverlaySlipAngleFrontRear` for everything but position, size and VR placement, which `readPlacement()` / `writePlacement()` keep in the stack's entry. One with panels gets the lowest free VR slot from 0 to 3 and keeps it until it is deleted, so after a start the first stack has slot 0. One with only widgets has the slot of its widgets' lowest (`widgetSlot()`). When a stack changes from one to the other, or lets clicks through and then doesn't, its overlay is deleted and made again, always before new ones are made. A stack with only widgets shows while driving and in Move & resize
  - **Panels:** `GraphPart::draw()` draws one row: its background with round corners (`hasCustomBackground()`: the base class draws none), the three gray lines (`GUIDE_LINES` in `Rows.h`, the same in every panel; `GUIDES` in `panel.html` is a copy), the background metrics, the foreground ones (the first of each on top), the title with all names (`metricName()`), then the border, and outside it the strips, as wide as the area inside the border, so `gearX()` lines them up with the curves (behind them is the same solid background). Everything else but the background and the border is clipped to the area inside the border (`insidePanel()` in `StackLayout.h`) and draws in its coordinates. The look has no settings but `background_col`, whose alpha is ignored: the background and the side box are solid, so only `General.opacity` lets something through. Graphs (`graphValues()`: scale and clamp), the slip angle formula (`slipAngles()`) and samples are pure code in `Rows.h`. `slip` is drawn by `drawSlip()`, in the background only as a fill, the others by `drawMetric()`. With `only_changing_pedals` (default true, a switch in Settings) `throttle` and `brake` have a gap outside 2 to 98% (`pedalIsChanging()`), in front and behind; it is applied when drawing, and `inputs` ignores it. Each panel keeps its histories by graph and `who` (`traceKey()`), so metrics that stay in their panel keep their curves, also when they change between front and back; a teammate slot with another person starts new ones. Mates come from `team_row()` and use their own geometry. The user's own name as a mate shows their data as echoed by the relay (the echo carries only `seq`, so `echoAccept()` matches it to the packet that was sent). A mate who isn't driving keeps a flat row with a dimmed label. When the user's own name changes, the main loop changes it in `Layout.mates` too
  - **Time shown:** `duration_s`, read and written only with `readDuration()` / `writeDuration()`, for every graph whatever its width. A history has 60 samples a second (`durationSamples()`) and spans the panel. `SampleClock` (`Rows.h`) says how many samples an update adds, by the clock, so the time is right at any frame rate; after a pause of over a second it doesn't catch up. `readDuration()` converts the `scroll_speed` of older settings with the first stack's width and removes it
  - **Lined up:** there is no setting for it. Each frame a mate's metric gets the sample of their latest pass at the user's current track position, instead of their latest packet, so every column is the same spot in all panels. `Peer::trace` (`LapTrace.h`) holds a teammate's samples by position; `peerAccept()` feeds it by the sender's clock and clears it when the track changes. It fills in the positions between two samples only if the car can have driven there (by speed: a reset or tow moves in small steps too). `rowSource()` chooses between lined-up and live data and gives the reason, which `sampleMetric()` adds to the title; on pit road, off track, on another track or with an older teammate the metric is live. It starts a new history when it changes between the two. The user's own relayed data is always live
  - **Anchor rule:** a stack saves where one row is (on screen and in VR), and in `top` the row number of its first panel relative to it. The window and VR panel are calculated from that (`StackLayout.h`) and never saved. Adding, moving and removing panels or strips changes only `top` and the panels, never the saved placement. The panel next to which one is added stays put; in the middle of a stack the panels on one side move. The anchor row is the body of panel number `-top`, without its strips. It may be without a panel, and then each missing one counts as a row
  - **Heights** (`StackShape.h`, pure code): strips and widgets make the window higher, never the panels lower. `stackShape()` gives the height of every item and its strips, and its width, for a row's size, the zoom, the size of the corner delta and who shows drivers, and `stackSpan()` where the anchor row is in all of it. The way back from a window is a search (`rowHeightFor()`). `getStack()` holds all of that as `configChanged()` read it, in `m_stack`. There are two shapes: the window's comes from the row as shown, VR's from the saved row, scaled to the image, so the zoom on screen never changes VR. Never calculate a place as a number of rows: use `rowPlaces()` or the `PartRect`
  - **Box:** a stack with a gear or the drivers' names is wider than its panels by `getSideBox()`. `configChanged()` adds it after `stackWindow()`, on the left if it only fits there, `placedByUser()` removes it first, and `addBoxVr()` does the same in VR. It is never saved. The VR image gives it the same share of its width (`m_drawBox`). The code of the stack must use `rowWidth()` and `rowLeft()`, never `m_width` or `m_drawWidth`. In a part, `m_width` is the panel's, and `m_innerWidth` is for everything inside the border
  - **Zoom** (`Zoom.h`, pure code): `General.zoom_screen` and `zoom_vr`, whole percents from 25 to 200, default 100, read with `readZoom()`. It sits between what is saved and what shows, and never changes a saved placement: `configChanged()` zooms the anchor row around the middle of the main screen and then calculates the window, `placedByUser()` calculates back, and `update()` zooms the VR placement when it publishes it. So `m_vrPlacement` and `readPlacement()` / `writePlacement()` always hold saved values. Rows in the window can be lower than `MIN_ROW_HEIGHT`: `minRowHeight()` is the least there, from `getLeastRow()`, because a widget can have another least height. A VR height of 0 follows the saved row, not the window. It isn't part of a layout or a layout file. Floating widgets aren't zoomed
  - **Text size** (`TextSize.h`, pure code): `General.text_screen` and `text_vr`, whole percents from 50 to 300, read with `readTextSize()`. 100% is 16 pixels on screen and 6.4 mm in VR, whatever the zoom or the panel's size; `fitTextPx()` makes it smaller in a row that is too low. Not part of a layout. Text has an outline (`drawOutline()`) and no box. `show_text` (default true) switches the title and the readout off, in both places; gears and drivers' names in the strips and the box always show
  - **Opacity** (`Opacity.h`, pure code): `General.opacity` (10 to 100, default 100, `readOpacity()`) is a Direct2D layer around everything `onUpdate()` draws, for the window and VR, so the marks of Move & resize stay clear. `General.gear_tint` (0 to 100, default 20, `readGearTint()`) is for the tint where two gears differ. `General.slip_fill` (0 to 100, default 75, `readSlipFill()`) is for the area between the lines of a slip angle in the foreground, never the lines or the background. `General.border` (0 to 100, default 90, `readBorder()`) is for the border of every panel. Whole percents, not part of a layout
  - **Drawing twice:** `onSample()` adds the samples, once in each update. `onUpdate()` only draws, for the window, VR or both, and must take the size from `m_drawWidth`, `m_drawHeight` and `m_textPx`; parts take it from the `PartRect` and the `Canvas`. `m_width` and `windowRowHeight()` are always the window's, for the mouse
  - A stack with a mate who is set, in front or back, is also shown when iRacing is connected but the user isn't on track
  - **Incidents** (`Incidents.h`, pure code): `Trace::incidents` has the points that iRacing counted at each sample, and `drawIncidents()` draws a line and a tag for each, once per driver in a panel. They are where the count rose, which is late, and nothing corrects that. The user's and live teammates' come from a count (`IncidentCounter`, which starts over whenever the count isn't known). Lined-up teammates' come from `Peer::incidents` (`IncidentTrace`, by position), as the points between the user's last two positions (`movedFrom()`), because one position alone could be skipped or counted twice. A mark goes when its driver passes it again, but only after half a lap, because a car can roll back over it after a spin. The reference has none. There is no setting for it
  - **Reference lap:** a metric with `who` = `reference` shows `laps_reference()` at the user's position, with the geometry of who drove that part (`lapSourceAt()`), also on pit road. The history restarts when `laps_version()` changes, so two laps are never in one curve. It doesn't count for `canEnableWhileNotDriving()`
  - **Who is quickest:** while `laps_shown()` is `teamOptimum` (`showsDrivers()`), panels with a metric for `reference` have a strip with a color per driver below them, always the lowest, and the short name in the box beside the panel. There is no setting for it. Names, colors and sections are pure code in `DriverStrip.h`, with one `DriverColors` for the whole app; id 0 is the user. A trace keeps driver ids, not indexes into `Lap::sources`, so what is drawn keeps its driver when a lap changes the optimum. `getSideBox()` and the window's height depend on it, so the main loop calls `handleConfigChange()` when `showsDrivers()` changes
  - **Menu button:** three lines in the lower left corner of every panel (`isButton()` / `onButton()`; `windowProc` handles the click in and outside of Move & resize). It opens that panel's menu if the mouse is pressed and released on the same button. `showMenu()` builds it with everything the page can do to a panel, plus the reference lap; entries without a command are disabled. The menu has no rules of its own: `dropEntry()` and `mateMenu()` try each choice on a copy of the layout, and so does `widgetMenu()` for "Live widgets". One that would go to the background instead of the foreground is disabled. It is a snapshot: a command for a panel that is gone by then is ignored. The menu opens on the management window's thread through `panel_showStackMenu()`, because a native menu blocks the thread it runs on and the main loop must keep drawing and sending. Its owner is a hidden window, because an owner comes to the front and the Slide Guide window would cover iRacing. The main thread passes finished `MenuEntry` trees, each choice with its own command (`dropMetricJson()` and the other builders in `PanelMessages.h`), which that thread queues as an opaque string. The people who can be a teammate, in the menu and on the page, come from `peopleEntries()`
- **CornerListPart.h** - The live widget `cornerList`: the corners of the reference lap as a table: number, REF, BEST, AVG and LAST, then LAP (header-only; rows, bars, fit and sample rows are pure code in `CornerDisplay.h`)
  - The bar behind each time says how the corner compares: `cornerBars()` ranks one column of differences to REF, slower ones (red) and faster ones (green) apart, by rank and not by size. Gray up to 0.05 s. The bars have their own colors, dark enough for white text; `cornerColor()` is for the corner delta. LAP has colored text instead
  - AVG is the best 3 of the last 5 clean passes (`cornerAverage()`), or of all if there are fewer. For LAP it is of whole laps in `DriveHistory`, measured by the app
  - Another column: its name in `CORNER_LIST_COLUMNS`, and its time in `cornerListRows()` and `sampleCornerListRows()`. LAST must stay the last one. The text gets smaller unless the default size grows too
  - In Move & resize it has made-up rows if not driving. In the corner the car is in, LAST runs live (`CornerBoard::running()`), without a bar; its last whole pass keeps its place in the ranking, so the other bars stay still. A pass without its start shows the last whole one. A finished lap comes up to 3 s after the line
  - Header and LAP always show. `cornerListFit()` gives the text's size, which follows the widget's; below 12 pixels (75% of the usual size in VR) fewer corners show, around the current one. A reason takes the place of the corners: no reference, no corners, or a reference without times by position
  - `opacity`, `border` and `background_col` apply, as for the panels. The text sizes and `show_text` don't
  - The log has each row when it changes, but not while it runs live: `corner list: 2: 3.50 3.50 3.90 4.10` (REF, BEST, AVG, LAST). The smoke tests read that
- **CornerMarkerPart.h** - The live widgets `cornerMarkerLeft` and `cornerMarkerRight`: the gear for the next corner in a cog, which flashes three times, the last time where the reference lifts, and below it a small number that says which corner it is, beside an arrow (header-only; what shows when is pure code in `CornerDisplay.h`)
  - `CornerMarkers` decides what shows, once for both sides, in the main loop after `corners_tick()`, while a stack with one of them is enabled. It also rings and writes the log, so that is right with any of the two. The parts only draw what it says
  - The number shows on both sides from its place until the third flash ends (`numberAt()`), never between corners or on pit road, because John found it distracting there: green on the side the corner turns to, gray on the other (`numberColor()`). The arrow points where the corner goes on both sides (`cornerIcon()`; without a direction it is a road that turns back). Its place is `CornerMark::place`, twice `corner_border_m` before the lift but not before its straight, or at the corner's first flash if that is earlier (`numberPlaces()`). While a gear shows, the number is that of its corner
  - The gear is the lowest forward one that the reference uses from the lift to the next corner's start (`CornerMark::gear`), "-" if none is known. It flashes only on the side of the turn (`gearFlashesOn()`), without a direction on both. `cornerMarks()` runs again whenever the reference's time changes, because an optimum improves in place
  - `General.corner_marker_at` (`lift` or `brake`, default `lift`; a corner without a brake point uses the lift) and `corner_flash_ms` (100 to 2000, default 333), read with `readAtBrake()` and `readFlashMs()`. They aren't in `CORNER_RULES`, because a change there starts a new pass
  - `General.corner_bell` (default true, read with `readBell()`): a strike with each flash, the third one higher. `corner_bell_volume` (5 to 100, default 50, `readBellVolume()`) is its volume; the page's command for it also rings once. `bellWav()` (`Bell.h`, pure code) calculates the sounds and `bell_ring()` plays them through `PlaySound()`, so there is no file. It rings once for each flash, also with both sides. Nothing rings while no marker shows
  - `cornerFlashes()` gives positions, from the reference's times, so the third flash is at the right spot at any speed. One that would come at or before the third of the corner before is left out. `MarkerTimer` judges driving on by `SessionTime`, like everything about the user's car, and ends a flash by `clock_sec()` (after 0.175 s, sooner if they are less than 292 ms apart, the third after a second, or when another begins), but not before its second update, for the 30 Hz mode
  - It is mostly empty, so a stack with nothing else lets clicks through outside of Move & resize (`isClickThrough()`: a layered window with `WS_EX_TRANSPARENT`). A stack with panels never does, because they need clicks for their menu. That is why the window class has no `CS_OWNDC`
  - `opacity` applies; the text sizes and `show_text` don't. In Move & resize without driving it shows corner 1 to the left, in gear 3
  - A dev build logs each flash, `marker: corner 2, flash 3 at 41.2%, gear 3`, then `bell: high, 50%` (or `low`) if it rings. Also each change of the number, with the car's position: `marker: number 2 at 27.3%` or `marker: no number`
- **ReferenceSidePart.h** - The live widget `referenceSide`: the side of the reference that the user is on, as it is now, without a history (header-only; what shows where is pure code in `SideDisplay.h`)
  - `side_now()`: the middle is the reference's line. White chevrons are on the side where the user's car is (`sidePlace()`, in the middle of that half from 3 m on) and point to where the user has to turn more (`Side::turn`): none under 2 degrees/s, the longest row, half the width, from 20. Without them a dash shows the side. While the position isn't known they are in the middle and the middle line is dimmed
  - A reason takes the place of all that if the reference can't show anything (`lapNote()`). The log has it when it changes, while driving: `reference side: save or import a newer lap`, `finding the position` or `ok`. The smoke tests read that
  - No border, and the solid background of the panels, also in a stack. So `border` doesn't apply
- **CornerTimePart.h** - The live widget `cornerTime`: the number of the corner that the car is in and its live difference to the reference, on the color of the corner delta (header-only; `cornerTimeView()` and `cornerTimeText()` in `CornerDisplay.h` are pure code)
  - The number is at the left and the difference always at the same place, in room for `88 +8.88`. Without a difference only the number shows, on dark gray; without a reference, corners or times the reason (`cornerNote()`); without a pass, for example on pit road, only the dark gray

Overlays use Direct2D for rendering.

Besides `onUpdate()`, overlays can override `onSample`, `onDisable`, `onConfigChanged` (re-read `g_cfg` values here, not every frame), `getDefaultSize`, `hasCustomBackground`, and `canEnableWhileNotDriving`.

The math behind the slip angle overlay is documented in `SLIP_ANGLE_FRONT_REAR.md`.

### VR (OpenXR API layer)

The solution has a second project, `xr_layer/xr_layer.vcxproj` (output `slide-guide-xr-layer.dll`, built into the same `x64\<Config>\` folder as the exe, along with its manifest `XR_APILAYER_slideguide_overlay.json`). It is an implicit OpenXR API layer registered under `HKLM\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit`, so it works with any OpenXR runtime (SteamVR, Oculus/Meta, WMR...). iRacing's native Oculus/OpenVR modes are not supported.

- The exe side is `VrPublisher` (owned by `Overlay`, created when `canShowInVr()` is true and `vr_enabled` is set). In `Overlay::update()`, before `Present`, it copies the image drawn for VR (`prepareVrImage()`: 2500 pixels per meter of the panel as shown, at most 4096 on a side, resized only when the panel has kept its size for half a second, or at once if it has another number of panels or strips) into one of two named, NT-handle-shared D3D11 textures (each with a keyed mutex, key 0), always the one that isn't the latest. It publishes that texture (`latestTex`, then `frameSeq`) only once a D3D11 event query says the copy has finished on the GPU, checked without blocking on the next update. This way iRacing's GPU never waits on the exe's work. It also writes placement plus a heartbeat into the named file mapping described in `VrShared.h`, and prints throughput stats to the log every 30s. Every stack publishes, to its own slot (`getVrSlot()`), with its own textures; the slot is in their names.
- The layer (`xr_layer/layer.cpp`) only activates in processes named `iRacingSim*` with a D3D11 session. In `xrEndFrame` it opens the textures by name on iRacing's device, copies the latest of each slot that is showing into a swapchain of its own (prefers `B8G8R8A8_UNORM_SRGB`) and appends a quad for each in the `LOCAL` reference space, as many as `vrQuadRoom()` allows. What belongs to one slot is in `SlotState`; an error there leaves the other slots alone. It must never stall iRacing's render thread. The keyed mutex is acquired with timeout 0. All slots together may wait 1 ms per frame in `xrWaitSwapchainImage`. An image that isn't ready stays acquired and is retried next frame; never release an image that hasn't been waited on. In double-buffered mode, if `frameSeq` changed while acquiring, the copy is skipped. It hides a slot's quad if its heartbeat is older than 1s (`vrSlotShowing()`). It logs to `%TEMP%\slide-guide-xr-layer.log`, including `multi-stack layer` and the number of slots when it finds the exe, and a stats line every 10s: frames/s, quads per frame, copies, skip reasons, the layer's own time and the runtime's `xrEndFrame` time. It still handles a single-buffered (older) exe, detected by `bufferedGen != textureGen`.
- **Where panels show:** `enabled` (the hotkey, "Hide panels") is for both places, `monitor_enabled` and `vr_enabled` for each. With `monitor_enabled` off the overlay stays enabled and draws for VR, but its window is hidden and `update()` flushes instead of calling `Present`, because nothing takes frames from a hidden window's swap chain. `FramePace` then keeps it at 60 updates a second, since no monitor does. Move & resize always shows the window (`updateOnMonitors()`). With both off the overlays are disabled
- **VR support row** (`VrLayerSetup.h/.cpp`, main thread): the window shows whether the layer is registered (an enabled value under the HKLM key above for our manifest, whose file exists) and installs or removes it by running the app's own exe with `--install-vr-layer` or `--remove-vr-layer`, which asks for administrator rights itself (`vrLayerCommandLine()`; the installer uses the same). `tick()` polls the process each frame, never waits, and reads the registry again when it ends; the exit code isn't used, because the registry says what really happened. "Restart iRacing" shows while the registration differs from what it was when iRacing started. "Show in VR headset" is disabled while the layer isn't registered, but `vr_enabled` keeps its value, and nothing is drawn or published for VR (`Overlay::setVrAvailable()`, `isVrOn()`; the main loop applies a change at once). A `dev` build takes `SLIDE_GUIDE_TEST_VR_LAYER` (`1` or `0`) instead of the registry; the smoke tests set it to `1`, so they don't depend on the PC. A first install registers the layer; updates leave it as the user left it
- The layer DLL has no dependencies beyond kernel32 (it uses iRacing's own D3D device), and must stay that way.
- `VrShared.h` is the protocol. The exe and the DLL loaded into iRacing can be different builds (the DLL is locked while iRacing runs), so only append fields to `VrSharedHeader` and treat 0 as "not set". The mapping has `VR_SHARED_SLOTS` (9) of these headers, 1024 bytes apart, and a fixed size (`VR_SHARED_MAPPING_SIZE`, 12288). Slot 0 is where the only one used to be, so an older layer shows that stack and an older exe leaves the others empty. Bump `VR_SHARED_VERSION` only for incompatible changes.
- **Slots:** 0 to 3 are only for stacks with panels (`vrFreeSlot()`). Each live widget has a fixed one for when it floats (`VR_SLOT_CORNER_LIST` is 4, the corner marker has 5 and 6, `VR_SLOT_REFERENCE_SIDE` is 7 and `VR_SLOT_CORNER_TIME` 8). Versions before had eight slots and 8192 bytes, or four and 4096, and Windows keeps a mapping, with its size, while anyone holds it: also iRacing's layer, after the app was updated. So both sides map what there is with `vrMap()` and never touch a slot beyond that. Every stack with panels still shows then. Floating widgets don't: the log says so once for each, and the window says for example "Restart iRacing to see the corner time in VR", or "corner list and marker" (`VrPublisher::hasSlot()`)
- An older layer can also have a mapping of the full size open, made by the newer app, and shows only the slots that it knows. The app can't see that. After an update that changes the layer, iRacing always has to be started again
- `openxr/` holds the vendored OpenXR SDK headers (release-1.1.65, Apache-2.0).
- Verifying VR changes needs a headset. Without one, the most you can check is that both projects build and that the DLL exports `xrNegotiateLoaderApiLayerInterface`.

### Reference laps (`ReferenceLap.h/.cpp`)

`LapRecorder` finds complete laps in a stream of samples: from line to line in steps that `LapTrace::add()` says continue, off pit road, with at least 95% of the positions known. iRacing publishes the lap time 0.2 to 0.33 s after the line, so a finished lap waits up to 3 s for a `LapLastLapTime` within 0.5 s of the measured time; an unchanged value counts only after 1.5 s (two equal laps). It also records when the car passed each bin (`Lap::at`, scaled to iRacing's lap time) and marks the lap: `Incident` if `PlayerCarMyIncidentCount` changed, `Unknown` if it wasn't known all the time (imports, teammates on older versions), otherwise `Clean`. A lap that looks clean waits `INCIDENT_DELAY` (2.5 s; in real `.ibt` files 6 of 546 incidents came later) after the line, and a change in that time marks both laps. Leaving the car during the wait delivers it as `Unknown`. `add()` returns every timed lap, but only clean ones get into the presets other than the saved lap. The user's recorder is fed each frame by `laps_tick()` (main loop, after `team_tick()`; needs no team key), with `SessionTime` as the clock, and each `Peer` has one, fed by `peerAccept()`.

- `LapStore` holds the laps of the presets (`PRESETS`) for one track (with layout) and car (`CarPath`). `General.reference` is the user's choice. Without one the saved lap is shown if there is one, otherwise the best. A chosen preset without a lap shows the session optimum, or else the best lap; `laps_chosen()` and `laps_shown()` then differ, and the page and the panel's title say so. `offer()` takes a clean lap: best first, because its corners are the borders, then the optimums and the session best. `version()` changes when another lap is shown, not when the shown optimum improves. The log says at which % of the lap the corners start, when that changes. Everything takes the folder, track and car as parameters, so the tests can use it
- **Corners** (`OptimumLap.h/.cpp`, pure): a corner includes the straight after it, because John wants to prioritize exit speed. `cornerBorders()` puts a border `BEFORE_LIFT` (0.5 s) before the end of each full-throttle stretch of the best lap. The line is always a border too, so the straight after it is a part of its own: its time comes from the lap before. `improveOptimum()` takes over every corner in which a clean lap is faster, so the optimum's time never goes up. An optimum is an ordinary `Lap` with `sources`, who drove which bin
- **Session:** iRacing's `SubSessionID`. `.session-best.lap` and `.session-optimum.lap` hold it and are read only for the same number. Without a number (offline testing) they aren't written, and `endSession()` empties the laps when iRacing closes
- **Team presets** (`teamBest`, `teamOptimum`, `mateOptimum`) are only in memory. `peerAccept()` counts each peer's finished laps, `takeNewLaps()` hands each one out once, and `laps_tick()` gives them to `offerTeam()`. `Lap::drivenCar` is the car the teammate drove; `Lap::car` stays the user's own, because files are named by it. `teamOptimum` takes only laps with the user's car, the others any car. `restartTeam()` starts them again from the user's session laps. `mateOptimum` is one optimum per teammate; whose is chosen is in `General.reference_mate`
- **Path:** `RowData::heading` is `YawNorth` (NAN = not known), and `Lap::path` is where the car was in the middle of each bin, from where it crossed the line, added up from heading and speed (`groundVelocity()`). One sample without a heading leaves the whole lap without a path. Start and end are different spots, up to 3 m apart: never close the loop. `improveOptimum()` moves a lap's path into the optimum's coordinates (`alignPath()`) before it takes over corners, so there are real jumps at the joins. One corner from a lap without a path empties the optimum's
- Files: `<track>__<car>.best.lap`, `.saved.lap`, `.optimum.lap` and the two for the session, binary (layout in `ReferenceLap.cpp`; change the magic when it changes). `SGL2` is `SGL1` plus one signed byte per bin with the gear (`GEAR_UNKNOWN` = -128). `SGL3` is `SGL2` plus session, mark, times and sources. `SGL4` is `SGL3` plus whether the path is known, and heading and path per bin. All four are read, only `SGL4` is written; an older app ignores it. An optimum without a path isn't read, so it starts again from new laps; best and saved laps without one stay. Track and car are checked again after reading. Damaged files are ignored and logged, not deleted
- `General.laps_folder` (default empty = `%LOCALAPPDATA%\SlideGuideOverlays\laps`): full path, read when the track or car changes.

**Import from `.ibt` files:** `ibtReadLaps()` (`IbtFile.h/.cpp`) turns a file into `Lap`s with `LapRecorder`, so the rules are those of live laps. It reads by file size, because iRacing fills in the row count only when it closes the file. It uses no config, window or session, so any thread can call it. `LapImport` runs it on a detached thread (a read can hang, which must not block exit) and holds the `PanelImport` state the page shows. The picker runs on the management window's thread (`panel_pickFile()` / `panel_pickedFile()`). `laps_saveImported()` saves for the file's own track and car, also when others are loaded. `telemetry-tests.exe --ibt <file>...` lists the laps in real files. `Gear` and `YawNorth` are optional, like `LapDeltaToBestLap`. `ibtReadRows()` also gives every row with the true position, for `--side`.

**Import from Garage 61 files:** `garage61ReadLap()` (`Garage61File.h/.cpp`) reads a `.csv` export into the same result, with one lap; `LapImport` chooses the reader by extension. It doesn't use `LapRecorder`, because the file starts and ends at the line and has no lap time or clock (60 rows a second, from which `Lap::at` is calculated; laps imported by older versions have none). Driver, car, track and lap time come from the file name. Track and car are display names there, so the lap has none until "Use": the main loop then fills in the session's `trackName` and `carPath`. `buildPanelState()` compares the display names (`garage61SameName()`); a difference only warns. `useImported` must name the session the page showed (`PanelImport::session`), or it is ignored and logged. It is the app's only file built as C++17, for `std::from_chars`. `telemetry-tests.exe --csv <file>...` shows real files; never commit one, because it is another driver's data. The `Gear` column is optional; a cell that isn't a number makes the file unreadable, and a number that isn't a gear is unknown.

### Corners of the reference (`Corners.h/.cpp`)

The corners that the user sees, with times. They have nothing to do with `cornerBorders()`, whose fixed values the optimum laps depend on; both use `fullThrottleStretches()`, which goes around the line only for these.

- **Rules:** `General.corner_full_ms` (100 to 5000, default 1000), `corner_off_ms` (50 to 2000, default 300) and `corner_border_m` (0 to 200, default 30), in the table `CORNER_RULES` and read with `corners_readRules()`. A lift of at least `off` after at least `full` at full throttle (95%) is a corner, which starts `border` meters before it, but not before its straight. The meters come from the lap's speed and times, because the app doesn't know the track's length. Corners are numbered by their lifts from the line, and the last one goes over it. Unknown positions count like the last known one before them
- **Active Reset** (65 of them in John's `.ibt` files): `LapDistPct` jumps from one row to the next, back or forward, with full speed at once. `SessionTime`, `IsOnTrack` and the incident count go on as if nothing happened. An incident from before can be counted up to 0.1 s after it
- `DriveHistory` keeps when the user passed each bin in this session, in pieces from a break or the line to the next one (at most 500). A break is anything `droveOn()` (`LapTrace.h`) refuses, pit road, or not driving. So `passes()` can cut it at any corners, and BEST and LAST survive another reference. A pass is clean only `INCIDENT_DELAY` after its end, or at a break before that
- Shown by the corner delta, the corner list, corner time and the corner marker, see Overlay Implementations
- `CornerBoard` has the corners, what the marker shows for each (`marks()`), the reference's, best clean, average and last time in each, and the live difference of the pass in progress. Passes are numbered through the app's run, and their differences stay, also when the reference changes. A pass without its start has none, nor does any if the reference has no times by position (`hasTimes()`). It keeps no `Lap*`: a shown optimum improves in place, which it notices by the lap's time
- `corners_tick()` runs right after `laps_tick()`. The log says where corners start when that changes: `corners: 3, at 2.3% 34.1% 65.9%`

### Side of the reference (`SidePosition.h/.cpp`)

How far left or right the reference is of the user's car (`side_now()`), and how much more the user has to turn (`Side::turn`, degrees/s, right is positive): the reference's yaw rate at this position, scaled to the user's speed, less the user's, plus what takes away the difference in heading in half a second (`CATCH_UP`). It is smoothed over 0.1 s and needs no position. iRacing writes latitude and longitude only to `.ibt` files, so the position is estimated. Shown by the live widget `referenceSide`, see Overlay Implementations.

- Heading and speed added up give the driven path, except for where it began. At the same `LapDistPct` two cars are level, so what is between them along the track is an error. A small Kalman filter takes that out of the start (`m_start`). Each corner turns the direction, which makes both of its numbers known; on the first straight nothing is. `Side::known` is false until the error sideways is below 1 m
- A break (`droveOn()`), pit road or a sample without a heading starts again. At the line only the uncertainty grows, because the reference's end is another spot than its start
- **Another reference** is aligned to the one before with `alignPath()`, so the estimate goes on. After one without a path or for another track it starts again
- **Active Reset:** if the user drove at the same position, speed and heading before in this session (the last hour), the car is at that spot, and the offset is known at once. Not below 5 m/s, and not after pit road or a missing sample, where it can be on another line
- A join of an optimum is found by its jump (`directionAt()`), not by `Lap::source`, because two laps of one driver have the same source
- `telemetry-tests.exe --side <list> <folder>` measures it against the true positions, for a lap, a teammate's lap (sent through packets, 20 Hz with 5% lost, one recording after the other, because `encodePacket()` isn't thread-safe) and an optimum. A case fails under 95% right (over 1 m away), under 75% shown, under 30 s, or if a recording is missing. It also prints how often there would be chevrons, without judging it. In the list `pair|driven|reference` and `optimum|driven|reference|...`; with the driven one among the references its complete laps don't count
- `side_tick()` runs right after `laps_tick()`

### Recorded sessions (`SessionLog.h/.cpp`)

With `General.record_sessions` (default false, a switch in Settings) the app writes the user's own driving to one file per session, for the AI coach. Nothing in the app reads them yet. `sessions_tick()` (main loop, after `laps_tick()`) takes each new `SessionTime` while the car is on track with a known position. Pit road is marked; a gap in time shows everything else.

- **Files:** `<local time>__<track>__<car>.sgsession`, but only the head counts, not the name: `SGS1`, session number, start, geometry, track, car and display names, then 28 bytes per sample (layout in `SessionLog.cpp`; change the magic when it changes). `sessionRead()` ignores a last sample that is cut off, and adds an offset where the time or the session part (`SessionNum`) starts again, so `t` always increases, there by at least 10 s
- **Which file:** a session with a number (`SubSessionID`) continues its newest file for the same track and car, also after a restart, and a partial last sample is cut off first. Without a number (offline testing) there is a new file for every start of the app, connection to iRacing and time the switch is turned on
- **Limit:** `General.sessions_max_gb` (0 to 10000, 0 = none; anything else counts as 2, the default). When a file is opened, each 50 MB, and with the first samples after the limit changed, `sessionsTrimBytes()` deletes the sessions that were written to longest ago, never the current one. The user can pick a folder with other files, so only files directly in it with our extension and head are counted or deleted
- **Threading:** the folder (`General.sessions_folder`, empty = `%LOCALAPPDATA%\SlideGuideOverlays\sessions`) can be on a slow or missing drive, so the main loop never touches it. `SessionRecorder` queues samples for a thread that writes once a second (`SessionWriter`). If that fails, it tries again every 10 s, keeps the last 5 minutes and gives a reason, which Settings shows. When a drive that was gone is back, it goes on with the same file; a file or folder that was deleted starts again. The thread shares its `State` and can outlive everything else: at exit it gets 2 s. Never hold its mutex during anything with files
- What the window shows comes from what the thread published. It measures the folder once at the start and after each change, also while recording is off

### Updates (`Update.h/.cpp`)

Once per start, and each time the user clicks Update (`checkUpdate`), `Updater` downloads `update-msi.signed` from the latest GitHub release on a detached thread (WinHTTP; the thread only fetches bytes) and checks it in `tick()` on the main thread. A newer version shows in the window (`PanelUpdate`) and the tray menu (`panel_setTrayUpdate()`). Every start logs exactly one line, which the smoke test waits for: `update: <version> is available`, `update: up to date`, `update: check failed: <why>` or `update: not checking: <why>`.

- `update-msi.signed`: the signature (r and s as 128 hex characters), a newline, then the JSON with the package's version, size and SHA-256. ECDSA P-256 over the exact bytes of that JSON. `parseSignedUpdate()` checks the signature before it parses anything
- `installer/sign-update.sh <key.pem> <package> <version>` writes it, and `--public-key <key.pem>` prints the public half for `UPDATE_PUBLIC_KEY` in `Update.cpp`. That constant is all zeros until there is a real key, and such a build never checks. Never print, copy or commit a private key
- `updateSource()` decides where to look. Only a `dev` build takes `SLIDE_GUIDE_TEST_VERSION`, `SLIDE_GUIDE_TEST_UPDATE_URL` (may be http) and `SLIDE_GUIDE_TEST_UPDATE_KEY`, and only all three together. A versioned build must never accept them: the update will run with administrator rights. A dev build without them doesn't check
- `General.check_updates` (default true, read once at startup) switches the check at the start off, not the button. There is no switch in the window on purpose
- **The Update button** always checks first, also while iRacing runs. A check that the user asked for always shows its result (`current`, `unchecked` with the reason, or `available`); the one at the start shows only a newer version. `PanelUpdate::checks` counts the asked ones, so the page knows that its click was answered even if the state looks the same. For a newer version the page asks, unless iRacing runs

**Installing:** the question's Update button sends `installUpdate` with the version that was confirmed. It is ignored while iRacing runs, or if that isn't the version last found. `Updater::install()` downloads `<base>/download/v<version>/SlideGuideOverlays.msi` on a detached thread to `%LOCALAPPDATA%\SlideGuideOverlays\update` (deleted at each start; never the settings folder). The address comes from the signed version only, so never put one in the manifest. `openPackage()` checks size and SHA-256 through a handle that lets nobody write, replace or delete the file, and it stays open until the package is installed: never check one handle and start from another. The main loop calls `startPackage()` each frame. Unless iRacing was started meanwhile, it starts the updater, and the app exits. Failures show in the window (`PanelUpdate::error`), and it can be tried again.

The updater is a copy of the app's exe in the update folder (`slide-guide-updater.exe`), because Windows Installer replaces the app's own files. It inherits the package's handle. `updateCommandLine()` waits until the app has ended, runs `msiexec /i <package> /passive /norestart`, which asks for administrator rights by itself, and starts the app again whatever happened. It never has administrator rights. The next start that finds it closed deletes it.

Version 2026.12.27 reads `update.signed` and can only start an exe. Releases no longer have that file, so its users get no offer and need one manual install.

### Releases (`installer/release.sh`, on the Mac)

Run the checks you want with `tests/check.sh`, then `installer/release.sh` on a clean, pushed `main`. It publishes at once: it runs no tests and asks nothing. It picks the version (today, then `.1`, `.2`...), has the Sim PC build the package (`tests/sim-pc.sh package`), signs exactly that file and publishes it with `update-msi.signed` as a GitHub release. The release stays a draft, which the app doesn't see, until both files are uploaded. If that fails, it prints the command that deletes the draft. A bad release is fixed by publishing a newer one. `installer/release.sh --self-test` tries all of it on temporary repositories with stand-ins for `gh` and the Sim PC; run it after every change to the script. **Claude may run it when John asks for a release, and only then. Only John creates the key.**

- The package is public. `package.wxs` names every file in it. The `installer` check fails if there are others than in `Test-Msi` (`tests/sim-pc.ps1`), so run it after changing `package.wxs`
- **The key**, once: `mkdir -p ~/.config/slide-guide && (umask 077; openssl ecparam -name prime256v1 -genkey -noout -out ~/.config/slide-guide/update-key.pem)`, which gives it mode 0600. Back it up. Put the output of `installer/sign-update.sh --public-key ~/.config/slide-guide/update-key.pem` in `UPDATE_PUBLIC_KEY` in `Update.cpp`. If the key is lost, everyone needs one manual install of a version with a new one. `SLIDE_GUIDE_UPDATE_KEY` overrides the path
- **The first release with the MSI:** publish it and install it by hand on the Sim PC. Publish a second one and update to it with one click. Then publish one more, or install the first again, and decline the administrator prompt once: the old version must start again. After that, send the MSI to Austin and Pauly
- **The Google Drive copy:** `installer\publish.ps1 -Version <version>` on Windows, in a clone with the tag `v<version>` checked out. It refuses a version that isn't published. It builds again, so it has the same code as the release but isn't the same file

### Team telemetry (`TeamTelemetry.h/.cpp`)

Sends this PC's slip inputs to a UDP relay (`relay/`, Rust; wire format in `docs/ideation/team-telemetry-relay/spec-phase-1.md`) and receives teammates'. Each datagram is a 32-byte HMAC-SHA256 tag (BCrypt) over a picojson body, at most 1200 bytes. `main.cpp` calls `team_init()` at startup and on every config change, `team_tick(status, version)` (the version from `updateSource()`) right after `ir_tick()` (non-blocking socket: drains received packets; sends at 20 Hz while DRIVING, 1 Hz keepalive otherwise so the relay keeps the NAT mapping) and `team_shutdown()` on exit. No threads.

- `General.team_key` (default empty = module off, no socket): shared team key; never print it. Entered in the window (Settings), which only sends it to the app: the state says just `teamSetUp`. Log a window command with `loggedCommand()`, which hides a mistyped key too
- `General.team_name` (default empty): name sent to teammates; empty = the local user's iRacing name (the `DriverInfo:Drivers` entry whose `UserID` is `DriverUserID`, converted from CP-1252 to UTF-8), then `iracing_name`, then `User <id>`. Cut to 32 characters
- `General.iracing_name`: written by `team_tick()`, the last iRacing name seen. iRacing gives the name only while the user is listed as a driver, and teammates' rows find people by name, so it must not change to `User <id>` in between. Not written while `config.json` has changes that aren't loaded
- `General.relay_host` / `General.relay_port` (default `slideguide.tinetti.net` / `47800`; LAN clients need split DNS for that name, since the owner's router has no NAT hairpinning)
- Every 30 s while DRIVING: `team: hz=... sent=... echoes=... p95_ms=... peers=...` in the log, also appended to `telemetry-latency.log` (working directory) when there were echoes. p95 is the relay echo round trip
- Packets have two optional objects, only while driving: `inputs` (`throttle`, `brake`, `lat`, `lon`, `delta` when iRacing has a valid one, `gear` when it is known: -1 = reverse, 0 = neutral, and `heading` when it is known: `YawNorth` in rad, -7 to 7) and `lap` (`pct`, `track`, `last`, `pit`, `car` with 1 to 64 printable ASCII characters, and `inc`, the incident count from 0 to 100000). An unknown or malformed `car` or `inc` is left out alone, and laps without them don't count in the team presets. Older versions don't send them: `RowData::extra` and `LapPos::valid` are then false. A malformed one is ignored and the packet stays valid. A malformed gear or heading counts as not sent and doesn't change `extra`, which covers neither. A lap with one packet without a heading has no path. `lap` is what teammates' rows are lined up by
- Versions up to 2026.12.29 also sent packets with `share` and `got`, and `"shares":true` in telemetry: such packets are dropped and the flag is ignored, so never use these names for something else
- `app` is the sender's version or `dev`, in every packet that isn't an echo, driving or not. Anything else is read as not sent (`Packet::app` empty), like older versions, which don't send it. `outdatedPeers()` compares it with the version from `updateSource()`, and the window names the teammates who are behind. A `dev` build lists nobody and is never listed

Note that this repo's `picojson.h` is patched to write non-integral numbers with 2 decimals (`picojson::fractional_format()`); `encodeBody` switches it to `%.9g` while serializing a packet so slip inputs keep full float precision. It is also patched to count objects, not only arrays, in its nesting limit of 100: without that, a small layout file from someone else could overflow the stack.

### Rendering Pipeline

1. Main loop calls `overlay->update()` each frame
2. `Overlay::update()` calls derived class `onSample()` once, then `onUpdate()` for the window, for VR or for both
3. Derived class uses Direct2D APIs to draw to `m_renderTarget`
4. Swap chain presents the frame
5. DComposition composites overlay onto screen

Direct2D resources managed by base Overlay class:
- `m_d2dFactory` - Factory for creating D2D resources
- `m_renderTarget` - Target for drawing operations
- `m_brush` - Reusable solid color brush
- `m_dwriteFactory` - Factory for text rendering

### Utility Functions (`util.h`)

Header-only utilities including:
- `float2`, `float4` - Vector types for coordinates and colors
- `parseHotkey()` - Parses hotkey strings like "ctrl-space"
- Text rendering helpers
- Color conversion utilities

### Dependencies

**Included in repository:**
- `irsdk/` - iRacing SDK for telemetry access
- `picojson.h` - Header-only JSON parser
- `webview2/` - WebView2 SDK header and loader DLL for the management window

**Windows system libraries:**
- DirectX (d3d11, d2d1, dxgi, dwrite, dcomp) - Graphics and windowing
- dwmapi - Desktop Window Manager
- Standard Win32 libraries

## Common Development Tasks

### Adding a New Overlay

1. Create `OverlayYourName.h` based on an existing overlay
2. Inherit from `Overlay` class
3. Override `onUpdate()` to implement rendering
4. Add the header to `iron.vcxproj` / `iron.vcxproj.filters`
5. Instantiate in `main.cpp` and add to `overlays` vector
6. To show it in VR, give it one of the slots from 4 on in `VrShared.h` and override `getVrSlot()`. The switches for all panels and the keys for VR then apply to it too. A switch of its own needs `isSwitchedOn()`, a name in `parsePanelCommand()` (`toggle`) and an entry in the state's `overlays`. One that is empty at times needs `isClickThrough()`. But first consider a live widget (**Live widgets** above), which needs none of this
7. For a toggle hotkey, touch all four places in `main.cpp`: the `Hotkey` enum, `registerHotkeys()` (both Unregister and Register), the startup `printf` list, and the `WM_HOTKEY` switch. Toggling works by flipping the overlay's `enabled` config key, saving, and calling `handleConfigChange()`.

### Accessing Telemetry Data

All iRacing telemetry is accessed via `irsdkCVar` objects declared in `iracing.h`:

```cpp
float speed = ir_Speed.getFloat();
int gear = ir_Gear.getInt();
bool onTrack = ir_IsOnTrackCar.getBool();
```

Array telemetry (per-car data) uses index parameter:
```cpp
float carSpeed = ir_CarIdxSpeed.getFloat(carIdx);
int carPosition = ir_CarIdxPosition.getInt(carIdx);
```

Session-level data is in the `ir_session` global struct:
```cpp
std::string track = ir_session.trackName;   // empty while unknown
std::string car = ir_session.carPath;       // the user's
```

### Configuration

Add settings by calling `g_cfg.get*()` methods with defaults:
```cpp
bool enabled = g_cfg.getBool("OverlayName", "enabled", true);
float opacity = g_cfg.getFloat("OverlayName", "opacity", 0.8f);
float4 color = g_cfg.getFloat4("OverlayName", "color", float4(1,1,1,1));
```

The `get*()` calls insert the default into the in-memory JSON when a key is missing, so calling them is how new settings appear in `config.json`. They only reach disk on `g_cfg.save()` (triggered by hotkey toggles and by moving/resizing an overlay), so a fresh install has no `config.json` until then. The file is loaded from and saved to the current working directory (`%APPDATA%\SlideGuideOverlays` if the starting one isn't writable, e.g. Program Files). It is read once, at startup. `config.json` is gitignored.

### Hotkeys

Hotkeys are global and use Windows `RegisterHotKey()` API. Format: "modifier-key" where modifier is `ctrl`, `alt`, `shift` and key is a letter or special key name.

Default hotkeys:
- `ctrl-shift-m` - Toggle UI edit mode ("Move & resize", also a button in the window; config key `General.ui_edit_hotkey`)
- `shift-ctrl-s` - Toggle all panels
- `ctrl-shift-w` - Exit the app (`General.exit_hotkey`); saves pending VR panel nudges first, then deletes the overlays so the VR panel is hidden
- While UI edit mode is on (only then, since they're global and would steal arrows from iRacing): `ctrl-shift-n` (`General.vr_select_hotkey`) selects the next stack for the other keys, in the order of the layout (`selectable()` in `main.cpp`), arrows move it in VR, ctrl-up/down move it away/closer, shift-left/right change its width (`vr_width`), shift-up/down its height (`vr_height`; 0 = follow window aspect, pinned on the first resize), shift-ctrl-up/down its tilt (`vr_pitch`, ±90°), shift-ctrl-left/right its horizontal turn (`vr_yaw`, ±90°, right = face turns right). Both rotation steps are `General.vr_rotate_step` degrees. These are the `VrNudgeKeys` table in `main.cpp`, registered by `registerUiEditHotkeys()` with ids from `Hotkey::VrFirst`. Nudges change only the in-memory config, which is saved once on leaving edit mode, not on every key press.
- Also only in UI edit mode: ctrl and + or - (`VK_OEM_PLUS` / `VK_OEM_MINUS` or the number pad) zoom all stacks on screen by 5%, with shift in VR (`ZoomKeys` in `main.cpp`, ids from `Hotkey::ZoomFirst`). They are fixed, because `parseHotkey()` takes + and - as separators. Saved on leaving edit mode, like the nudges
- `shift-ctrl-]` / `shift-ctrl-[` - Show less / more time (`duration_s`, 1–120, default 40) by `duration_step_s` (default 2); each press writes the new value to the log

Punctuation keys are mapped through `VkKeyScanA`, so they follow the active keyboard layout.

## Code Style Notes

- Header guards use `#pragma once`
- COM objects managed with `Microsoft::WRL::ComPtr`
- Error handling uses `HRCHECK()` macro for DirectX HRESULTs
- Minimal use of STL (mostly std::string, std::vector)
- Direct2D colors are `float4` with RGBA in 0-1 range
- Coordinates are in pixels, colors in 0-1 float range
- Windows message loop uses `PeekMessage()` for non-blocking updates

## Important Implementation Details

### Performance Mode

The app has an optional 30Hz mode (`performance_mode_30hz` config) that updates half the overlays on alternating frames to reduce GPU load.

The process runs at normal priority. `General.high_priority` (default false, read once at startup) restores iRon's old `HIGH_PRIORITY_CLASS`, which competes with iRacing for CPU in VR.

### Connection States

Overlays behave differently based on connection status:
- DISCONNECTED - Overlays disabled, waiting for iRacing
- CONNECTED - iRacing running but not in car
- DRIVING - In car with physics running

Check `canEnableWhileNotDriving()` in overlay implementations.

### UI Edit Mode

When enabled (ctrl-shift-m or the window's button), overlays become draggable and resizable. The bottom-right corner is a resize handle. Every overlay that is switched on is shown, whatever the connection state: edit mode is part of the enable rule in `handleConfigChange()`. Without live data the slip overlays draw `sampleSlipInputs()`; their history is cleared when switching between sample and other data. When exiting edit mode, iRacing window is automatically brought to foreground.
