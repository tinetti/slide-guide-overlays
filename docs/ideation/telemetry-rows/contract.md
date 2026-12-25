# Telemetry Rows Contract

**Created**: 2026-12-25
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

Slide Guide shows only slip angles. A driver who sees a slide on the graph can't see what caused it: the throttle, brake, steering or speed at that moment isn't there.

Comparing with a teammate is limited too. A stacked teammate's row shows only slip, and only what they are doing right now, usually in a different corner, so it can't answer "what did Pauly do here?". Rows are also always in name order, so the driver can't choose which one sits next to their own graph.

There is also nothing to compare with when driving alone. The app keeps no laps, and iRacing's own comparison lap files contain no steering angle, so slip can't be calculated from them.

## Goals

1. The user can fill up to four places around their own slip graph, two above and two below, each with one kind of data for one driver, from the overlay's menu or the Slide Guide window.
2. Nine kinds of graph are available for the user and for updated teammates: slip angle, inputs (throttle, brake and steering together), throttle, brake, steering, speed, G-forces, lap delta and yaw rate.
3. Each teammate row has a Lined up toggle, on to begin with. Lined up, every point shows what the teammate did on their latest pass of the same spot on track as the point on the user's own graph; off shows them live.
4. A reference lap can be picked as the driver for any place. It is the user's best recorded lap for the track and car until they save their own or a teammate's last lap, it survives a restart, and 'My best lap' goes back to the best one.
5. The user's own slip graph keeps its place and size whatever is stacked, and up to four rows stacked before the update carry over.

## Success Criteria

- [ ] The working tree builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for places pass: places are read, checked and written back; old stacked teammates carry over, including three on one side and more than four in total; bad place commands are rejected; a full packet with the new data stays within 1200 bytes, dropping the user's extra variables first; and packets with and without the new fields are both accepted — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite places: ok'` → exits 0
- [ ] Unit tests for lining up pass: a lookup returns the most recent pass, within one sample of that position; nothing is made up across a tow, reset or lost packets; positions wrap at the start line; spots not reached on a new lap still return the previous one; and another track or layout, pit road, or a packet without a position falls back to live with its own reason — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite lineup: ok'` → exits 0
- [ ] Unit tests for laps pass: only a complete lap with an iRacing lap time counts; pits, tows and resets don't; a faster lap replaces the best and a slower one doesn't; a saved lap is used until 'My best lap' removes it; a lap for one track, layout and car is never returned for another; and a lap file reads back the same, while a damaged one is ignored — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite laps: ok'` → exits 0
- [ ] In a simulated session, filling places above and below adds exactly those rows, in the chosen order, without moving the user's own row; emptying them restores the original size and position; and an old config file shows the same rows, also after a restart — check: `tests/sim-pc.sh smoke places` → exits 0
- [ ] Each of the nine kinds of graph, for the user and for a teammate, changes when its own data changes and stays still when other data changes — check: `tests/sim-pc.sh smoke graphs` → exits 0
- [ ] A real mouse click on the overlay's menu button sets the data and driver for a place; the choice is saved and survives a restart; and packets and drawing continue while the menu is open — check: `tests/sim-pc.sh smoke menu` → exits 0
- [ ] The same choices made in the Slide Guide window change config.json, and a choice made elsewhere shows up in the window — check: `tests/sim-pc.sh smoke choices` → exits 0
- [ ] With a teammate half a lap behind and no Lined up setting saved, a marked stretch of track appears at the same horizontal position in the slip and brake rows as in the user's; switched off from the menu or the window it doesn't; the row goes live on pit road and out of the car; and a teammate whose packets carry no position keeps moving, with a label that says why it is live — check: `tests/sim-pc.sh smoke lineup` → exits 0
- [ ] Starting with an empty lap folder used only by the test, a reference row stays flat until the first lap completes, then shows that lap lined up; saving the user's own or a teammate's last lap from the menu replaces it; saved and best laps survive a restart; 'My best lap' brings the best one back; and nothing but config.json is written to the settings folder — check: `tests/sim-pc.sh smoke reference` → exits 0
- [ ] Existing check still passes: overlay switch — check: `tests/sim-pc.sh smoke toggles` → exits 0
- [ ] Existing check still passes: status — check: `tests/sim-pc.sh smoke status` → exits 0
- [ ] Existing check still passes: window and tray — check: `tests/sim-pc.sh smoke window` → exits 0
- [ ] Existing check still passes: settings — check: `tests/sim-pc.sh smoke settings` → exits 0
- [ ] Existing check still passes: Move & resize — check: `tests/sim-pc.sh smoke move` → exits 0
- [ ] Existing check still passes: installer — check: `tests/sim-pc.sh installer` → exits 0
- [ ] The user docs explain places, Lined up, the reference lap, and that teammates must update — judgment call: John reads README.md and installer/README.txt
- [ ] On track with updated teammates, John sets up inputs above and Pauly's slip and Austin's brake below, then swaps one for the reference lap, and can read every row on the desktop and in VR with the same corner lined up — judgment call: John drives at least three laps with the headset on and checks at three corners that the peaks sit above each other

## Scope Boundaries

### In Scope

- Four fixed places, two above and two below the user's slip graph, each off or one kind of data for one driver. The user's own rows read iRacing directly; 'my relayed data' stays available as a driver — The core request; fixed places give an exact order without add, remove or reorder controls
- Nine kinds of graph, each drawn with a fixed scale and a short label naming the data, driver and scale. Lap delta is against that driver's own best lap — The data John chose; a label is needed once rows show different things
- Teammates' packets also carry throttle, brake, G-forces, lap delta, track position, track with layout, last lap time and pit status, all from phase 1 — Needed for their graphs, lining up and saving their laps; teammates update once
- Lined up toggle per teammate row, on to begin with, also for rows carried over — John asked for a toggle; on is what he chose for stacked teammates in the reference-laps interview
- Rows go live, with the reason in the label, on pit road, out of the car, on another track, or when the teammate needs the new version. A spot the teammate hasn't reached yet is flat and says so — The driver must be able to tell what they are looking at
- Recording of the user's complete laps, with an automatic best lap per track and car — John's choice in the reference-laps interview
- Reference lap as a driver for any place, labelled with whose lap it is and its time — Fits the places, so it needs no row or position menu of its own
- Menu items 'My best lap', 'Use my last lap' and 'Use <teammate>'s last lap' — John's choice: saving a lap by hand
- Laps stored in %LOCALAPPDATA%\SlideGuideOverlays\laps, which tests can redirect; the uninstaller asks before deleting them — They must survive a restart, and writing in the settings folder reloads the config
- Places and Lined up are set from the overlay's menu and from the Slide Guide window — Both exist today and must keep offering the same choices
- Rows already stacked carry over once as slip rows, in name order. If a side has more than two, extras move to free places on the other side; any beyond four are dropped and noted in the log — An update must not lose what people have set up
- README and installer README updated — The teammates install from these

### Out of Scope

- Two drivers on one graph — John saw a mockup and found it too confusing
- More than four added rows — John chose fixed places; five rows already fill a lot of the screen
- Replacing the user's own slip graph in the middle with something else — It is the fixed point that every saved position and size describes
- Relay changes — It forwards packets without looking at the extra variables
- Different sizes, colors or scroll speeds per row — Not requested; matching rows are easier to compare
- Live numbers on the new graphs — John had the slip numbers hidden in an earlier version
- After-session analysis — These graphs are for use while driving
- iRacing's selected comparison lap (.blap and .olap files) — Decoded: no steering angle, so front slip can't be calculated, and no telemetry variable reports the selection
- Hotkey to save a lap — Offered and not chosen
- Skipping laps with off-tracks — John chose any complete lap iRacing timed
- Showing the reference ahead of the car — Not asked for; the newest point stays at the right edge
- Lined up for 'my relayed data' — That row is a connection check and always shows live, so the relay delay stays visible
- Two different reference laps at once — John chose one reference that is either the best or the saved lap; it can fill several places

### Future Considerations

- Changing places with hotkeys while wearing the headset — Only if switching between runs turns out not to be enough
- Garage 61 lap import: Not chosen now; needs a sample export to confirm it has steering, yaw and position

## Decisions Considered and Rejected

- **One driver per graph** — rejected: Pauly and Austin sharing one graph, by color, back to back, or as balance lines. John found every mockup too confusing
- **Four fixed places** — rejected: Any number of rows that can be reordered. The order is exactly what was chosen, with no add, remove or drag controls
- **Each place takes any data and any driver** — rejected: A switch per kind of data, or ready-made layouts. Neither allows mixes like Pauly's slip with Austin's brake
- **Go live while the user is off track** — rejected: Line up on the first teammate who is driving. More rules to build and explain
- **Inputs as one graph and as throttle, brake and steering alone** — rejected: Combined only. A single input is easier to read when comparing drivers
- **Extra old rows move to a free place on the other side** — rejected: Promise that every old row carries over. Critic blocker: today a side can hold any number of rows, so three on one side would not fit
- **New behavior gets new test cases, one command per check** — rejected: Extend the old stack case and chain the existing checks. Critic: the old case passes today, and a chain could run past the 120-second limit
- **The app records reference laps itself** — rejected: Using the comparison lap selected in iRacing. Four decoded lap files contain yaw, pitch, roll, throttle, brake and gear but no steering angle, so the front slip line can't be calculated
- **Any complete lap iRacing timed can be the best lap** — rejected: Also requiring no off-tracks. A slightly wide exit shouldn't rule out the fastest lap
- **Send lap time and pit status in packets from phase 1** — rejected: Sending only track position and track name. Saving a teammate's lap in phase 2 needs them, and teammates would have had to update twice
- **A saved lap's presence decides the reference; 'My best lap' removes it** — rejected: A separate best-or-saved setting. A setting could disagree with the files on disk
- **Laps get their own folder that tests can redirect, and the uninstaller asks about it** — rejected: Only saying 'outside the settings folder'. Tests could have written to the real laps, and uninstalling could have deleted them without asking
- **Line up by the teammate's latest pass at the user's current spot; the row scrolls as it does now** — rejected: A separate graph with track position along the bottom, a fixed time shift, or a shift reset at each corner. Corners line up with the user's own graph, and shifts drift or need corner locations for every track
- **A Lined up toggle per row, on to begin with** — rejected: One rule for all teammates, or keeping carried-over rows live. John asked for a toggle when the two plans disagreed
- **One plan and one branch for places, lining up and reference laps** — rejected: Two sessions building separately, in either order. Both would have built lining up and changed the same menu, window, packets and tests
- **The reference lap is a driver for a place** — rejected: A separate row with its own Off, Above and Below. The four places already do that, and it then works for every kind of graph

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Places and graphs
  └── Lined up  (blocked by Places and graphs)
        └── Reference lap  (blocked by Lined up)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/telemetry-rows/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Telemetry Rows contract (telemetry-rows) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/telemetry-rows/contract.md`. All commits belong on branch feat/telemetry-rows — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/telemetry-rows/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=3/3 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Places and graphs _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/telemetry-rows/spec-phase-1.md
   ```

2. **Phase 2** — Lined up _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/telemetry-rows/spec-phase-2.md
   ```

3. **Phase 3** — Reference lap _(blocked by Lined up)_

   ```bash
   /ideation:execute-spec docs/ideation/telemetry-rows/spec-phase-3.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
