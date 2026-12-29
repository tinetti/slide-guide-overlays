# Grid lines and panel borders Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

John and his teammates read the panels while driving. The green band marks 3 to 8 degrees of slip angle and means nothing for other graphs, which have at most a line in the middle. There is no common way to judge how high a curve is.

The panels of a stack touch, with one thin gray line between them, so it is hard to see where one ends and the next begins.

## Goals

1. The green band is gone. Every panel, whatever its graphs and drivers, and its preview in the Slide Guide window have the same five gray lines at 10, 25, 50, 75 and 90% of the graph's height, brightest in the middle and fainter outwards.
2. Every panel has its own border, almost white, 2 pixels wide with round corners of 8 pixels. Panels in a stack touch, and at their corners the track shows through.
3. Curves, gear strips and lines are drawn inside the border and never go under it, and a stack keeps its saved size and place.

## Success Criteria

- [ ] The five lines have the agreed positions and strengths, symmetric around the middle, and the unit tests pass — check: `tests/sim-pc.sh unit` → exits 0
- [ ] In the real window, a slip angle panel and a speed panel have lines at the five heights with the agreed brightness (about 111, 66 and 33 of 255 on black) and no green, also with the old green band settings in the file; the border is almost white; curves at 0 and 100% are visible inside it; and where two panels meet, the corners show no background — check: `tests/sim-pc.sh smoke graphs` → exits 0
- [ ] Everything else still works, with the checks that measure gray or edge pixels adapted without making them weaker — check: `tests/sim-pc.sh smoke all` → exits 0
- [ ] The code for the green band and its settings is gone, and so is its description — check: `! grep -nE 'green_zone|show_target_zones|TARGET_ZONE|centerline_col|COLOR_CENTERLINE' OverlaySlipAngleFrontRear.h && ! grep -niE 'green (band|zone|stripe)' OverlaySlipAngleFrontRear.h SLIP_ANGLE_FRONT_REAR.md README.md CLAUDE.md` → exits 0
- [ ] The page's rules for dropping metrics are unaffected — check: `bun test tests/panel-rules.test.js` → exits 0
- [ ] The previews of a slip angle panel and a speed panel each have the five lines at the agreed heights — check: `tests/sim-pc.sh smoke palette` → exits 0
- [ ] The panels and the previews look like the mockup — judgment call: John compares the running app with mockup/grid-options-4.html, option 11
- [ ] Borders and the 25, 50 and 75% lines can be seen in VR — judgment call: John looks at a stack in the headset

## Scope Boundaries

### In Scope

- Remove the green band and the lines at zero and the middle that exist now — The request; the new lines replace them
- Five lines in every panel — The request; the same for all metrics
- A border with round corners and its own background for each panel, with everything drawn inside it — John found the panels too hard to tell apart. The base class now fills one background for the whole stack
- The same lines in the previews of the Slide Guide window — The editor draws each panel as it looks; its panels already have round borders
- Adapt the smoke checks that measure gray or edge pixels — The border and the lines would break some of them (title, wrapped text, gear) and let others pass for nothing (steering in the background)
- README, CLAUDE.md and SLIP_ANGLE_FRONT_REAR.md — They describe the green band and its settings

### Out of Scope

- Settings for the lines or the border — The look is fixed. The old keys green_zone_*, show_target_zones, centerline_col and corner_radius are ignored and stay in a settings file without harm. background_col keeps working
- Values beside the lines — John didn't choose that option; they would cover the newest data
- A mark for the best slip angle — John wants lines that serve all metrics
- A gap between panels, or other lines in VR than on monitors — John chose B1, where the panels touch, and one look for both
- The gear box beside a panel — It stays outside the border, as the gear plan describes it

### Future Considerations

- None.

## Decisions Considered and Rejected

- **Lines at 10, 25, 50, 75 and 90%, fading outwards (option 11)** — rejected: Quarters only, middle only, dotted, eighths, values at the edge, lines at 5/10/25% mirrored, equal brightness, 5 and 95%. John's choice from mockups
- **The brightest line has 65% opacity** — rejected: 20, 35 and 50%. John's choice; fainter lines vanish in VR against a bright sky
- **Border B1: 2 pixels, almost white, corners of 8 pixels, panels touch** — rejected: Thin or gray outline, square corners, gaps of 4 or 6 pixels, corners of 14 pixels, the graph's color. John's choice from mockups
- **The middle line shows in every panel, also where it isn't zero** — rejected: Only in panels with a graph that is zero there. Part of option 11; every panel looks the same
- **Build after both the gear metric (PR #43) and the panel text size are merged** — rejected: Wait for gear only, or build on main now. All three change drawPanel() and drawGuides(), and the other two are already being built. The plan critics found that the text size was missing
- **In VR the border and lines keep a fixed size, like the text: 2 pixels of the VR image, 0.8 mm** — rejected: Let them scale with the panel. The text size work gives VR its own image with a fixed number of pixels per meter
- **Curves, gear strip, tint and lines share one area inside the border; the percentages are of the graph's height above the gear strip** — rejected: Inset only the curves. Otherwise the strip goes under the border and no longer lines up with the curves
- **The frame of Move & resize gets the same corners of 8 pixels** — rejected: Keep its corner_radius setting of 6. It would not match the panels' corners

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Gear metric and text size merged
  └── Lines and borders  (blocked by Gear metric and text size merged)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/grid-lines/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Grid lines and panel borders contract (grid-lines) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/grid-lines/contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/grid-lines/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Gear metric and text size merged _(blocking)_

   ```bash
   # Review: Gear metric and text size merged
   ```

2. **Phase 2** — Lines and borders _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/grid-lines/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
