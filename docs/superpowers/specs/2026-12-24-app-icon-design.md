# App icon

**Why:** the exe has no icon, so Windows shows its generic one. The icon should bring to mind a GT3 car in a perfect four-wheel drift.

**Goal:** a recognizable icon on the exe, Start menu and desktop shortcuts, Add/Remove Programs entry and console window.

**Non-goals:** an icon on `SlideGuideOverlaysSetup.exe` (IExpress has no option for it), icons on the overlay windows (tool windows, not in the taskbar), in-app branding.

## Approaches

- **A1 (picked):** top-down car at a realistic 19 degree slip angle. Trails alternate blue and orange; less dramatic at small sizes.
- **A2:** the same at 46 degrees. Reads as sideways more strongly, but exaggerated.
- **B:** three-quarter view. Classic drift photo angle, but illegible at 16px and much more drawing.

## Design

- White GT3 car, red stripe and wing endplates, on a dark rounded square. Orange trails from the front tires, blue from the rear, matching the overlay's `front_slip_col` and `rear_slip_col`.
- Two drawings, kept as SVG sources: `icon/app.svg` (full detail) for 48, 64, 128 and 256px, and `icon/app-small.svg` (larger car, no stripe, headlights, vents or mirrors) for 16, 20, 24, 32 and 40px.
- One committed `icon/app.ico` holding all nine sizes, so building the app needs no image tools. The `rsvg-convert` / `magick` commands that regenerate it go in `CLAUDE.md`.
- `app.rc`, one line, embeds the icon as resource 1. Added to `iron.vcxproj` and `iron.vcxproj.filters`.
- No installer change: its shortcuts and uninstall entry already use `<exe>,0`.

## Verification

- `app.ico` contains all nine sizes.
- Release|x64 builds on the sim PC, and the icon extracted from the built exe is the new one.
- Look at the console window and a shortcut on the sim PC.
