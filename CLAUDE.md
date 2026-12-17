# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

**slide-guide-overlays** is a lightweight Windows overlay application for iRacing that shows a single real-time overlay: front and rear axle slip angles, for understeer/oversteer analysis.

This project is a fork of the original **iRon** by **L. E. Spalt** (https://github.com/lespalt/iRon). The original iRon project provided the foundation overlay system and iRacing SDK integration. Its original overlays (relative, DDU, inputs, standings, cover) and this fork's body slip angle overlay have been removed; they can be recovered from git history (before the `feat/streamline` branch).

The codebase is designed to be small, easy to modify, and free of external dependencies beyond what ships with Windows and iRacing.

## Build System

This project uses Visual Studio 2022 and MSBuild.

**Building the project** (solution is `slide-guide-overlays.sln`; the project file is still named `iron.vcxproj`):
```powershell
# From a Visual Studio Developer PowerShell / Command Prompt (msbuild is not on the plain PATH)
msbuild slide-guide-overlays.sln /p:Configuration=Release /p:Platform=x64
```

There are no tests, linters, or CI. Verifying a change means building and running the exe against a live iRacing session (most overlays only render while DRIVING).

**Build configurations:**
- Debug|x64 - Debug build with debug symbols, MultiThreadedDebug runtime; also enables `OverlayDebug` and appends every session YAML string to `sessionYaml.txt` in the working directory (useful for finding YAML paths to parse)
- Release|x64 - Optimized release build with MultiThreaded runtime, profiling enabled
- Win32 configurations exist in the project but lack `PICOJSON_USE_RVALUE_REFERENCE=0`; use x64

**New source files must be added to `iron.vcxproj`** (and `iron.vcxproj.filters`) by hand — the project does not glob.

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
- Watches config file for changes and reloads settings dynamically

**iRacing SDK Integration (`iracing.cpp/h`)**
- Wraps the iRacing SDK (in `irsdk/` directory) which uses shared memory to communicate with iRacing
- Provides `ir_tick()` function called every frame (~16ms) to refresh telemetry data
- Manages connection status: UNKNOWN → DISCONNECTED → CONNECTED → DRIVING
- Exposes all telemetry variables as `irsdkCVar` objects (e.g., `ir_Speed`, `ir_FuelLevel`)
- Parses YAML session data to build `Session` structure with car/driver information
- Session types: PRACTICE, QUALIFY, RACE

**Configuration System (`Config.cpp/h`)**
- JSON-based configuration stored in `config.json` (created on first use)
- File watcher thread detects changes and triggers reload
- Hierarchical structure: component name → key → value
- Supports bool, int, float, float4 (RGBA colors), string, and string arrays
- Global instance: `g_cfg`

**Overlay Base Class (`Overlay.cpp/h`)**
- Abstract base class for all overlay windows
- Each overlay is a transparent, layered window using DirectX composition
- DirectX pipeline: D3D11 device → DXGI swap chain → D2D1 render target → DComposition visual
- UI edit mode (shift-ctrl-r by default) allows dragging and resizing overlays
- Window positions/sizes saved to config automatically
- Derived classes implement `onUpdate()` for rendering logic

### Overlay Implementations

Each overlay is a class inheriting from `Overlay`:

- **OverlaySlipAngleFrontRear.h** - Front and rear axle slip angles for understeer/oversteer analysis (header-only)
- **OverlayDebug.h/.cpp** - Debug overlay (only instantiated in Debug builds); also defines `dbg()`, so it must stay in the build

Overlays use Direct2D for rendering.

Besides `onUpdate()`, overlays can override `onEnable`/`onDisable`, `onConfigChanged` (re-read `g_cfg` values here, not every frame), `onSessionChanged`, `getDefaultSize`, `hasCustomBackground`, and the `canEnableWhile*` predicates.

The math behind the slip angle overlay is documented in `SLIP_ANGLE_FRONT_REAR.md`.

### Rendering Pipeline

1. Main loop calls `overlay->update()` each frame
2. `Overlay::update()` calls derived class `onUpdate()`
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
6. For a toggle hotkey, touch all four places in `main.cpp`: the `Hotkey` enum, `registerHotkeys()` (both Unregister and Register), the startup `printf` list, and the `WM_HOTKEY` switch. Toggling works by flipping the overlay's `enabled` config key, saving, and calling `handleConfigChange()`.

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
int driverCarIdx = ir_session.driverCarIdx;
const Car& myCar = ir_session.cars[driverCarIdx];
```

### Configuration

Add settings by calling `g_cfg.get*()` methods with defaults:
```cpp
bool enabled = g_cfg.getBool("OverlayName", "enabled", true);
float opacity = g_cfg.getFloat("OverlayName", "opacity", 0.8f);
float4 color = g_cfg.getFloat4("OverlayName", "color", float4(1,1,1,1));
```

The `get*()` calls insert the default into the in-memory JSON when a key is missing, so calling them is how new settings appear in `config.json`. They only reach disk on `g_cfg.save()` (triggered by hotkey toggles and by moving/resizing an overlay), so a fresh install has no `config.json` until then. The file is loaded from and saved to the current working directory. A file watcher thread sets a flag; the main loop reloads and calls `configChanged()` on every overlay. `config.json` is gitignored.

### Hotkeys

Hotkeys are global and use Windows `RegisterHotKey()` API. Format: "modifier-key" where modifier is `ctrl`, `alt`, `shift` and key is a letter or special key name.

Default hotkeys:
- `shift-ctrl-r` - Toggle UI edit mode
- `shift-ctrl-s` - Toggle front/rear slip angle overlay
- `shift-ctrl-]` / `shift-ctrl-[` - Step the slip overlay's `scroll_speed` (pixels per frame, 0.1–8) up / down by `scroll_speed_step` (default 0.05); each press logs the new value to the console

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

### Connection States

Overlays behave differently based on connection status:
- DISCONNECTED - Most overlays disabled, waiting for iRacing
- CONNECTED - iRacing running but not in car
- DRIVING - In car with physics running

Check `canEnableWhileNotDriving()` and `canEnableWhileDisconnected()` in overlay implementations.

### UI Edit Mode

When enabled (shift-ctrl-r), overlays become draggable and resizable. The bottom-right corner is a resize handle. Positions are saved to config on mouse release. When exiting edit mode, iRacing window is automatically brought to foreground.
