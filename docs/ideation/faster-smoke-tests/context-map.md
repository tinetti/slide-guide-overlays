# Context Map: faster-smoke-tests

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Scouted read-only on the Mac at b7af2a6. Nothing was run on the Sim PC, so its reachability and the 413 s baseline are not verified. Line numbers are from before any phase 1 edit.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Only `tests/sim-pc.ps1` (lines 213, 245-254) and `tests/smoke.ps1` change; every helper the spec names was found and read (lines below). |
| Pattern familiarity | ready | The spec has no "Pattern to follow" paths. The helpers to change and an in-file precedent for `Add-Type -OutputAssembly` (`smoke.ps1:4234`) were read. |
| Dependency awareness | ready | `sim-pc.sh:59` runs `sim-pc.ps1`, which runs `smoke.ps1` for each case (`sim-pc.ps1:204`); `check.sh` calls `sim-pc.sh`. Callers of the shared helpers are mapped below. |
| Edge case coverage | ready | Concrete list under Risks: stale sockets, page exceptions, half-written config, resize drags, edge scrolling, note timing, DLL hash and loading. |
| Test strategy | ready | The smoke cases are the tests: per-part commands in the spec, then `tests/sim-pc.sh smoke all`, the forced failure of `lineup`, and `bash tests/check-test.sh`. |

## Key Patterns

No "Pattern to follow" references in the spec. Code to change:

**`/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/tests/sim-pc.ps1`**
- `:197-231` `Invoke-Smoke`: scheduled task, result poll at `:213` (250 ms, to 50), 120 s deadline for each case.
- `:245-254` the `'smoke'` branch: `$failed = @()`, loop with a `$clock` for each case, `== PASS|FAIL <case> (N s)`, then `if ($failed) { throw }`. Start `$total` beside `$failed`; print `== TOTAL N s` between loop and throw. `trap` (`:12`) prints the `FAIL: smoke ...` line, so TOTAL comes before it.
- The contract's checks depend on the existing `== PASS <case> (` line. Phase 4 later appends `, limit 300 s` to TOTAL, so keep the number as the third field.

**`/Users/tinetti/Projects/slide-guide-overlays/.worktrees/ideation-faster-smoke-tests/tests/smoke.ps1`** (4410 lines)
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

## Dependencies

- `tests/sim-pc.ps1` — consumed by → `tests/sim-pc.sh:54,59` (copied and run over SSH; output goes through `tee`, with CRLF)
- `tests/sim-pc.sh` output and exit code — consumed by → `tests/check.sh:102-106`, contract acceptance checks, `installer/release.sh` (only `package`). `tests/check-test.sh` uses a stand-in and is unaffected.
- `tests/smoke.ps1` — consumed by → `tests/sim-pc.ps1:204` only
- `Invoke-Page` — consumed by → nearly every helper and all cases, including `Get-Text`, `Get-Value`, `Click-Control`, `Move-To`, `Load-Settings`, `Switch-Vr`, `Exit-App`
- `Start-App` — also starts second copies that exit at once (`Test-Window` `:1655`, `:1661`); dropping the connection there costs only a reconnect
- `[Win]::Mouse` — consumed by → `Move-To` `:1360`, `DragIn` `:409-413`
- `[Win]::DragIn` — consumed by → `window` `:1624`, `:1631`, `:1690`; `menu` `:2875`; `zoom` `:3575`, `:3640`
- `Win.Click` — consumed by → `ClickIn`, `ClickMenuItem` (`gear`, `menu`, `vrstacks`, `update`)
- `Win.Pixels` — consumed by → `Capture` / `CaptureBoth`, so by every pixel check
- `config.json` reads — 34 lines match `Get-Content ... $Config`. Besides those the spec names: `Set-Layout` `:1260`, `Get-Layout` `:1271`, `Send-Ignored` `:1318`, `:1321`, `Drag-Metric` `:1896`, `:1906`. List them with `rg -n 'Get-Content.*\$Config' tests/smoke.ps1`.
- Later phases of this project build on these helpers and on the TOTAL line.

## Conventions

- **Naming**: PowerShell `Verb-Noun` for helpers, `Test-<Case>` for cases, nested functions for helpers of one case. `$script:` for shared state (`$script:started`, `$script:flip`, `$script:items`). `$script:page`, `Connect-Page`, `Read-Config` and `Get-ConfigJson` are unused so far.
- **Language level**: Windows PowerShell 5.1 (`powershell.exe`), whose `Add-Type` compiles with the old C# 5 compiler. Existing code declares `out` variables first; no `out int x`, `$""`, `?.` or expression bodies.
- **Style**: short comment above a function saying why; compact one-line functions; assertion texts are lower-case sentences that log as `ok: ...`.
- **Error handling**: `$ErrorActionPreference = 'Stop'`, `throw` with a plain sentence. Readers that may hit a half-written file return `$null`. Win32 helpers restore the DPI context in `finally`.
- **Types**: page replies are JSON via `returnByValue`; comparisons use `-ceq`.
- **Testing**: no unit tests for the scripts. Cases run one after the other, each in its own process, in the real desktop session.
- **Repo rules**: work only in this worktree; the test script syncs the working tree, not HEAD, so uncommitted changes are tested. Never stop another run or an app the run didn't start.

## Risks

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
- No assertion may be removed, weakened or reordered in this phase; duplicate steps are phase 2.
- Measure each part before and after, and take out a part that saves almost nothing. `sim-pc.sh` waits for other sessions' runs, so use the times it prints for cases and TOTAL, not the wall time of the command.
- `smoke all` is estimated at about 413 s before the changes, plus sync, build and waiting. Run it in the background: a foreground command is limited to 600 s.
- No contradictions found between the decision log and the code. The claims about run times come from the contract and were not measured here.
