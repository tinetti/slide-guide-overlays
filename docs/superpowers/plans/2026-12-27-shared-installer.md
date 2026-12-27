# Shared Installer Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One installer for everyone, without a team key inside, that asks for the key once and never changes a saved one.

**Architecture:** Small functions in `installer/setup.ps1` find, check and save the key; the user stage calls them around the existing elevated stage. `tests/sim-pc.ps1` extracts those functions from the script by name and tests them, as it does now for `Merge-Overrides`. The options that bake in a key or settings are removed.

**Tech Stack:** Windows PowerShell 5.1, Windows Forms, IExpress.

**Spec:** `docs/superpowers/specs/2026-12-27-shared-installer-design.md`

## Global Constraints

- Installer scripts stay ASCII-only and run on Windows PowerShell 5.1.
- The key is never logged, shown, committed or passed on a command line. Tests use a made-up key and don't print it.
- A valid key is exactly 64 hex characters after trimming. Any non-empty saved `General.team_key` counts as present and is never changed.
- `config.json` is written as UTF-8 without BOM.
- Work in `.worktrees/feat-shared-installer`.

## Review Focus

- Names with non-ASCII letters (`Jörg`) in the config survive saving the key. Test in Task 1.
- `Layout` with one stack of one panel stays arrays after saving. Test in Task 1.
- A key pasted with a line break or spaces around it is accepted. Test in Task 1.
- Valid JSON of the wrong shape (`[1]`, `{"General":[]}`) counts as damaged and stays unchanged. Test in Task 1.
- An old per-user config with a key, not migrated yet: setup must not ask. Test in Task 1.

---

### Task 1: Setup asks for the key and saves it

**Files:**
- Modify: `installer/setup.ps1` (replace `Merge-Overrides`; user stage)
- Test: `tests/sim-pc.ps1` (replace `Test-Overrides` with `Test-TeamKey`, called by `Test-Installer`)

**Interfaces (produces, all in `setup.ps1`):**
- `Read-Settings([string]$path)`: the config as an object; an empty object if the file is missing or blank; throws if it isn't a JSON object or `General` isn't an object.
- `Get-KeyState([string]$path)`: `'missing'`, `'present'` or `'unreadable'`.
- `Get-ActiveConfig([string]$new, [string]$old)`: `$new` if it exists or `$old` doesn't, otherwise `$old`.
- `ConvertTo-TeamKey([string]$text)`: the trimmed key, or `''` if invalid.
- `Save-TeamKey([string]$path, [string]$key)`: creates the folder and file if needed; does nothing if a key is present.
- `Read-TeamKey()`: shows the dialog; returns a valid key, or `''` for Skip, Esc or closing it.

- [ ] **Step 1: Write the failing test.** `Test-TeamKey` loads the first five functions through the AST like `Test-Overrides` did, and uses a temp folder that it removes in `finally`. With `$key = '0123456789abcdef' * 4`, assert:

| Input | Expected |
|---|---|
| `Get-KeyState`: no file, blank file, `{}`, `{"General":{"team_key":""}}` | `missing` |
| `Get-KeyState`: `{"General":{"team_key":"old"}}` | `present` |
| `Get-KeyState`: `{"General":`, `[1]`, `{"General":[]}` | `unreadable` |
| `Get-ActiveConfig`: only old exists / both exist / neither exists | old / new / new |
| `ConvertTo-TeamKey`: `"  $key``r``n"`, uppercase key | the trimmed key, case kept |
| `ConvertTo-TeamKey`: empty, 63 characters, 65 characters, 64 with a `g`, a space in the middle | `''` |
| `Save-TeamKey`: file and folder missing | file has the key and no BOM |
| `Save-TeamKey`: config with key `old` | file bytes unchanged |
| `Save-TeamKey`: damaged config | throws, file bytes unchanged |
| `Save-TeamKey`: `team_name` `Jörg` (built with `[char]0xF6`), `relay_port` 1234, `scroll_speed` 0.35, `Layout` with one stack of one panel | key added, values equal, `stacks` and `panels` still arrays in the JSON text |

- [ ] **Step 2: Run it.** `tests/sim-pc.sh installer`. Expected: FAIL, `No Read-Settings in setup.ps1`.

- [ ] **Step 3: Implement the five functions**, and remove `Merge-Overrides` and the block that reads `config_overrides.json` and `team_key.txt`.

- [ ] **Step 4: Run it again.** Expected: `PASS: installer`.

- [ ] **Step 5: Implement `Read-TeamKey` and connect the user stage.** Form in the style of `Show-Dialog`, with a masked `TextBox` (`UseSystemPasswordChar`) that has focus, and buttons `Continue` (default) and `Skip` (Esc). Text:
  - Label: `Paste the team key to share data with your teammates. You only need to do this once.`
  - Invalid key: `That isn't a team key. It has 64 characters, only 0-9 and a-f. Copy the whole key and paste it again.` The dialog stays open.

  Order in the user stage: Install click; `Get-KeyState (Get-ActiveConfig $newConfig $oldConfig)`; `Read-TeamKey` only when `missing`; the `Wait-Closed` calls; elevation; migration; `Save-TeamKey $newConfig` if a key was entered. If saving fails, the install still finishes. Add to the final message:
  - Skipped: `Team sharing is off. To turn it on, run this installer again and paste the team key.`
  - Unreadable or saving failed: `Your settings file could not be read or changed, so setup left it alone. Team sharing may not work.` with the warning icon.

- [ ] **Step 6: Run `tests/sim-pc.sh installer` again** (expected `PASS: installer`) **and commit:** `ask for the team key during setup`.

### Task 2: Only one package, never with a key

**Files:**
- Modify: `installer/build-installer.ps1`, `tests/sim-pc.ps1` (`Test-Installer`), `.gitignore`, `installer/README.txt`, `CLAUDE.md`
- Delete: `installer/users/`

- [ ] **Step 1: Write the failing test.** In `Test-Installer`, assert that `(Get-Command <build-installer.ps1>).Parameters` has neither `TeamKeyFile` nor `ConfigFile`. The existing comparison of staged and installed files already fails on any extra file, including a key file.
- [ ] **Step 2: Run `tests/sim-pc.sh installer`.** Expected: FAIL on `TeamKeyFile`.
- [ ] **Step 3: Remove both parameters**, their staging code, the output name suffix and the `team_key.txt` cleanup. Delete `installer/users/`. Add `PAULY_AND_AUSTIN_OPEN_THIS.txt` to `.gitignore` and keep the `team_key` patterns.
- [ ] **Step 4: Update the docs.** README.txt: a TEAM KEY section (asked once, kept by updates, Skip and run setup again, how to replace it by removing `team_key` from `config.json`). CLAUDE.md: the installer paragraph and what the `installer` test covers.
- [ ] **Step 5: Run `tests/sim-pc.sh installer` and `git grep -n -e TeamKeyFile -e ConfigFile -e Merge-Overrides -e config_overrides -- installer tests CLAUDE.md`.** Expected: PASS; matches only in the new assertion.
- [ ] **Step 6: Commit** `build one installer without a key`, push, and open a PR with the test output.

### Task 3: Hand it out (after John merges the PR)

- [ ] **Step 1: Check the dialog by hand.** John, on the Sim PC with the app closed: rename `%APPDATA%\SlideGuideOverlays\config.json`, run the installer, try a wrong key, then the right one. Check that the window no longer says team sharing isn't set up. Run the installer again: it must not ask. Put the original config back.
- [ ] **Step 2: Publish the installer** with `installer\publish.ps1` from an up-to-date `main` on the Sim PC.
- [ ] **Step 3: Create and upload the text file.** In one PowerShell pipeline on the Sim PC, write `PAULY_AND_AUSTIN_OPEN_THIS.txt` to the `.secrets` folder from `C:\Users\john\.secrets\team_key.txt`, without printing it. Check only that exactly one line matches `^[0-9a-fA-F]{64}$`. Upload it with `rclone copyto` to the folder `publish.ps1` uses, then delete the local copy. Text around the key:

      1. Run SlideGuideOverlaysSetup.exe from this folder and click Install.
      2. When it asks for the team key, copy the line below and paste it there.
      3. Click Continue. You only need to do this once.

      <key>

      Please don't share this key. Tell John when you're done, so this file can be deleted.

- [ ] **Step 4: After both have installed,** John deletes the file from Drive and Drive's trash.
