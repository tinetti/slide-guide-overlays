# Implementation Spec: Faster Smoke Tests - Phase 1: Faster test script

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

A smoke case spends much of its time in the script, not in the app: a new connection for each page call, 150 ms for each mouse move, polls every 100 ms, C# compiled for each case, and `GetPixel` for each pixel. This phase makes those faster without changing what any case checks, and prints the total time that all later phases are measured with.

Only `tests/` changes. No assertion is removed, weakened or reordered. Do the parts in the order below and write down what each saved (the time of the cases named in its feedback loop, before and after). A part that saves almost nothing is taken out again and noted.

## Decisions Considered and Rejected

- **Cut time from the smoke tests** — rejected: delete unit tests that smoke tests cover. All unit tests take under 3 s.
- **Keep every case in the full run** — rejected: separate quick and slow sets. The everyday run would no longer cover everything.
- **One process for each case stays** — rejected: one app or PowerShell process for all cases. A failed case would affect the next ones.
- **Cases run one after the other** — rejected: at the same time. One desktop and mouse, one iRacing shared memory, a single-instance app.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh smoke vrlayer` (about 6 s plus sync and build)

**Playground**: the Sim PC, through `tests/sim-pc.sh`. Runs wait for each other by themselves. Never stop another session's run, and never touch a running app that the run didn't start.

**Why this approach**: the script can only be tried in the real desktop session, and `vrlayer` is the shortest case that uses the page.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `tests/sim-pc.ps1` | Total time of a smoke run; result poll every 50 ms |
| `tests/smoke.ps1` | Lasting page connection, shared reads of config.json, shorter waits, compiled C#, faster pixels |

## Implementation Details

### Total time

**Overview**: `tests/sim-pc.ps1`, in the `'smoke'` branch at the end. One stopwatch starts beside `$failed = @()` (after sync and build). After the loop and before the `throw`, so also when a case failed:

```powershell
Write-Host "== TOTAL $([int][Math]::Ceiling($total.Elapsed.TotalSeconds)) s"
```

The format is fixed: `== TOTAL 170 s`, no parentheses. The acceptance check reads the third field. In the same file the result poll in `Invoke-Smoke` goes from 250 to 50 ms.

**Feedback loop**: run `tests/sim-pc.sh smoke vrlayer`, then with `SMOKE_FORCE_FAIL=1`. Both print the total, and the second still ends with `FAIL: smoke vrlayer`.

### One lasting page connection

**Overview**: `Invoke-Page` looks up the page and opens a WebSocket for every call. Keep one socket in `$script:page`.

**Implementation steps**:

1. Split it: `Connect-Page` looks up the target (still throws `the page is not there`) and connects; `Invoke-Page` uses `$script:page` if there is one, otherwise connects.
2. Every message gets a new `id`. Read messages until the one with that `id` and skip others.
3. `Start-App`, `Exit-App` (after the click) and `Wait-Restarted` drop the connection. So does any error or timeout, because a late reply would be left in it.
4. A page that was closed and opened again (window closed, web view recreated) is a new target. When a call on a kept socket fails, look the target up again. Only if it is another page than the one the socket was for, send the call once more, on the new page. Never send it twice to the same page: a click would count twice. In every other case throw as now.
5. Keep the 5 s limit for each call, and the error text for exceptions in the page.

**Feedback loop**:

- **Experiment**: a case with few restarts, one that closes and reopens the window, and one that restarts the app by itself.
- **Check command**: `tests/sim-pc.sh smoke choices window updateinstall`

### Reads of config.json that don't block the app

**Overview**: the app rewrites `config.json` in place. More frequent polls could collide with that. Add `Read-Config`, which opens it with `FileShare` ReadWrite and Delete and returns the text, and `Get-ConfigJson`, which parses it and tries again every 10 ms, at most 10 times, while the text is empty or damaged. Use them in `Get-Setting`, `Get-Enabled` (which must keep returning null while it can't be read) and the cases' own `Get-Content -Raw -Encoding UTF8 $Config`. `toggles` damages the file on purpose: leave its own reads as they are where that matters.

Do this before the shorter polls.

### Shorter waits

- `Wait-Until`: 100 to 25 ms.
- `Win.Click`: 100 and 50 ms to 20 and 20. `Win.Mouse`: 100 and 50 ms to 30 and 30.
- `Win.Mouse` gets an overload with the two times. `Move-PanelTo` keeps 100 and 50 ms where it scrolls at the edge, because the page scrolls by time and the loop has only 20 moves. `DragIn` reads the window's place after its move, so wait there until it has changed, at most 100 ms.
- `Drag-Metric` in `palette` reads the note right after the release: use `Wait-Text 'note' $note 1`.
- Don't change sleeps that prove that something does *not* happen, such as the 500 ms in `menu` and the 400 ms in `palette`.

If a case becomes unreliable, raise that one wait again instead of adding a retry.

**Feedback loop**: `tests/sim-pc.sh smoke menu palette choices move zoom gear`, three times in a row without a failure.

### C# compiled once

**Overview**: the big `Add-Type` block runs for each case. Put the source in a variable and its SHA-256 in the name of a DLL: `x64\smoke-<first 16 hex digits>.dll` in the project folder (two levels above `$Exe`'s file; `Sync-Tree` leaves `x64\` alone). If it isn't there, compile to a temporary name in that folder, move it into place and delete older `smoke-*.dll`. Then `Add-Type -Path`. The referenced assemblies must be loaded too (`System.Drawing`, `System.Web.Extensions`). If compiling to a file fails, the case fails: no silent fallback.

**Feedback loop**: `tests/sim-pc.sh smoke vrlayer` twice; change a comment in the C# source and run it again: there is one new DLL and the old one is gone.

### Faster pixels

`Win.Pixels`: `LockBits` with `Format32bppArgb` and `Marshal.Copy`, row by row by the stride. The values must be the same as `GetPixel(x, y).ToArgb()`: check it once in a temporary assertion on a real capture, then remove that.

**Feedback loop**: `tests/sim-pc.sh smoke graphs gear metrics`

## Testing Requirements

The smoke cases are the tests. No unit tests change.

- [ ] `tests/sim-pc.sh smoke all` passes, and its total goes into the notes, next to the 413 s from before
- [ ] `SMOKE_FORCE_FAIL=1 tests/sim-pc.sh smoke lineup` still reports the failure

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Page connection | A click runs twice | Resending after an error | A test passes or fails for the wrong reason | Resend only to another page |
| Page connection | Reply of an earlier call | A call timed out | Wrong value | Ids, and drop the connection after a timeout |
| Compiled C# | Old DLL | C# source changed | Tests run old helpers | The hash is in the name |
| Shorter polls | A half-written config.json | The app is saving | Random failure | `Get-ConfigJson` tries again |
| Shorter mouse waits | The page misses a move | Busy PC | Random failure | Three runs in a row; raise that one wait |

## Validation Commands

```bash
tests/sim-pc.sh smoke all
SMOKE_FORCE_FAIL=1 tests/sim-pc.sh smoke lineup   # must fail, with "(forced to fail)"
bash tests/check-test.sh
```
