# Panel layers: handoff

Status on 2026-12-27: the ideation interview is paused. There is no contract, no spec and no code.
John is reworking the look of the slip angle graph first; see "The new slip graph".

## The request

> I want to be able to select multiple metrics for each panel. I want "layers" within a panel, so I can e.g. see my best lap's slip angles behind my current/live data.

## Decided by John

- One concept covers both wishes: a panel has layers, and a layer is one graph for one driver (me, a teammate or the reference lap).
- Every panel has **two layers**, front and back.
- It must be possible to have, for example:
  - slip angle above the reference lap's slip angle
  - slip angle above my other inputs
  - slip angle above a teammate's slip angle
- Any mix of drivers may share a panel. This reverses "Two drivers on one graph" being out of scope in `docs/ideation/telemetry-rows/contract.md`.
- The user's own panel is fully selectable, like the others.
- Layout is a separate project. This one assumes a generic panel that can be placed anywhere, and configures only what the panel shows.

## Assumed, not confirmed

- The back layer can be off; the front layer can't.
- The reference lap stays the one that exists today: the saved lap, or else the best lap.
- Back layers of teammates and the reference lap are lined up by track position, as today's rows are.
- Both layers use the full height of the panel, each on its own scale.
- Layers can be set in the Slide Guide window and in the overlay's menu.

## Open

1. **Back layer style.** Not chosen. John asked for variations of faded lines, other colors per layer, or an effect. Seven styles are in `mockup/back-layer-styles.html`, drawn from two real laps. Claude recommends style 3 (yellow and pink slip lines in the back), because laps in the same colors merge where they run close together. The outline of style 2 hides the lines behind it.
2. **Slip scale.** See below. Claude recommends a range control in the window with 15 as the default. This may be settled by the slip graph work.
3. **Merge order with the layout project.** Claude recommends layout first, because it replaces the four places and their controls.
4. Measurable goals, success criteria and scope tiers haven't been discussed.

## The slip angle graph, measured

Two complete laps (2:09.2 and 2:06.9), Mercedes-AMG GT3 at Road America, from the recording
`mercedesamgevogt3_roadamerica 2026 full 2026-12-24 23-17-48.ibt` on the Sim PC. Absolute slip in degrees, with the default geometry (1.3 m, 1.4 m, steering ratio 14), which is also what the Sim PC uses:

| Lap | Axle | Median | 90% | 95% | 99% | Max |
| --- | --- | --- | --- | --- | --- | --- |
| 2:09.2 | front | 0.5 | 3.1 | 3.7 | 4.7 | 5.8 |
| 2:09.2 | rear | 0.4 | 2.5 | 2.9 | 4.0 | 5.0 |
| 2:06.9 | front | 0.5 | 3.4 | 4.0 | 5.1 | 5.6 |
| 2:06.9 | rear | 0.4 | 2.7 | 3.1 | 3.9 | 6.2 |

- The scale is 0 to 15 degrees (`max_angle_deg`), so real laps use about the bottom third of the panel. The green target zone is 5 to 10 degrees and the red warning zone starts at 12: these laps almost never reach the first and never reach the second. John had noticed the same.
- `max_angle_deg`, the zones and the fill threshold (`balance_fill_threshold_deg`, 1) can only be changed in `config.json`. The Sim PC has the defaults saved, so changing a default in the code doesn't change it there.
- The panel on the Sim PC is 731 x 128 pixels with `scroll_speed` 0.5, so it shows about 24 seconds.
- This is one car on one track. Others may differ.
- The graph is drawn by `drawRow()` in `OverlaySlipAngleFrontRear.h`; the math is in `SLIP_ANGLE_FRONT_REAR.md`.

## The new slip graph

John chose **L1** in `mockup/slip-two-lines.html`, after comparing it with single-line versions (`mockup/slip-one-line.html`; C7 was the favorite of those):

- Two lines as today: front orange, rear blue.
- The whole gap between them is always filled, in one strength (50% in the mockup): orange where the front slips more, blue where the rear does. Today only gaps over 1 degree are filled, at 40%.
- Light smoothing: each point is the average of 5 samples (0.08 s), centered. In the two laps above that lowers peaks by 0.03 degrees or less in the median and 0.10 at most; 0.2 s lowered them by up to 0.47. The newest two samples settle as new ones arrive, so nothing is delayed.
- The mockups use a scale of 0 to 8 degrees and no green or red zones. John hasn't confirmed either.
- In the mockups the best lap behind it is one thin gray line: its axle that slips more. John hasn't confirmed that either.

The Sim PC's `config.json` has `max_angle_deg`, `balance_fill_threshold_deg`, the fill colors and the zones saved with the old defaults, so new defaults in the code alone change nothing there.

## What the code assumes today

- Outside the layout, a place has exactly one graph and one driver: `Place` (`Rows.h`), `parsePanelCommand()` and the state JSON (`PanelMessages.cpp`), `savePlace()` and the rename of the user's own name (`main.cpp`), the page (`ui/panel.html`), the menu (`onButton()`), and many unit and smoke tests.
- The user's own row isn't a place: it has no config section, no command and no menu entry.
- `drawRow()` and `drawGraphRow()` each add the sample and draw background, curves and header in one go. Two layers need these steps apart.
- `lined_up` is one setting per place, so two teammates in one panel would share it.
- `carryOverStack()` recognizes a configured place by its string `graph` key. Changing that key's type or name would make it miss places.
- `Config` has no arrays of objects and can't write string arrays. Extra string keys (such as `back_graph`, `back_who`, `back_name`) work with `getStringMap()`, and older versions ignore them.
- The overlay's menu closes after every choice.
- The window's page is 560 x 884 and a smoke test requires that it doesn't scroll.
- Smoke tests find curves by color (`CountTrace`, `TopCenter`), so back layer colors must not count as front ones.
- Overlays draw to a plain `ID2D1RenderTarget`. A real blur needs a device context; stacked wide transparent lines are the simple way to a glow.

## The layout project

It runs in the Claude session "Generic panel layout ideation" and had no contract, slug or branch on 2026-12-27.

- Decided there by John: start with nothing visible, add a panel, stack panels above or below it, add separate panels elsewhere, and show separate stacks in VR too.
- Assumed there: a layout is a list of stacks; the user's own graph becomes an ordinary, removable panel; panels keep `graph`, `who`, `name` and `lined_up` with their present meaning.
- Undecided there: storage format, limits and commands. Don't build on the names above until its contract is approved.

## To continue

Read this file, check whether the layout contract exists and what the slip graph work changed, and then settle the open points with John. To redraw the mockup (no packages needed):

```bash
python3 mockup/back-layer-styles.py <file.ibt> mockup/back-layer-styles.html
```
