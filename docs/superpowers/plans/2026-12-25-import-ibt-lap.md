# Import a lap from an .ibt file Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Save a lap from a chosen `.ibt` file as the reference lap.

**Architecture:** `IbtFile` turns a file into `Lap`s with the existing `LapRecorder`. `LapImport` runs it on a worker thread and holds the state the window shows. The panel thread shows the file picker; the main thread starts imports and saves laps.

**Tech Stack:** C++ (Win32, IFileOpenDialog, picojson), the WebView2 page, PowerShell smoke tests.

**Spec:** `docs/superpowers/specs/2026-12-25-import-ibt-lap-design.md`

## Global Constraints

- Only the main thread touches `g_cfg`, picojson and the lap store; the worker touches none of them.
- The main loop never waits for the picker or the worker, also not on exit.
- The picker must not change the working directory: `config.json` is read from it.
- Names from the file are shown with `textContent` only.
- New sources go into `iron.vcxproj`, `iron.vcxproj.filters` and `tests/telemetry-tests.vcxproj` by hand.

## Review Focus

- A damaged or cut-off file: an error or the laps that are whole, never a crash (Task 1).
- Values that aren't finite: that lap is dropped, because its lap file couldn't be read back (Task 1).
- "Use" from a list that has been replaced by another import: ignored (Task 2).
- Exit while the picker is open or a file is being read: the app ends (Task 3).
- The file's track and car are not the loaded ones: saved to their own file (Task 2).

### Task 1: `IbtFile`

**Files:** create `IbtFile.h`, `IbtFile.cpp`; test `tests/telemetry_tests.cpp`

```cpp
struct IbtLaps { std::string error, driver, track, car; std::vector<Lap> laps; };  // error: for the user; empty = there are laps
IbtLaps ibtReadLaps( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress );  // progress: false stops
```

- [ ] Tests with generated files: laps, times, names, values; every kind of damage; missing variables; no laps; stopping
- [ ] `telemetry-tests.exe --ibt <file>` lists a real file's laps
- [ ] Implement, `tests/sim-pc.sh unit`, commit

### Task 2: `LapImport`, saving, messages

**Files:** create `LapImport.h`, `LapImport.cpp`; modify `ReferenceLap.*`, `PanelMessages.*`; test `tests/telemetry_tests.cpp`

```cpp
// PanelMessages.h
struct PanelImport { int id; std::string status; int percent; std::string file, error, driver, track, car; std::vector<std::string> laps; int fastest, saved; bool saveFailed; };
// commands: {"cmd":"importLap"}  {"cmd":"useImported","import":1,"lap":0}  {"cmd":"closeImport"}
// ReferenceLap.h
bool lapSaveTo( const std::wstring& folder, const Lap& lap );  // as the saved lap for its track and car
bool laps_saveImported( const Lap& lap );
std::string lapTimeText( float seconds, int decimals = 1 );
// LapImport.h
void start( path, geom );  void tick();  void close();  bool use( int import, int lap, save );  const PanelImport& state() const;
```

- [ ] Tests, implement, `tests/sim-pc.sh unit`, commit

### Task 3: Window

**Files:** `ControlPanel.*` (`panel_pickFile()`, `panel_pickedFile( path )`), `main.cpp`, `ui/panel.html`, `tests/smoke.ps1`, `tests/sim-pc.*`, `README.md`, `CLAUDE.md`

- [ ] Smoke case `import`: pick a generated file in the real picker, use a lap, check the lap file; a bad file; exit with the picker open
- [ ] Implement, run `unit` and the smoke cases `import`, `window`, `choices`, `reference`; try a real file; commit, PR
