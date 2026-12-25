# Management Window Contract

**Created**: 2026-12-24
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

Slide Guide Overlays is managed through a black console window, global hotkeys and a JSON file. Non-technical teammates who install it have nothing to click. The Teammate overlay can't be toggled at all without editing config.json.

Setup is also awkward: a driver's own overlay exists only while they are on track, so it can't be positioned before a race.

## Goals

1. Every everyday control works from one window, with no console and no config.json editing: both overlay switches, Move & resize, scroll speed, VR on/off, team name and Exit.
2. The window always says in plain words whether iRacing is connected and which teammate is driving.
3. Overlays can be positioned with iRacing closed, using sample data.
4. Closing the window leaves overlays running with a tray icon, and no web view processes remain while it is hidden.
5. Existing hotkeys and existing config.json files keep working unchanged.

## Success Criteria

- [ ] The current commit builds in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Telemetry tests still pass, and window messages with an unknown command, unknown overlay, wrong type or out-of-range speed are rejected; non-ASCII names survive intact — check: `tests/sim-pc.sh unit` → exits 0
- [ ] The window says iRacing isn't connected, and names a teammate when test packets say one is driving — check: `tests/sim-pc.sh smoke status` → exits 0
- [ ] Clicking each overlay switch in the real window changes that overlay's enabled value in config.json, and a config.json edit updates the switch — check: `tests/sim-pc.sh smoke toggles` → exits 0
- [ ] No console window appears and the log is written to %TEMP%. The open window has an msedgewebview2 child process; closing it leaves none while the app, overlays and tray icon stay. Starting the app again shows the same instance; Exit ends it. A simulated missing runtime shows the message and the app keeps running — check: `tests/sim-pc.sh smoke window` → exits 0
- [ ] Scroll speed, VR and team name set in the window survive a restart, and every other key in an existing customized config.json is unchanged — check: `tests/sim-pc.sh smoke settings` → exits 0
- [ ] With iRacing closed, Move & resize shows every switched-on overlay with sample data; a moved overlay stays visible through the config reload and its position is saved; turning it off hides them again — check: `tests/sim-pc.sh smoke move` → exits 0
- [ ] The installer package contains the WebView2 loader, and every packaged app file is also in setup.ps1's install list — check: `tests/sim-pc.sh installer` → exits 0
- [ ] John completes every step without the console or editing config.json: install, toggle both overlays, position one, use every hotkey, drag the window without overlays freezing, hide to tray, upgrade and exit — judgment call: John does the walkthrough on the Sim PC with the rebuilt installer, including an on-track iRacing session where the status changes to on track and a teammate's name appears

## Scope Boundaries

### In Scope

- WebView2 window on its own thread, in the approved 'See what you're switching' design, with its data folder under %LOCALAPPDATA% — The clickable UI itself. Only the main loop touches settings, team or iRacing state; the window sends commands and receives status. The default data folder would be unwritable in Program Files, and the settings folder would trigger reloads
- Switches for My slip angle and Teammate's slip angle, with iRacing and teammate status — The core request; the Teammate overlay has no control today
- No console; messages go to a log file in %TEMP%; fatal errors show a message box — The config watcher reloads on any write in the settings folder, so the log can't live there; without a console, fatal errors would be silent
- Hide to tray, tray menu with Open and Exit, single instance — Without a single-instance check, reopening from the Start menu would start a second hidden copy
- Message with a download link when the WebView2 runtime is missing; overlays and hotkeys still run — Older Windows 10 PCs may lack it
- Installer ships the WebView2 loader DLL; setup and uninstall prompts say to exit from the tray icon — The window can't open without the DLL (it must be in both installer file lists), and 'Close it, then Retry' would loop once X only hides the window
- tests/sim-pc.sh: build, unit, smoke and installer checks on the Sim PC — No UI test exists today. It runs in John's logged-in desktop session, in a scratch folder with its own config.json, and fails clearly if iRacing or the app is already running
- README and CLAUDE.md no longer describe the console — The console instructions become wrong as soon as phase 1 ships
- Move & resize button with sample data when not driving — The user chose this over a grayed-out button
- Scroll speed, VR on/off and team name — The rest of the chosen everyday controls
- Re-running a per-person installer keeps a team name or Teammate switch the user has already set — setup.ps1 overwrites both today, which would silently undo choices made in the window
- Docs for the phase 2 controls — Keeps README, installer README and CLAUDE.md current

### Out of Scope

- Colors, thresholds, car geometry, relay settings, team key and hotkey rebinding — Stay in config.json; more for non-technical users to get lost in
- VR placement sliders — The Move & resize arrow keys already do this with the headset on
- Start with Windows, auto-update, code signing — Not requested
- Changes to how the overlays look — This project is the management window only

### Future Considerations

- An advanced settings page, only if people ask for the settings left in config.json

## Decisions Considered and Rejected

- **WebView2 page inside the existing exe** — rejected: Hand-drawn Direct2D, WinUI 3, or plain Win32 controls. The approved picture-based design. Direct2D means hand-writing every control, WinUI 3 needs the Windows App SDK, and Win32 controls look dated. The cost is a loader DLL, a missing-runtime message and a small message protocol
- **Everyday controls only** — rejected: Toggles only, or every setting. Covers what teammates need without exposing tuning values
- **No console, and X hides to the tray** — rejected: X exits, or keep the console. Overlays must keep running while racing, and non-technical users shouldn't see a console
- **'See what you're switching' design: dark slate, each overlay shown as its own picture** — rejected: Windows settings style, or compact button box. Clearest for someone who doesn't know what slip angle looks like
- **Sample data during Move & resize** — rejected: Button enabled only while driving. Lets people set up before a race
- **John does the acceptance walkthrough** — rejected: Unaided trial by Austin or Pauly. User's choice; faster, but doesn't prove a newcomer can use it
- **Commit WebView2.h and the 195 KB WebView2Loader.dll (SDK 1.0.4443.33, with its license), load the DLL at run time, and embed the page in the exe** — rejected: The static library mentioned during the interview. The static library is 11.5 MB in git; the DLL costs one more file in the installer
- **Separate window thread** — rejected: Run the main loop from a timer while the window is dragged. A timer covers dragging only; menus, message boxes and web view startup could still stall overlays
- **Check the status text automatically, using test packets** — rejected: No check on the status text. Critic blocker: a blank or stuck status would have passed every criterion
- **Installers stop overwriting an existing team name or Teammate switch** — rejected: Keep overwriting them on every install. These are now user-facing choices; the team key and relay address are still updated

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Window, switches and tray
  └── Everyday settings and sample data  (blocked by Window, switches and tray)
        └── John's walkthrough  (blocked by Everyday settings and sample data)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/management-window/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Management Window contract (management-window) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/management-window/contract.md`. All commits belong on branch feat/management-window — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/management-window/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=2/2 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Window, switches and tray _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/management-window/spec-phase-1.md
   ```

2. **Phase 2** — Everyday settings and sample data _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/management-window/spec-phase-2.md
   ```

3. **Phase 3** — John's walkthrough _(blocked by Everyday settings and sample data)_

   ```bash
   # Review: John's walkthrough
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
