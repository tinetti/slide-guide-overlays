# Panel layers: handoff

> **Outdated since 2026-12-28.** John replaced the two-layer plan with several metrics per panel and a palette. `contract.md` and the specs win; the measurements below are still right.

Status on 2026-12-27: the interview is done. `contract-data.json` and `contract.html` are the contract, approved by John on 2026-12-27; where they differ from this file, they win. There is no spec and no code.
The new look of the slip angle graph is merged (#17), and the layout project is approved and being built first.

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
- Look, chosen in `mockup/back-layer-new-look.html` (F6), drawn from two real laps:
  - Slip in the back is only the filled gap between the axles, at 25%, without lines, in slightly washed out colors: orange `#f09a45`, blue `#6398ee`.
  - Slip in front has its usual lines, and its fill is 75% (today 50%).
  - Rejected: lines in the back, yellow and pink, gray lines, a gray area, and a front fill of 0 to 50%.
- The layout project is built and merged before this one.
- Layout is a separate project. This one assumes a generic panel that can be placed anywhere, and configures only what the panel shows.

## Assumed, then confirmed by John

- The back layer can be off; the front layer can't.
- The reference lap stays the one that exists today: the saved lap, or else the best lap.
- Back layers of teammates and the reference lap are lined up by track position, as today's rows are.
- Both layers use the full height of the panel, each on its own scale.
- Layers can be set in the Slide Guide window and in the overlay's menu.
- Other graphs in the back are lines at 45%, 1.5 pixels, washed out the same way (throttle `#85df78`, brake `#e34a5b`, steering `#eaecee`), with the brake area at 15%.

## Open

Nothing. John confirmed the points above and the 75% fill on every slip panel; goals, criteria and scope are in the contract.

## The slip angle graph, measured

Measured before #17, which set the scale to 0 to 8 degrees and the green zone to 3 to 8, and removed the red zone.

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

Merged as #17 (from L1 in `mockup/slip-two-lines.html`): front orange, rear blue, the whole gap filled at 50% (`BALANCE_FILL_OPACITY`), averaged over 0.1 s (`smoothed()`), scale `slip_scale_deg` 8. The gap shapes come from `gapAreas()` in `Rows.h`, which the back layer can use too.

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

Slug `panel-stacks`, branch `feat/panel-stacks`. Its session reported on 2026-12-27 that John approved the plan and that building has started:

- One list in `config.json` (section `Layout`, key `stacks`), up to 4 stacks of 5 panels. A panel is an object with `id`, `graph`, `who`, `name` and `lined_up`; optional `back_graph`, `back_who` and `back_name` fit beside them. Code: `Layout.h` / `Layout.cpp`.
- The user's own graph is an ordinary panel.
- Commands go by panel id: `addPanel`, `setPanel`, `lineUp`, `movePanel`, `removePanel`. Every panel gets a menu button with Driver and Graph submenus.
- Names can still change while it is built. Write the layers spec from the merged code; it also makes parts of "What the code assumes today" outdated.

## To continue

Read the contract and this file, and check whether `feat/panel-stacks` is merged before writing the spec. To redraw the mockup (no packages needed):

```bash
python3 mockup/back-layer-new-look.py <file.ibt> mockup/back-layer-new-look.html
```
