# Context Map: faster-smoke-tests

**Phase**: 2
**Gates**: 5/5 ready
**Verdict**: GO

Phase 2 was scouted read-only on the Mac at 7632efe (4988 lines in `tests/smoke.ps1`). Nothing was run on the Sim PC. `bun test tests/panel-rules.test.js` passes on the Mac (73 tests). Phase 2 line numbers are from before any phase 2 edit. The phase 1 sections at the end are kept as they were; their line numbers are from b7af2a6 and no longer fit.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Only `tests/smoke.ps1` changes. Every step that the spec names was found by its text and still means the same (table below). |
| Pattern familiarity | ready | The spec has no "Pattern to follow" paths. All five cases and the helpers they use were read. |
| Dependency awareness | ready | The edits are inside five `Test-*` functions, which only the `switch` in the run block calls. No shared helper changes. |
| Edge case coverage | ready | Concrete list under Risks: waits that read back the test's own file, `[1]` in PowerShell, order in `choices`, stale texts. |
| Test strategy | ready | `tests/sim-pc.sh smoke palette menu choices metrics stacks`, each case with `SMOKE_FORCE_FAIL=1`, `bun test tests/panel-rules.test.js`, `tests/sim-pc.sh unit`. |

Phase 1 was 5/5 ready, GO.

## Steps to change (phase 2)

All in `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/tests/smoke.ps1`.

### palette (`Test-Palette`, `:2130-2235`)

There are 16 `Drag-Metric` calls, as the spec says.

| Line | Text | Phase 2 |
| --- | --- | --- |
| 2163, 2165, 2167, 2172 | foreground, a clash, background, a full background | stay |
| 2175 | one that is there | remove |
| 2177 | to a new panel above | stays |
| 2178, 2179 | to a new panel below, back to the palette | remove |
| 2180 | to a new stack | stays, new layout |
| 2185 | to another panel | stays, new layout |
| 2186, 2187 | to the other row, the last one in front | remove |
| 2188 | to the palette | stays, new layout, note still `G-Forces removed` |
| 2189 | a stack's only one | remove |
| 2225, 2226 | a sixth panel, a fifth stack | remove |

- `:2170-2174` (`Add-Metrics`, `Remove-Metrics`) and `Click-Control 'who-me'` (`:2176`) stay.
- Expected values to change: `Get-Choices` `:2191`, the replacement `:2212`, `Get-Choices` after the restart `:2217`.
- The spec's layout table was checked by following the drags that stay, and it is right. After the button it is `inputs me|slip me / slip reference|brake me/speed me/yaw me`.
- The part "During a drag" (`:2193-2210`) still works by reading: `#chip-11-brake-mate1` is still in panel 11's background, panel 12's background is empty again after the drag to the palette, and Brake still clashes in its foreground, so a drop there still goes to the background.
- `$full` (`:2224`) is still used at the end. The scrolling drag sets `scrollTop = 0` itself and does not depend on the two removed drags. Adapt the comment "A list that is too long, and limits".

### menu (`Test-Menu`, `:3029-3260`)

- Checks to remove: `:3085`, `:3089`, `:3105`, `:3107`. `$none` and `$graphs` are still used by others.
- Actions to remove: `:3117-3122`. Before them the middle panel is `throttle me + speed me / slip reference + slip mate1`; the following steps need `slip mate1 / slip reference`.
- The replacement: `Set-Layout (New-Stack 1 '600 200 200 120' 'slip me', 'slip mate1 / slip reference', 'g reference'), (New-Stack 2 $two 'speed me') 'Bert', $odd`. This is the start's rectangle, `top` and ids (11 to 13, 21), so `$three` and `$two` stay valid. Without the mates, `Teammate 2 ($oddItem)` in the next step isn't there.
- Without the runtime: remove `:3247-3256`, from the `Select-Path` before `also to remove a metric` to `the only panel can't be removed`. `Assert-Relay $relay` stays. The case never exits that app itself; the run block's `finally` kills it, as today.
- The earlier check that the only metric can't be removed (`Move to background-|Remove-`) stays.

### choices (`Test-Choices`, `:3262-3428`)

- Loop over three layouts `:3266-3275`: one start with `$invalid`, no `$p = $null` and no `Exit-App`.
- `without panels in the file my slip angle is back` is `:3285-3286`. The new steps for `[1]` go directly after it, before `nobody can be a teammate yet`.
- Loop over ten graphs `:3347-3354`: `foreach ($i in 9..0)` becomes `9, 0`. All ten at once: stacks from `$ids[0..4]` and `$ids[5..9]` with ` me` added, expected `($labels[0..4] -join '|') + '/' + ($labels[5..9] -join '|')`.

### metrics (`Test-Metrics`, end `:2932-2942`)

- Remove `Exit-App $p`, `Start-App`, `Wait-Text 'status'` and the three checks `:2932-2937`. Keep `one is changed` before and `Write-Config $json; Load-Settings` after.
- `$places` is still used by the check after the first start.

### stacks (`Test-Stacks`, end `:2378-2386`)

- Remove the first `Exit-App $p`, `Start-App`, `Wait-Text`, `also after a restart` and `with its graph`. Then `and on screen`, `Assert-Relay $relay`, `Exit-App $p` follow each other.
- Don't confuse it with the earlier restart (`:2352-2355`, `both are in the same places after a restart`), which stays and is what the spec's table counts on.

## Key Patterns

No "Pattern to follow" references in the spec for phase 2. Helpers to reuse in `tests/smoke.ps1`:

- `:1471` `New-Stack`: id, `x y w h`, panels as `front + front / back`; panel ids are 10 x stack id + 1, 2...
- `:1492` `Set-Layout`: replaces the whole `Layout` section in the file, then sends `loadSettings`. Mates are empty unless given.
- `:1501` `Get-Layout`, `:1513` `Get-Mates`: read `config.json`, not the app.
- `:1567` `Get-Choices`: reads the page, with labels and names: `Slip Angle (Bert) / Slip Angle (Reference)`.
- `:1587` `Set-Metric`: two drops on the page (add behind, remove the old one), so two saves.
- `:3033` `Wait-Layout` and `:3077` `Wait-Middle` in `menu` are both built on `Get-Layout`.
- `:3288-3290` in `choices`: the pattern to change something in the file by hand (`Get-ConfigJson`, `Add-Member -Force`, `Write-Config`, `Load-Settings`).

## Dependencies

Phase 2
- `Test-Palette`, `Test-Menu`, `Test-Choices`, `Test-Metrics`, `Test-Stacks` — consumed by → the `switch` in the run block of `tests/smoke.ps1` only
- `Drag-Metric`, `Wait-Middle`, `Assert-Middle` — nested in their cases, no other consumers
- Coverage that the cuts lean on, all present and called: `tests/telemetry_tests.cpp:4461` `test_layout_damaged`, `:4935` `test_metric_drops`, `:5086` `test_metrics_convert`, `:5155` `test_metric_commands`; `testdata/metric_drops.json` has the refusals (`AlreadyHere`, `TooManyPanels`, `TooManyStacks`), `Promoted`, `Full` and the clashes of Inputs with its lines; `tests/panel-rules.test.js` runs the same cases on the page's copy
- `choices` still covers full stacks by the buttons (`after which both buttons are disabled`, `after which its button is disabled`) and by refused commands
- Phases 3 and 4 work on the same file and expect these cuts to be in

## Conventions

Phase 2
- **Texts**: assertion texts are lower-case and often continue the one before ("and...", "nor..."). After a removal, read the neighbours and reword only a text that no longer makes sense.
- **Pull request**: the table "What is lost" from the spec goes into it. The contract's last criterion is that John reads it there.
- **Working tree**: `sim-pc.sh` syncs the working tree, so uncommitted edits are tested.

From phase 1
- **Naming**: PowerShell `Verb-Noun` for helpers, `Test-<Case>` for cases, nested functions for helpers of one case. `$script:` for shared state (`$script:started`, `$script:flip`, `$script:items`).
- **Language level**: Windows PowerShell 5.1 (`powershell.exe`), whose `Add-Type` compiles with the old C# 5 compiler. Existing code declares `out` variables first; no `out int x`, `$""`, `?.` or expression bodies.
- **Style**: short comment above a function saying why; compact one-line functions; assertion texts are lower-case sentences that log as `ok: ...`.
- **Error handling**: `$ErrorActionPreference = 'Stop'`, `throw` with a plain sentence. Readers that may hit a half-written file return `$null`. Win32 helpers restore the DPI context in `finally`.
- **Types**: page replies are JSON via `returnByValue`; comparisons use `-ceq`.
- **Testing**: no unit tests for the scripts. Cases run one after the other, each in its own process, in the real desktop session.
- **Repo rules**: work only in this worktree; the test script syncs the working tree, not HEAD, so uncommitted changes are tested. Never stop another run or an app the run didn't start.

## Risks

Phase 2
- **Waiting on the test's own write.** After `Set-Layout`, `Get-Layout` and `Get-Mates` are true at once, because the test wrote that file itself. In `menu`, `Wait-Middle` after the new `Set-Layout` would prove nothing, and the next menu could open with the old metrics. Wait for the page: `Get-Choices` equal to `Slip Angle|Slip Angle (Bert) / Slip Angle (Reference)|G-Forces (Reference)/Speed`. The same goes for `speed me` and the ten graphs in `choices`.
- **choices, `[1]`**: wait until the page shows `Speed` before writing `[1]`, or the check passes on the old Slip Angle.
- **choices, writing `[1]`**: the file must hold `"Layout": [1]`, not `1`. PowerShell unrolls arrays of one element easily; use `@(1)` as the member's value, and look at the written text once.
- **choices, after `[1]`**: `Layout` in the file is still an array during the team name step (`:3288-3291`), which writes the file back and loads it again. The later `Set-Layout` replaces the section. The app reads a section of the wrong type as absent (`Config.cpp:164-172`), and `loadSettings` runs the same `convertLayout()` and `loadLayouts()` as a start (`main.cpp:924-931`), so this should work; it has not been tried in a running app.
- **choices, first start**: the steps after it use panel id 1 (`remove-1`, `Set-Metric 1`). It comes from `orStartLayout()`, so `$invalid` should give the same id as `[1]` did. If not, find out why.
- **choices, two graph changes**: `Set-Metric 11` takes the old metric from the page's state. If all ten labels are checked first, wait until the page shows only `Slip Angle` before changing it to `gear`.
- **metrics without the restart**: the old settings are now written while the first app still runs. `Get-Layout` equal to `$new` means that the app's last write can be parsed; the app has no other reason to save then, as far as the code read shows. If the step becomes unreliable, look for a save after it instead of adding a sleep.
- **stacks**: `Assert-Relay` stays before `Exit-App`.
- **menu texts**: `also not for one from the foreground` follows the removed `nor for a sixth one in the background` and would then seem to be about the foreground. It checks that the background is full, so reword it.
- **palette, first failure**: a wrong layout in one drag makes all later ones fail too. Look at the first failure, and derive values from the drags, never from what the app says.
- **update stays alone.** Main already has 13d6294 (#55), which removes the wait for the web view in `Test-Update` and changes `ControlPanel.cpp`. This branch doesn't have it yet. Don't touch that line here, so that the merge has no conflict.
- **Forced failure**: `SMOKE_FORCE_FAIL=1` flips the first Assert after `$script:flip` is set. In `palette`, `menu` and `choices` that line stays; keep it in `choices` after the single start.
- **For phase 4**: there are 24 cases now (`drivers` was added), while the contract's checks name 23.
- No contradictions found between the decision log and the code. The claim that `graphs` doesn't check background colors was not checked again.

## Phase 1 findings (kept, line numbers from b7af2a6)

Phase 1 is merged as 53df05f (#54). Its results are in `docs/ideation/faster-smoke-tests/implementation-notes-phase-1.html`: `smoke all` passed 24 of 24 in 477 s, against roughly 534 s before.

### Gates of phase 1

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Only `tests/sim-pc.ps1` (lines 213, 245-254) and `tests/smoke.ps1` change; every helper the spec names was found and read (lines below). |
| Pattern familiarity | ready | The spec has no "Pattern to follow" paths. The helpers to change and an in-file precedent for `Add-Type -OutputAssembly` (`smoke.ps1:4234`) were read. |
| Dependency awareness | ready | `sim-pc.sh:59` runs `sim-pc.ps1`, which runs `smoke.ps1` for each case (`sim-pc.ps1:204`); `check.sh` calls `sim-pc.sh`. Callers of the shared helpers are mapped below. |
| Edge case coverage | ready | Concrete list under Risks: stale sockets, page exceptions, half-written config, resize drags, edge scrolling, note timing, DLL hash and loading. |
| Test strategy | ready | The smoke cases are the tests: per-part commands in the spec, then `tests/sim-pc.sh smoke all`, the forced failure of `lineup`, and `bash tests/check-test.sh`. |

### Key patterns of phase 1

**`/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/tests/sim-pc.ps1`**
- `:197-231` `Invoke-Smoke`: scheduled task, result poll at `:213` (250 ms, to 50), 120 s deadline for each case.
- `:245-254` the `'smoke'` branch: `$failed = @()`, loop with a `$clock` for each case, `== PASS|FAIL <case> (N s)`, then `if ($failed) { throw }`. Start `$total` beside `$failed`; print `== TOTAL N s` between loop and throw. `trap` (`:12`) prints the `FAIL: smoke ...` line, so TOTAL comes before it.
- The contract's checks depend on the existing `== PASS <case> (` line. Phase 4 later appends `, limit 300 s` to TOTAL, so keep the number as the third field.

**`/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/tests/smoke.ps1`** (4410 lines then)
- `:25-29` `Assert`: consumes `$script:flip` (forced failure) on the first Assert after it is set. `Wait-Until` ends in one Assert, so replacing an Assert by a `Wait-Text` keeps this working.
- `:31-42` `Wait-Until`: 100 ms sleep at `:38`.
- `:44-1119` `Add-Type -ReferencedAssemblies System.Drawing, System.Core, System.Web.Extensions -TypeDefinition @'...'@`. Types: Win, VrSlot, FakeWindow, Lap, Ibt, Garage61, LapFile, FakeSim, FakeRelay, FakeUpdateServer, TestMsi.
- `:108-127` `Print` / `Pixels`: `new Bitmap(w, h)` is already `Format32bppArgb`, so `LockBits` in that format needs no conversion. There is no `using System.Drawing.Imaging`.
- `:367-374` `Click` (100 and 50 ms); `:390-405` `Mouse` (100 and 50 ms); `:407-414` `DragIn`.
- `:1123` `Write-Config`; `:1126` `Start-App`; `:1147` `Get-Enabled`; `:1153-1175` `Invoke-Page`; `:1179` `Wait-Text` (catches page errors); `:1183` `Wait-Page`; `:1187` `Exit-App`; `:1209` `Get-Setting`; `:1259` `Set-Layout`; `:1268` `Get-Layout`; `:1316` `Send-Ignored`.
- `:1353-1361` `Move-To` calls `[Win]::Mouse`; `:1369-1376` `Move-PanelTo` calls only `Move-To`.
- `:1895-1909` `Drag-Metric`, nested in `Test-Palette`.
- `:4217-4226` `Wait-Restarted`, which calls `Wait-Page` itself: drop the connection before that line.
- `:4363-4410` the run block with cleanup.

### Dependencies of phase 1

- `tests/sim-pc.ps1` — consumed by → `tests/sim-pc.sh:54,59` (copied and run over SSH; output goes through `tee`, with CRLF)
- `tests/sim-pc.sh` output and exit code — consumed by → `tests/check.sh:102-106`, contract acceptance checks, `installer/release.sh` (only `package`). `tests/check-test.sh` uses a stand-in and is unaffected.
- `tests/smoke.ps1` — consumed by → `tests/sim-pc.ps1:204` only
- `Invoke-Page` — consumed by → nearly every helper and all cases, including `Get-Text`, `Get-Value`, `Click-Control`, `Move-To`, `Load-Settings`, `Switch-Vr`, `Exit-App`
- `Start-App` — also starts second copies that exit at once (`Test-Window` `:1655`, `:1661`); dropping the connection there costs only a reconnect
- `[Win]::Mouse` — consumed by → `Move-To` `:1360`, `DragIn` `:409-413`
- `[Win]::DragIn` — consumed by → `window` `:1624`, `:1631`, `:1690`; `menu` `:2875`; `zoom` `:3575`, `:3640`
- `Win.Click` — consumed by → `ClickIn`, `ClickMenuItem` (`gear`, `menu`, `vrstacks`, `update`)
- `Win.Pixels` — consumed by → `Capture` / `CaptureBoth`, so by every pixel check
- `config.json` reads — 34 lines matched `Get-Content ... $Config` then; besides those the spec named: `Set-Layout` `:1260`, `Get-Layout` `:1271`, `Send-Ignored` `:1318`, `:1321`, `Drag-Metric` `:1896`, `:1906`. They now go through `Read-Config` and `Get-ConfigJson`.
- Later phases of this project build on these helpers and on the TOTAL line.

### Risks of phase 1

Page connection
- A JavaScript exception in the page (`exceptionDetails`, `:1171`) is a valid reply, not a connection failure. Keep the text `page error: ...` and never resend. Whether the connection is kept or dropped after it, no resend may follow.
- Resend only if the target differs from the one the socket was for. `webSocketDebuggerUrl` holds the target's id; store it with the socket and compare it after a new lookup.
- `Test-Window` covers the hard cases: closed and reopened windows (`:1638-1660`), a close during loading (`:1666-1672`) and a killed browser (`:1675-1678`). It also asserts that no `msedgewebview2` process remains within 5 s (`:1651`, `:1670`, `:1682`). A socket held open is new there; if that slows the browser's exit, drop the connection before the close rather than raising the limit.
- DevTools can send messages without an `id` (such as detach events); skip them. A message can span several frames, so keep the `EndOfMessage` loop inside the loop over messages.
- The 5 s limit is for a whole call. A dead socket that hangs would use all of it, longer than many 2-3 s `Wait-Text` limits.
- `Exit-App`: drop the connection after the click and before `WaitForExit`. In `updateinstall` the app also exits by itself after a click on Update (`:4324-4328`, `:4345-4347`); `Wait-Restarted` must drop the socket.

Config reads
- The app writes in place with `fopen("wb")` (`util.h:94-104`): a reader can see an empty or partial file, and a reader that denies writing would make the save fail. So open with `FileShare` ReadWrite and Delete; `[IO.File]::ReadAllText` does not share writing.
- `Get-ConfigJson` must throw, or return null, after its 10 tries, and `Get-Enabled`, `Get-Setting` and `Get-Layout` must still give `$null` then.
- `toggles` writes `{ broken` on purpose (`:1462`). Reads after it are in `Wait-Until` loops, so 100 ms of retries does no harm.
- Raw comparisons with `$saved` need the unparsed text (`Read-Config`), not `Get-ConfigJson`. They could catch a half-written file; shorter waits before them make that likelier.

Shorter waits
- `Move-PanelTo` reaches `Win.Mouse` only through `Move-To`, so `Move-To` needs optional times to pass on. The page scrolls 6 px per animation frame while the mouse is near the edge (`ui/panel.html:1014-1018`, `:1044`), and the loop has 20 moves (`smoke.ps1:1373`).
- `DragIn`: when resizing by the lower right corner (`:1624`, `:1690`) left and top stay the same, so compare all four values of `Rect`, or the wait always takes its full 100 ms. In `menu` `:2875` nothing moves, so the full 100 ms is expected.
- `palette` reads the page right after a move in more places than `Drag-Metric`: `:1941` (note) and `:1942` (drop area text), and `:1908` (`$leftovers`). If one becomes unreliable, raise that wait only.
- `Wait-Text 'note' $hint 1` can pass on the text from before the drag if the drop hasn't been handled. The checks after it (layout or the 400 ms sleep) still catch a wrong result; don't shorten that sleep.
- Leave sleeps that prove nothing happens: 500 ms in `menu` (`:2876-2891`), 400 ms in `palette` (`:1905`, `:1950`), and those that fill graphs.

Compiled C#
- The app is in `x64\Release\`, so the DLL folder is `Split-Path (Split-Path $Exe)`, which is `x64\`. `Sync-Tree` skips it (`sim-pc.ps1:54`).
- `Add-Type -Path` locks the DLL while the process lives. Delete older ones before or after loading only by name, never the current one. Cases run one at a time, so no other process should hold an old one.
- With `-OutputAssembly` the types aren't loaded into the session, so `Add-Type -Path` must follow also after a fresh compile. Load `System.Drawing` and `System.Web.Extensions` explicitly.
- Hash the exact string that is compiled. Keep the source in a single-quoted here-string, or `$` in it would expand.
- A new unsigned DLL on disk could draw Defender's attention; this project has had such detections. If it does, report it and don't add an exclusion.

Pixels
- `LockBits` rows must be copied by `Stride`. Check equality with `GetPixel` once on a real capture, then remove the check. `UnlockBits` belongs in `finally`.

General
- No assertion may be removed, weakened or reordered in phase 1; duplicate steps are phase 2.
- Measure each part before and after, and take out a part that saves almost nothing. `sim-pc.sh` waits for other sessions' runs, so use the times it prints for cases and TOTAL, not the wall time of the command.
- `smoke all` was estimated at about 413 s before the changes, plus sync, build and waiting. Run it in the background: a foreground command is limited to 600 s.
- No contradictions found between the decision log and the code. The claims about run times come from the contract and were not measured here.
