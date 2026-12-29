# Panel shape and text size: design

**Why:** the text on the panels should be legible whatever the size of the panel. New panels should be shorter and wider, and the black box behind the text should go.

## Approaches

- **A. A text size for monitors and one for VR, with the VR image drawn separately (chosen by John: "a slider for both").** Neither size affects the other. Draws a stack twice while it shows in both places.
- **B. One text size.** Little work, but VR shows a copy of the window, so one size can't suit both, and the text still shrinks with the panel in VR.
- **C. Text size as a share of the panel's height.** No setting, but the text gets smallest exactly where it's hardest to read.

## What the user sees

- **New stacks** are 1000 x 120 (was 800 x 200), and 40 cm wide in VR (was 30). The height in VR follows the shape: 4.8 cm. Saved stacks and layouts keep their size.
- **Two sliders** in Settings, below the zooms: "Text size on monitors, %" and "Text size in VR, %", 50 to 300, default 100, each with a number field. They belong to this PC, not to a layout. No hotkeys.
- 100% is 16 pixels on monitors, as now, and 6.4 mm in VR (now 6 mm for a new stack). Zooming or resizing a panel doesn't change it.
- **No black box** behind the title and the slip readout (`show_readout`). The letters get a thin dark outline instead. The panel's own see-through background stays.
- Text never gets taller than its row: it shrinks to fit. A title that is too wide is cut with an ellipsis, as now.

## How it works

- **Settings:** `General.text_screen` and `General.text_vr`, whole percents, limited when read, like the zooms. Command: `{"cmd":"textSize","where":"screen","value":120}` or `"vr"`, checked by `parsePanelCommand()`.
- **VR image:** its own texture, 2500 pixels per meter of the panel as shown (after the VR zoom), so 16 pixels are always 6.4 mm. At most 4096 on a side; above that, resolution and text pixels go down together. While a key changes the panel's size step by step, the image keeps its own until half a second after the last step, because a new size means new shared textures. It no longer depends on the window's size, so a small zoom on monitors doesn't make VR coarse. The size calculation is pure code with unit tests.
- **Drawing:** samples are added once per update, then the panels are drawn once for each place that shows: window, VR or both. With monitors off, only the VR image is drawn. The base class sets the target, its size and the text size before each (`m_renderTarget`, `m_drawWidth`, `m_textPx`...); clicks on the menu buttons keep using the window's size.
- The shared memory protocol and the VR layer don't change. The layer already handles a texture that changes size.

## Tests

- **Unit:** default sizes, the VR image's size and text pixels (zoom, resize, cap), limits, the new command and state.
- **Smoke:** `zoom` also covers the sliders, saving, and the text's height at two sizes; `vrstacks` checks that the VR texture ignores the window's size and that text sizes stay apart. Cases that expect 800 x 200 for a new stack get the new size.
- **By hand, with a headset:** legibility in VR, and the layer's own time in its log compared with before.

README and CLAUDE.md are updated with it.
