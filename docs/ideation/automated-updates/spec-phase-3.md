# Implementation Spec: Automated Updates - Phase 3: Release command

**Contract**: ./contract.md
**Estimated Effort**: M

## Technical Approach

`installer/release.sh` runs on the Mac. It checks that a release is allowed, has the Sim PC build and test one package with a version, copies that exact package back, signs it with `installer/sign-update.sh` (phase 1) and publishes both files as a GitHub release.

`tests/sim-pc.sh` gets a `package <version>` command for the Windows part. The release is created as a draft and published only when both files are uploaded, so the app never sees half a release.

**Never publish a release, push a tag or create the real signing key in this phase.** John does that.

## Decisions Considered and Rejected

- **One release command on the Mac that builds on the Sim PC** - rejected: GitHub Actions on a tag, or publish.ps1 on the Sim PC. Reuses the tested build path and keeps the key on the Mac.
- **The release signs exactly the package that was tested** - rejected: assuming the existing script could do it. It can't return a file or pass on a version, and it rebuilds on every call.
- **Smoke tests are run by hand before a release** - rejected: running them in every release. They need someone logged in with iRacing closed. The script reminds John.
- **Placeholder public key until John creates the real one** - rejected: needing the key first. The release command refuses the placeholder.

## Feedback Strategy

**Inner-loop command**: `installer/release.sh --self-test`

**Playground**: The self-test: temporary git repositories, a throwaway key, and stand-ins for `gh` and `tests/sim-pc.sh`.

**Why this approach**: Everything but the Windows build runs in seconds on the Mac without touching GitHub.

**Sharing the Sim PC**: other sessions use the same build folder and desktop. Before every `tests/sim-pc.sh` run: `while pgrep -f '^bash tests/sim-pc.sh' >/dev/null; do sleep 5; done`. If another run started during yours, repeat yours, also when it passed. Don't change code because of locked or missing files.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `installer/release.sh` | The release command and its self-test |

### Modified Files

| File Path | Changes |
| --- | --- |
| `tests/sim-pc.sh` | `package <version>`, copies the package back |
| `tests/sim-pc.ps1` | `package`: build with the version, unit and installer tests, Defender scan |
| `installer/build-installer.ps1` | Refuses a dev exe unless `-AllowDev` |
| `installer/publish.ps1` | `-Version`, must be a published version |
| `README.md` | Where to download |
| `CLAUDE.md` | How to release, the key, the first release |

## Implementation Details

### sim-pc package

1. Sync, build with `/p:AppVersion=<version>`, run the unit tests.
2. Run the installer checks against this build, without building again with another version. Refactor `Test-Installer` if it always builds its own.
3. The package is public and the same for everyone. Check that the staged files are exactly the known ones (what `setup.ps1` installs plus `setup.ps1`, `setup.cmd` and `version.txt`), so no key or settings file can slip in, and that the exe's `ProductVersion` is the version.
4. Scan the package with `MpCmdRun.exe -Scan -ScanType 3 -File <package> -DisableRemediation`. Anything but exit code 0 fails.
5. The Mac side copies `x64/SlideGuideOverlaysSetup.exe` back with scp to `x64/` (ignored by git) and compares its SHA-256 with the one the PC printed.

**Feedback loop**:
- **Playground**: the Sim PC.
- **Experiment**: `package 2020.1.2` passes and the file arrives; `package 2020.01.02` and no version are refused before anything is copied.
- **Check command**: `tests/sim-pc.sh package 2020.1.2`

### release.sh

In this order, stopping at the first failure with one clear line:

1. `gh` is logged in; on `main`; nothing changed or untracked; `HEAD` equals `origin/main` after a fetch.
2. The key exists: `$SLIDE_GUIDE_UPDATE_KEY`, by default `~/.config/slide-guide/update-key.pem`. It warns if others can read it. Its public half equals the constant in `Update.cpp`, and that isn't the placeholder.
3. Version: today's date without leading zeros, then `.1`, `.2` and so on if the tag exists on the remote. It must be higher than the latest release's.
4. Remind about the smoke tests, show the version and commit, ask for `y`.
5. `tests/sim-pc.sh package <version>`.
6. Sign, then verify `update.signed` against the public key and the package. Look at the package's own file list too, if macOS `tar` can read it, and refuse any other file than those.
7. `gh release create v<version> --draft --target <commit>` with `SlideGuideOverlaysSetup.exe` and `update.signed`, then `gh release edit --draft=false --latest`. If a step fails, say that a draft may be left, and how to delete it.

The key is only ever read by openssl. Never print it or copy it.

**Feedback loop**:
- **Playground**: `--self-test`.
- **Experiment**: each refusal in the contract; no tag, one tag and `.1` for today; failing build, test and scan stand-ins; the happy path, where the `gh` stand-in records its calls and the draft is published last.
- **Check command**: `installer/release.sh --self-test`

Keep the self-test plain: one function that builds a temporary repository, one line per case, no framework. The stand-ins must be reachable only from the self-test.

### The Google Drive copy (`publish.ps1`)

- `build-installer.ps1` throws for a `dev` exe unless `-AllowDev`: such an app would never update. The Sim PC checks use a version or `-AllowDev`.
- `publish.ps1 -Version <v>` is required unless `-SkipBuild`; the tag `v<v>` must exist on the remote and be the current commit. With `-SkipBuild`, the exe's own version is used.

### Docs for John in CLAUDE.md

- Create the key: `openssl ecparam -name prime256v1 -genkey -noout -out ~/.config/slide-guide/update-key.pem` with mode 0600, back it up, and put the output of `sign-update.sh --public-key` in `Update.cpp`. Losing the key means that everyone needs one manual install.
- The first release: publish, install it on the Sim PC, publish a second one, update with one click, then also decline the prompt once. Then send the first installer to Austin and Pauly.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Sim PC not reachable | Stop before anything is created |
| Upload fails | The draft stays invisible to the app; print the command that deletes it |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| release.sh | Secrets in a public package | Leftover staged files | Team key is public | Stage check on the PC, list check on the Mac |
| release.sh | Wrong key | Second Mac, new key | Nobody can update | Compare with `Update.cpp` |
| release.sh | A version lower than the last | Wrong clock | Update never offered | Compare with the latest release |
| package | Not the tested file | Rebuild in between | Untested code | One command, SHA-256 compared |

## Validation Commands

```bash
installer/release.sh --self-test
tests/sim-pc.sh package 2020.1.2
tests/sim-pc.sh installer
tests/sim-pc.sh build
```
