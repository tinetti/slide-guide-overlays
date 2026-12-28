# Garage 61 Lap Import Contract

**Created**: 2026-12-28
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Interactive review
**Supersedes**: None

## Problem Statement

John wants other drivers' laps from Garage 61 as the reference lap. Garage 61 exports a lap as CSV, but the app imports only .ibt files, so those laps can't be used.

A real export (Mercedes-AMG GT3 2020, Road America, 7210 rows) has all the channels a reference lap stores except lap delta. It has no time column, and its lap time, driver, track and car are only in the file name, as display names. The app stores laps under iRacing's internal names, for example roadamerica 2026 full and mercedesamgevogt3.

## Goals

1. A Garage 61 CSV becomes the reference lap for the current track and car with the "Import Garage61 CSV" button, the file picker and "Use", without editing or renaming files.
2. The imported lap draws in every graph of a reference panel except Lap delta, which the export doesn't have.
3. The user sees the file's track and car names beside the session's, and a warning if they differ, before saving.

## Success Criteria

- [ ] The CSV reader turns a file with the real export's columns into one complete lap: time, driver and names from the file name (also with a browser's " (1)" added), every stored channel set and lap delta unknown. It refuses damaged, incomplete, pit-lane and other CSV files with a message, and accented session names match — check: `grep -q garage61ReadLap tests/telemetry_tests.cpp && tests/sim-pc.sh unit` → exits 0
- [ ] In the real window the buttons read "Import iRacing IBT" and "Import Garage61 CSV". "Use" is disabled without a session. In one, it saves the lap under the session's internal track and car names and the window shows it as the reference lap. Matching names don't warn, other names warn and can still be used, and .ibt import works as before — check: `grep -q importGarage61 tests/smoke.ps1 && tests/sim-pc.sh smoke import` → exits 0
- [ ] John's real export reads as one complete lap whose time and driver match its file name, with value ranges in the units the app stores — judgment call: The implementer runs telemetry-tests.exe --csv on the file in the Sim PC's Downloads folder and reads the output
- [ ] In a live session at the file's track the picker opens in Downloads, the names match without a false warning, and every reference graph but Lap delta has a curve with the same signs and similar size as John's own in the same corners — judgment call: John imports the real file in iRacing and compares the reference panels with his own

## Scope Boundaries

### In Scope

- Garage 61 CSV reader — Columns are found by name; time comes from 60 rows a second, checked against the lap time in the file name
- "Import Garage61 CSV" button with a picker that starts in Downloads — John asked for a separate button; the browser saves the file there
- The existing button is renamed to "Import iRacing IBT" — John asked for it when approving, so the two buttons read alike
- Saving for the current session's track and car — The file has only display names; the session has the internal names laps are stored under
- File and session names side by side, with a warning on a mismatch — Prevents saving under the wrong track or car by accident. The app doesn't read iRacing's display names yet, so the session parser and the simulated session in the smoke tests get them
- Unit tests, import smoke case, README and CLAUDE.md — Every change here is tested on the Sim PC and documented

### Out of Scope

- Lap delta for imported laps — The export has no such column
- CSV files from other tools — Other columns and units; nobody asked for it
- Using the Garage 61 agent or its internal endpoints — The agent has no local interface, and Garage 61 asks developers not to use internal endpoints
- Committing a real export as test data — It is another driver's telemetry and the repository is public; tests write their own files

### Future Considerations

- Get laps from the Garage 61 API: The next project, once Garage 61 approves an application with driving_data and access to all visible laps. To confirm then: that platform_id is iRacing's track and car id, whether users need a Pro plan, and where sign-in tokens are kept
- Drag and drop, or offering the newest CSV in Downloads: The API would make both unnecessary

## Decisions Considered and Rejected

- **Ship the CSV button first and the API as a follow-up** — rejected: Waiting for the API only. The API needs Garage 61's approval and by default reaches only the user's own and teammates' laps
- **The current session decides the track and car** — rejected: Remembering which display names belong to which internal names. One more stored file and more code, only to import without iRacing running
- **A name mismatch warns but doesn't block** — rejected: Blocking until the names match. A spelling difference between Garage 61 and iRacing would make a track or car impossible to import
- **A separate "Import Garage61 CSV" button** — rejected: The existing "Import lap..." button taking both kinds. John asked for its own button; the picker can then start in Downloads
- **The reader fills the lap directly and checks that it is complete** — rejected: Running the rows through LapRecorder like .ibt files. The recorder needs the line crossed before and after the lap and a lap time published later; a one-lap file has neither
- **"Use" needs a connected session and is refused if its track or car is no longer the one shown** — rejected: Trusting the last known track and car. The app keeps the old names after iRacing closes (critic finding)
- **The command checks also look for the new tests** — rejected: Running only the existing suites. Those pass before anything is built (critic finding)
- **Rename "Import lap..." to "Import iRacing IBT"** — rejected: Keeping the old name beside the new button. John wants the two buttons to match

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Garage 61 CSV import
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/garage61-lap-import/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Garage 61 Lap Import contract (garage61-lap-import) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/garage61-lap-import/contract.md`.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/garage61-lap-import/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=1/1 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential

1. **Phase 1** — Garage 61 CSV import _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/garage61-lap-import/spec.md
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
