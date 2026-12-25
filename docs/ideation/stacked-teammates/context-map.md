# Context Map: stacked-teammates

**Phase**: 1 (third scout; the build is in the working tree, uncommitted, after two FAIL runs)
**Gates**: 5/5 ready
**Verdict**: GO (the code can be worked on; phase validation still depends on the Sim PC, see below)

All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-stacked-teammates`. Line numbers are for the working tree on 2026-12-25 (HEAD d948e2d plus uncommitted changes).

## Current state: read this first

**Phase 1 is already written. Do not start over.** Every file in the spec's File Changes tables has its change in the working tree. New files are marked intent-to-add (`git add -N`), and nothing is committed.

| Run | Result | Reason |
| --- | --- | --- |
| 1 (`run-2026-12-25.json`) | FAIL | Build and unit passed; all smoke cases refused because the Remote Desktop session was disconnected |
| 2 (`run-2026-12-25-2.json`) | FAIL | Build, unit and smoke `toggles`, `status`, `window`, `settings`, `move` passed; `smoke stack` failed with "there already is an iRacing session" |

**The one known blocker is on the Sim PC, not in the code.** Run 2 found `Local\IRSDKMemMapFileName` left over from an ended session (status 0, ticks not moving). An iRacing tool probably holds it open: Garage 61, VRS, Trading Paints and the iRacing UI were running. Which one was not determined. `FakeSim` (`tests/smoke.ps1:160`) refuses to start when the mapping exists, as the spec requires.

Supporting evidence reported by run 2, not a substitute for the official command: with only the mapping and event names changed in a scratch copy, the `stack` case passed 3 of 3 in the real window. The same renamed test against the app at d948e2d showed the overlay on track, hid it when connected, and then failed at the first stacking step, as expected.

Remaining work:

1. Run `tests/sim-pc.sh smoke stack`.
2. If it passes, rerun the other validation commands (`build`, `unit`, and smoke `toggles`, `status`, `window`, `settings`, `move`) and commit, with `docs/ideation/stacked-teammates/spec-phase-1.md` in the body.
3. If it fails with the same message, stop and report. John has to close the iRacing tools on the Sim PC. Repeating the command or rewriting code won't help.

Do not work around the blocker: don't close John's programs, don't reuse the leftover mapping, don't remove the "fail if it exists" check, don't commit renamed mapping names, and don't report the renamed run as a pass of `smoke stack`. If smoke says "Remote Desktop is disconnected" or "is not logged in" (`tests/sim-pc.ps1`, `Assert-DesktopFree`), John has to reconnect; do not force it with `tscon`.

This scout only read files. It did not build, run tests or contact the Sim PC, so whether the leftover mapping is still there is unknown.

### Spec items against the working tree (by reading)

| Item | Where | State |
| --- | --- | --- |
| Simulated session | `tests/smoke.ps1:160` `FakeSim` | written |
| Fake relay, several senders | `tests/smoke.ps1:241` `FakeRelay` | written; sends from a timer every 50 ms |
| `stack` case | `tests/smoke.ps1:672`, helpers 652-670 | written; covers spec steps 1-6 |
| Case names | `tests/sim-pc.sh:3,7,15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5,767` | done |
| Layout | `StackLayout.h:16-48` | done; row at least 30 px in both directions |
| Placing, publishing, saving, nudging | `Overlay.cpp:274-276, 362-363, 399-403, 433` | done |
| `getStack` | `Overlay.h:77`, `Overlay.cpp:478`, `OverlaySlipAngleFrontRear.h:97` | done |
| `getStringMap`, `remove`, `getStringVec` fix | `Config.cpp:187, 222, 181` | done; type-checked, does not insert the section |
| `peerByName`, `team_driver`, `team_names` | `TeamTelemetry.cpp:283, 665, 675` | done |
| Rows, traces, clip, labels, separators | `OverlaySlipAngleFrontRear.h:144-241, 245-516` | done |
| Off-track rule in `readInputs` | `OverlaySlipAngleFrontRear.h:71` | done |
| Remote overlay has no rows | `OverlaySlipAngleRemote.h:25` | done through `stackedNames` |
| Unit tests | `tests/telemetry_tests.cpp:419-520` | written |
| Project files | `iron.vcxproj:181`, `iron.vcxproj.filters:49`, `tests/telemetry-tests.vcxproj:91` | header added |

Additions beyond the spec, explained in `implementation-notes-phase-1.html`: `team_myName()` for the "(relay)" label, `g_myName` cleared in `team_shutdown()`, `drawText` skips text that doesn't fit its 256-character buffer (it used to over-read), `Test-Status` moved to `FakeRelay`.

No defect was found by reading. `git diff HEAD --check` is clean.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | All spec files already carry their change (table above); what remains is `smoke stack`, fixes if it finds any, and the commit. (Scouts 1 and 2: ready) |
| Pattern familiarity | ready | Read the current layout, overlay, telemetry and smoke changes and the row drawing code; the patterns they follow are listed below. (Scouts 1 and 2: ready) |
| Dependency awareness | ready | Consumers of the changed functions were searched again and are listed below. (Scouts 1 and 2: ready) |
| Edge case coverage | ready | List below, with where each case is handled. (Scouts 1 and 2: ready) |
| Test strategy | ready | Commands are known: `tests/sim-pc.sh build`, `unit`, `smoke stack|toggles|status|window|settings|move`. Knowing how to verify is not the same as being able to: `smoke stack` was blocked in run 2 and may still be. (Scouts 1 and 2: ready) |

## Key Patterns

- `tests/smoke.ps1:56-156` - `Win` helper class. New: `Rect` 84 (left, top, width, height, in DPI-unaware coordinates) and `Row` 91 (one of several equal rows of a capture). Existing: `Place`, `Capture`, `CountTrace`, `CountDifferent`, `Find`, `TextOf`.
- `tests/smoke.ps1:160` `FakeSim` - `SetOnTrack( bool )`, `Dispose` (clears the connected bit, safe to call twice). `tests/smoke.ps1:241` `FakeRelay` - `Key`, `Port`, `Received`, `Drive( name, swing )`, `Stop( name )`. Phase 2 reuses both.
- `tests/smoke.ps1:652-670` - `Set-Stack` (null = nobody), `Wait-Rect`, `Get-MovingRows` (assumes three rows).
- `irsdk/irsdk_defines.h` - mapping layout. `irsdk_header` is 112 bytes (12 ints, then 4 `varBuf` of 16 bytes, so the first `tickCount` is at 48); `irsdk_varHeader` is 144 bytes, name at 16. `bufOffset`, `varHeaderOffset` and `sessionInfoOffset` count from the start of the mapping; a var's `offset` counts from the start of the buffer row.
- `irsdk/irsdk_utils.cpp:65-228` - client: opens the mapping, then the event; needs the connected bit; new data means a higher `tickCount`; 30 s timeout.
- `iracing.cpp` `ir_tick()` - DRIVING needs both `ir_IsOnTrack` and `ir_IsOnTrackCar` (569).
- `Overlay.cpp` - `configChanged` 257, `update` 315, `setWindowPosAndSize` 370, `saveWindowPosAndSize` 397, `nudgeVr` 408.
- `OverlaySlipAngleFrontRear.h` - `stackedNames` 88 is the single source for the count, rows and window height; `Trace` 176; `drawTeammateRow` 235; `drawRow` 245 does path, zone and color work in row coordinates; `drawNetworkHeader` 105 is shared with the Remote overlay.
- `TeamTelemetry.cpp` - pure functions (`isDriving`, `viewedPeer`, `peerByName`) in the codec half; `team_*` functions using `nowSec()` in the runtime half.
- `VrPublisher.h:9-18` - `VrPlacement`, included by `StackLayout.h`.
- `xr_layer/layer.cpp:484-496` - orientation is yaw about +y times rotation by -pitch about +x, so up is `( -sin p sin y, cos p, -sin p cos y )`; position is the quad center (533-537).

## Dependencies

- `Overlay` virtuals - consumed by `OverlaySlipAngleFrontRear.h`, `OverlaySlipAngleRemote.h`, `OverlayDebug.h/.cpp` (keeps the default `getStack` of 0, 0).
- `stackWindow` / `stackRow` / `stackVr` - consumed by `Overlay.cpp:275, 362, 363, 399, 433`, `OverlaySlipAngleFrontRear.h:214` and `tests/telemetry_tests.cpp`.
- `Overlay::setWindowPosAndSize` / `saveWindowPosAndSize` - called by `windowProc` (`WM_MOVING`, `WM_SIZE`) and `configChanged`.
- `Overlay::canEnableWhileNotDriving` - consumed by `main.cpp:149`, before `configChanged` at 152.
- `Overlay::nudgeVr` - consumed by `main.cpp:497`.
- `handleConfigChange` - called at `main.cpp:321, 340, 365, 404, 458, 516`; calls `team_init()` each time.
- `OverlaySlipAngleFrontRear` - base of `OverlaySlipAngleRemote`; its scroll constants are used in `main.cpp`.
- `Config::getStringVec` - consumed by `TeamTelemetry.cpp:379` (`team_vars`) and `iracing.cpp:574-575` (`buddies`, `flagged`). All only iterate.
- `Config::getStringMap` - consumed by `OverlaySlipAngleFrontRear.h:91`. `Config::remove` and `team_names` have no app caller yet; phase 2 uses them, so they are not dead code to delete.
- `team_driver`, `team_myName` - consumed by `OverlaySlipAngleFrontRear.h:239-240`.
- `viewedPeer`, `team_viewedDriver` - still used by the Remote overlay; keep until phase 2.
- `iron.vcxproj` / `.filters` - header lists, not globbed.

## Conventions

- **Naming**: PascalCase classes, `m_` members, `g_` globals, camelCase functions, `team_*` runtime API, `Test-Xxx` smoke cases.
- **Imports**: relative quoted includes, `#pragma once`; `NOMINMAX` with `std::min/max`.
- **Style**: `Overlay.*`, `Config.*`, `TeamTelemetry.*`, `StackLayout.h` use `f( x )` spacing; `OverlaySlipAngleFrontRear.h` mostly uses `f(x)`. Match the file. Short comments that say why.
- **Encoding**: `OverlaySlipAngleFrontRear.h` is UTF-8 without BOM and contains degree and delta characters. `iron.vcxproj.filters` is UTF-8 with BOM. `StackLayout.h` and the PowerShell scripts are ASCII and must stay ASCII (use `[char]0x..`).
- **Error handling**: `HRCHECK` for DirectX; bad external data is ignored, at most one log line. Never print the team key.
- **Types**: plain structs with defaults; pure functions take `now` as a parameter.
- **Testing**: static `test_*` functions with `CHECK`, each called from `main()` in `tests/telemetry_tests.cpp`. Write a failing test before fixing a defect.
- **Commit**: branch only, body must include `docs/ideation/stacked-teammates/spec-phase-1.md`.

## Edge cases

- `StackedTeammates` missing, or not an object: `getStringMap` returns empty. The `stack` smoke case starts with an array there.
- Entries that aren't strings, or strings other than `above` / `below`: skipped. Covered by `Bad` and `Worse` in the smoke case.
- Row height under 30, and window height not divisible by the row count: covered in `test_stack_window`.
- VR height automatic and fixed, pitch 0/20/90, yaw 0/-30, empty stack unchanged: covered in `test_stack_vr`.
- Teammate idle, stale by 1 s, unknown, or with the user's own name: covered in `test_peer_by_name`. An empty `g_myName` with an empty key in the section is not covered.
- Row changing between sample and live data: only that row's `Trace` is reset (`OverlaySlipAngleFrontRear.h:266`).
- Stack changed in Move & resize, or while the overlay is disabled: handled by design (see Risks), not covered by a test.

## Risks

Open:

- **Leftover iRacing mapping on the Sim PC** blocks `smoke stack`, and will block phase 2's `smoke menu` too, since it uses the same `FakeSim`. Needs John.
- **The desktop session can become unavailable again.** Smoke also refuses if iRacing or the app is running there.
- **120 s limit** for a smoke case (`Invoke-Smoke` in `tests/sim-pc.ps1`). `Test-Stack` has many fixed waits. The renamed runs passed, but their duration was not recorded in the run record.
- **`Get-MovingRows` needs exact pixel equality** for rows that should be still, so timing hiccups could make it flaky. Three passes so far. Find the cause before loosening it.
- **Not covered by any automated check**: the VR panel on a headset, the "(relay)" label, the 40% dimming.

Resolved since the second scout, according to run 2: the rewritten `Test-Status` passes, and the simulated session has shown a real overlay window (with renamed mapping), including in the app as it was before this phase.

Handled in the current code; keep it that way when fixing things:

- `canEnableWhileNotDriving()` reads `g_cfg`, not a cached list, because `configChanged` returns early while disabled and `onConfigChanged` never runs then.
- `SetWindowPos` inside `configChanged` sends `WM_SIZE` synchronously, which saves and draws before `onConfigChanged`. `m_stackAbove` / `m_stackBelow` are therefore set before `setWindowPosAndSize`, and `onUpdate` uses its own cached names.
- Direct2D state survives `EndDraw`: `drawRow` pops its clip and resets the transform before returning. Do not add an early return in between.
- `OverlaySlipAngleRemote` overrides `stackedNames`, not only the count.
- `FakeSim` uses an auto-reset event, and `Test-Stack` starts the app before the session because `Wait-Page` waits for "iRacing isn't running".
- Unit tests run in the user's home folder on the Sim PC: never call `Config::save()` or `load()` there.

**Decision log**: no contradictions found between the logged reasons and the code. "Tests simulate an iRacing session through its shared memory" still holds, but it has a practical cost the log doesn't mention: the test can't run while another tool holds the mapping.

## Not checked

Nothing was built or run by this scout, and the Sim PC was not contacted. All pass/fail results are quoted from the run records and `implementation-notes-phase-1.html`. The four `run-2026-12-25*.html` / `.json` files are untracked run records; the commit step should decide on them deliberately. `CLAUDE.md` still describes the pre-stack behavior; the second scout noted that its update is planned in phase 2 (not rechecked).
