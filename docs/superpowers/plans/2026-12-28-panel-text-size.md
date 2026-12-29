# Panel shape and text size: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Shorter, wider new panels, and text without a black box whose size has its own slider for monitors and for VR.

**Architecture:** `TextSize.h` holds the pure rules. `Overlay::update()` takes samples once (`onSample()`), then draws (`onUpdate()`) for each place that shows: into the window's back buffer and into a texture for VR with its own size.

**Tech stack:** C++14, Direct2D, DirectWrite, D3D11, WebView2 page. No new dependencies.

**Spec:** `docs/superpowers/specs/2026-12-28-panel-text-size-design.md`

## Global constraints

- New stacks 1000 x 120, VR width 0.4 m. Text 50 to 300%, default 100 = 16 px on monitors, 6.4 mm in VR. VR image 2500 px/m, at most 4096 on a side.
- `VrShared.h` and `xr_layer/` don't change. Saved stacks keep their size.
- Config keys `General.text_screen`, `General.text_vr`. Command `textSize`. State `textScreen`, `textVr`.

## Review focus

- Holding a VR resize key must not recreate the shared textures on every step: the image keeps its size until the wanted one has been the same for 500 ms, and the text size is right meanwhile (unit test, Task 1).
- A row lower than its text: the text shrinks (unit test, Task 1).
- A huge VR panel stays within 4096 with the text in proportion (unit test, Task 1).
- `text_screen` edited by hand to nonsense: limited, or 100 if it isn't a number (unit test for the limit, smoke for the setting).
- Monitors off, VR on: samples still advance once per update (smoke `vrstacks`, frames keep coming).

### Task 1: Rules, defaults, command

**Files:** create `TextSize.h`; modify `Layout.h`, `VrPublisher.h`, `PanelMessages.h/.cpp`, `iron.vcxproj(.filters)`; test `tests/telemetry_tests.cpp`.

**Produces:** `limitTextSize(double) -> int`; `fitTextPx(float px, float rowH) -> float`; `struct VrImageSize { int w, h; }`; `vrImageSize(float widthM, float heightM, int rows) -> VrImageSize`; `vrTextPx(int imageW, float widthM, int percent) -> float`; `struct VrImageSettle { VrImageSize due(double nowMs, VrImageSize wanted); }`; `PanelCommand::TextSize` with `textVr`, `textSize`; `PanelState::textScreen`, `textVr`.

- [ ] Tests for all of these and the new default sizes; run `tests/sim-pc.sh unit`, see it fail
- [ ] Implement, run again, passes; commit

### Task 2: Drawing

**Files:** modify `Overlay.h/.cpp`, `OverlaySlipAngleFrontRear.h`, `main.cpp`.

- [ ] `onSample()` once per update; `onUpdate()` per place with `m_drawWidth`, `m_drawHeight`, `m_textPx` and `m_renderTarget` set for it
- [ ] Title and readout without a box, outlined, in the size of the place
- [ ] `readTextSize()` / `writeTextSize()`, the command and state in `main.cpp`; build passes; commit

### Task 3: Page, smoke tests, documentation

**Files:** modify `ui/panel.html`, `tests/smoke.ps1`, `README.md`, `CLAUDE.md`.

- [ ] Smoke first: new default sizes; `zoom` covers sliders, limits, saving, restart, text height at 100 and 200%; `vrstacks` checks the VR texture's size, which ignores the window's
- [ ] The two sliders; documentation
- [ ] `tests/sim-pc.sh unit`, `bun test tests/panel-rules.test.js`, `tests/sim-pc.sh smoke all`; a fresh review; pull request
