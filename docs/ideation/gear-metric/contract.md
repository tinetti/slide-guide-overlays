# Gear Metric Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

John and his teammates compare their driving corner by corner with each other and with a reference lap. The overlay shows slip angles, pedals, steering and speed, but not the gear. When a teammate or the reference lap is faster through a corner, John can't see whether they took it in another gear.

Gear isn't recorded in laps or sent to teammates either, so it can't be looked up afterwards.

## Goals

1. In the Slide Guide window and in every panel's menu, the user can add a Gear metric for themselves, the reference lap and each teammate, like any other metric.
2. A panel with gear shows a strip along its bottom that moves with the curves, in one color that is brighter for lower gears and in the foreground gear's strip its digit where it fits, and the current gear in a box to the right of the panel. With more than one gear in a panel, each has its own strip and number. A thin line that fades out above the strip marks each change of the foreground gear. Where two gears in a panel differ for at least 0.3 seconds, the panel is tinted behind the curves: white where the background one is lower, pink where it is higher.
3. Laps recorded or imported with this version, and packets sent by it, contain the gear. Older laps, files and packets keep working, and the panel says why their gear is missing.
4. Adding or removing gear never moves or narrows the curves in any panel, on screen or in VR, and never changes the saved sizes. Only the curves in a panel with gear get lower, to leave room for the strip.

## Success Criteria

- [ ] The app and the VR layer build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for gear data pass: a lap written and read back has the same gears; a lap file of the older version loads without gear; a gear is never averaged between two samples; packets with, without and with a malformed gear stay valid, and the largest packet still fits in 1200 bytes; and .ibt and Garage 61 files give laps with gear, or laps without it if the file has none — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite gear-data: ok'` → exits 0
- [ ] Unit tests for the strip and box pass: samples become the right sections; a neutral shorter than half a second belongs to the gear before it, in the strip and in the box, and a longer one shows as N; each gear up to 8 is darker than the one below it, and neutral and reverse are gray; two gears differ only where both are known forward gears, for at least 0.3 seconds, and with the right direction; the anchor row and every curve column keep their place on screen and in VR when the box is added, also zoomed and with a tilted or turned VR panel; saving after a move or resize never saves the box's width; and the box is on the left only if it doesn't fit on the screen on the right — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite gear-strip: ok'` → exits 0
- [ ] In the real app, with a simulated session that shifts gears: gear is added once from the palette and once from a panel's menu, and the editor draws it; the strip has the right colors in the right order and the box shows the current gear; a fading line marks each of the user's gear changes; a second gear has its own strip and number; the panel is tinted white or pink where it is lower or higher, and not elsewhere; a teammate and the reference lap show theirs; a teammate on an older version and a reference lap saved without gear show the reason; and with gear added the window is wider only by the box, the curves of every panel keep their screen columns, panels without gear keep their curve height, the published VR width grows by the box's share, and the saved placement is unchanged — check: `tests/sim-pc.sh smoke gear` → exits 0
- [ ] What the change touches still works: the palette, stacks, graphs, lined-up teammates, reference laps, imports, the panel menu, moving, resizing and zooming, saved layouts, and the VR panels — check: `tests/sim-pc.sh smoke palette choices graphs stacks lineup reference import metrics menu move zoom layouts layoutfile vrstacks` → exits 0
- [ ] The page's rules for dropping a metric still agree with the app's, with gear in the shared cases — check: `grep -q '"gear"' testdata/metric_drops.json && bun test tests/panel-rules.test.js` → exits 0
- [ ] On track, John can read the current gear and tell the gears in the strip apart at a glance, and see where the gears differ, on the monitor and in the VR headset, and the curves don't move or change size in VR when gear is added or removed — judgment call: John drives a few laps with slip angle, his own gear and the reference lap's gear in one panel, on the monitor and in VR

## Scope Boundaries

### In Scope

- Gear metric for the user, the reference lap and both teammates — The request; as a normal metric it works with the palette, the menu and the layouts
- Strip along the bottom in one color, brighter for lower gears, with digits in the foreground gear's strip and a thin line that fades out above it at each of its changes — The request; the digits say which gear it is
- Box outside the panel, to the right, with the current gear — John's choice; it hides nothing and the panels of a stack stay lined up
- A strip and a number for each gear in a panel — Comparing with a teammate or the reference lap is the purpose
- A tint behind the curves where the foreground gear and the first background gear differ — John wants to see at once where his gear isn't the reference's
- Gear in recorded laps and team packets — Without them only the user's own gear can be shown
- Gear from .ibt and Garage 61 files — Imported laps are used as the reference, and John confirmed it
- Gear in the window's panel editor — The editor draws every metric with sample curves

### Out of Scope

- The strip that shows whose corner is quickest — It needs the team optimum, which isn't built. To be added to the reference presets plan (PR #42) as phase 4. John's choices for it: it appears by itself on reference panels while the team optimum is shown, with a color per driver and a three-letter name in the box
- A setting for the colors — Fixed colors with digits are enough
- Shift points, RPM and shift lights — Another purpose than comparing corners
- Gear for laps saved before this version — The files don't contain it

### Future Considerations

- None.

## Decisions Considered and Rejected

- **The number is in a box outside the panel** — rejected: A free column in the whole stack, or a box on top of the curves. John's choice; the curves keep their size, and the wider window is acceptable
- **Each gear in a panel has its own strip and number** — rejected: Several strips with one number, or one gear per panel. The gears can be compared directly
- **Digits only in the foreground gear's strip, where they fit** — rejected: Digits in every strip, or in none. The digit says which gear it is, and for the gear behind John finds the colors enough
- **The strip has its own space and the curves in that panel move up** — rejected: Draw it over the curves. Slip angle, throttle and brake have their zero at the bottom, where the strip would hide it
- **Build gear before the reference presets** — rejected: Presets first, or both together. Gear is useful alone, and the presets can build on its lap file format and strip
- **Start building after PR #39 is merged** — rejected: Start from main now. Both change the overlay, the page and the smoke tests
- **A second gear in a panel goes to the background, with a thin strip without digits and a smaller number, both below the first one's; a panel holds at most three gears** — rejected: Allow the same metric twice in the foreground. The existing rules for metrics stay as they are; John wants his own gear on top
- **A neutral shorter than half a second is drawn as the gear before it; laps and packets keep the real value** — rejected: Draw every neutral. Each shift would leave a sliver in the strip and flicker in the box
- **The box goes to the left of the panel if it doesn't fit on the screen on the right** — rejected: Let it leave the screen, or move the stack. A stack at the right edge would never show its gear, and the curves must not move
- **The box scales with zoom and never counts in the saved size** — rejected: A box of fixed size. PR #39 adds zoom, which calculates the saved row from the window's size
- **Lap files with gear use the format SGL2, and the presets plan moves on to SGL3** — rejected: Wait for the presets plan's SGL2. Two different formats must not share one name. PR #42 has to be changed: start after gear, read all three formats and keep the gear in joined laps
- **One color, brighter for lower gears** — rejected: A color per gear, black and white, quiet grays, digits without a fill, muted colors, steps, and only the differences. John's choice from mockups: green and blue were too hard to tell apart, and black and white was too distracting
- **A thin line at each change of the foreground gear, which fades out about halfway up the panel** — rejected: A line of full height, no mark, a dark gap, a line in the strip only, a short tick, and arrows. John's choice from mockups
- **Where the gears differ, the panel is tinted behind the curves, white where the background gear is lower and pink where it is higher, and its number in the box gets the same color** — rejected: The reference strip only where it differs, a strip that changes color, a line between the strips, a tag with the digit, and only the box. John's choice from mockups
- **Differences shorter than 0.3 seconds don't count** — rejected: Show every difference. Shifting a moment earlier or later isn't another choice of gear
- **The tint is white and pink, with 20% strength** — rejected: Amber and pink, yellow and pink, white and purple, white and red, pink for both; 28%, 40% and 55%. John's choice from mockups

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Gear in laps, packets and imports
  └── Gear strip, box and window  (blocked by Gear in laps, packets and imports)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/gear-metric/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Gear Metric contract (gear-metric) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/gear-metric/contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/gear-metric/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Gear in laps, packets and imports _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/gear-metric/spec-phase-1.md
   ```

2. **Phase 2** — Gear strip, box and window _(blocked by Gear in laps, packets and imports)_

   ```bash
   /ideation:execute-spec docs/ideation/gear-metric/spec-phase-2.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
