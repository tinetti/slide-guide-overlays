# Automated Updates Contract

**Created**: 2026-12-27
**Readiness**: All 5 gates ready
**Status**: Approved
**Approval**: Express — single consolidated confirmation, no per-artifact review
**Supersedes**: None

## Problem Statement

Teammates (Austin and Pauly) stay on old versions of Slide Guide until John builds an installer and gets it to them. Until then their packets lack newer data, so panels on everyone's screen show less or say that they need to update.

The app can't help: the exe doesn't know its own version, there are no releases to compare with, and an update means finding a file, passing the SmartScreen warning and clicking through setup.

## Goals

1. Within 1 minute of starting, an installed app that is behind the latest release says so in the Slide Guide window and in the tray icon's menu, unless General.check_updates is false.
2. Installing the update takes one click plus one Windows administrator prompt. The app then starts again on the new version, with config.json (including the team key), laps, desktop shortcut and VR layer registration as they were.
3. The app never installs anything that isn't signed with John's release key, isn't newer than itself, or doesn't match the signed checksum.
4. One command on the Mac turns a clean, pushed main into a tested, signed GitHub release.
5. The Slide Guide window names the teammates heard from who run an older version than the user, including versions too old to say which they are.

## Success Criteria

- [ ] The app, the VR layer and the tests build in Release x64 on the Sim PC — check: `tests/sim-pc.sh build` → exits 0
- [ ] Unit tests for updates pass: versions compare correctly (also a second release on one day); a dev build is never behind; a manifest with a wrong signature, changed byte, missing field, bad version or oversized body is rejected; a manifest signed with openssl on the Mac is accepted; an older or equal version isn't offered; a file with the wrong size or checksum is rejected; and a build with a version ignores the test overrides for version, address and key — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite update: ok'` → exits 0
- [ ] Against a fake update server on the Sim PC, a newer version is offered in the real window and in the tray menu, also with the window closed. For the same version, a bad signature or no server, nothing is offered, and the log shows that the check finished and why. With General.check_updates off the server gets no request — check: `tests/sim-pc.sh smoke update` → exits 0
- [ ] The button is disabled while iRacing runs; a damaged download, or a package that is blocked or gone before it starts, gives a message and the app keeps running; a good download starts the package (a harmless stand-in) and the app exits — check: `tests/sim-pc.sh smoke updateinstall` → exits 0
- [ ] The installer check passes: file lists agree; the exe carries the version it was built with; update mode asks nothing itself, keeps the desktop shortcut and keeps the VR layer registered or removed as it was; and if a file can't be replaced, the old files stay complete and the failure is reported (in a scratch folder) — check: `tests/sim-pc.sh installer` → exits 0
- [ ] The release command refuses a dirty tree, a branch other than main, unpushed commits, a missing key, a placeholder or different public key in the app, and a package that contains a team key, per-person settings or a dev exe; it stops when the build, a test or the Defender scan fails (simulated); it picks the next free version; and its signature verifies. Publishes nothing — check: `installer/release.sh --self-test` → exits 0
- [ ] Unit tests for teammates' versions pass: the version is sent and read back, packets without it stay valid, a malformed one is ignored, packets stay within 1200 bytes, and teammates with an older version or none are listed, others aren't — check: `out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite versions: ok'` → exits 0
- [ ] Existing window and tray check still passes — check: `tests/sim-pc.sh smoke window` → exits 0
- [ ] Existing status check still passes, and the window names a fake teammate on an older version but not one on the same version — check: `tests/sim-pc.sh smoke status` → exits 0
- [ ] Existing settings check still passes — check: `tests/sim-pc.sh smoke settings` → exits 0
- [ ] A real update from one published release to the next works on the Sim PC: one click, one administrator prompt, no SmartScreen or Defender warning, the new version runs, and config.json, laps, desktop shortcut and VR layer registration are unchanged. Declining the prompt starts the old version again — judgment call: John, at the Sim PC, with the first two releases

## Scope Boundaries

### In Scope

- Version built into the exe — Nothing can be compared without it. Date-based like today (2026.12.27, then 2026.12.27.1); builds without one are 'dev' and never check for updates. Installers for handing out refuse a dev exe, because it would never update
- Signed update check at start — Downloads a small signed manifest from the latest GitHub release; General.check_updates = false turns it off
- Update row in the window and entry in the tray menu — The window is often closed, and the tray icon is always there
- One-click download, verify, install and restart — The main goal. Adds an update mode to setup.ps1 that asks nothing itself
- Release command on the Mac — Without published releases there is nothing to update to
- Teammates' versions — John asked for it. Panels already say 'needs the new version' when data is missing; this also covers version gaps that change no panel, and teammates without a panel. One optional packet field; the relay passes it on unchanged

### Out of Scope

- Installing without an administrator prompt — Needs a permanent service with system rights, which would turn a compromised update into full control of teammates' PCs
- Checking again while the app runs — John chose a check at start only
- Release notes, skipping a version, rolling back — Offered and not chosen. A bad release is fixed by publishing a newer one
- Paid code-signing certificate — Yearly cost and an identity check. SmartScreen still warns on a first install
- Delivering the first version with the updater — Current versions can't update themselves, so John sends Austin and Pauly one last installer
- Replacing the Google Drive upload and per-person installers — Still how a new teammate gets the team key. They must now be given a published version to build in
- GitHub Actions — The Sim PC already builds and tests; CI would need the signing key

### Future Considerations

- Check again every few hours
- Release notes in the window

## Decisions Considered and Rejected

- **The user starts each update with one click** — rejected: Installing on exit or start, downloading ahead, or only a link. An unrequested administrator prompt is easy to mistrust, a background download could happen during a race, and a link brings back the SmartScreen warning
- **Updates come from GitHub Releases** — rejected: Google Drive or the relay server. Public, stable URLs without credentials; Drive has no versions and the relay would need a web service
- **One release command on the Mac that builds on the Sim PC** — rejected: GitHub Actions on a tag, or publish.ps1 on the Sim PC. Reuses the tested build path and keeps the signing key on the Mac
- **Manifest signed with John's own ECDSA P-256 key** — rejected: HTTPS with a checksum only, or a paid certificate. The update runs with administrator rights, so access to the GitHub account must not be enough. Windows' bcrypt is already linked
- **An update keeps the VR layer as the user left it** — rejected: Registering it on every update, as the installer does. Someone who removed it would get it back with every update. Running the installer by hand still registers it
- **Check once at each start** — rejected: Every 6 hours or every hour. John's choice: fewer requests and simpler
- **Opt-out only in config.json** — rejected: A switch in the window, or none. The window is already fairly full
- **Only dev builds accept test overrides (version, address and public key, from environment variables)** — rejected: No stated way to test, which left the smoke test impossible. Critic blocker: the smoke test must not need John's key, and a released app must not accept any other key. Dev builds never check for updates otherwise
- **The app has a placeholder public key until John creates the real one** — rejected: Mentioning the key only with the release command. The phases can be built and tested without the key. A build with the placeholder never checks, and the release command refuses it
- **The release signs exactly the package that was tested, copied back from the Sim PC** — rejected: Assuming the existing Sim PC script could do it. Today it can neither return a file nor pass on a version, and it rebuilds on every call
- **Smoke tests are run before a release by hand, not by the release command** — rejected: Running them in every release. They need someone logged in at the Sim PC with iRacing closed

## Execution Plan

_Added during Phase 5 handoff. Pick up this contract cold and know exactly how to execute._

### Dependency Graph

```
Version and update check
  ├── One-click install  (blocked by Version and update check)
        └── Signing key and real update  (blocked by One-click install, Release command)
  ├── Release command  (blocked by Version and update check)
  └── Teammates' versions  (blocked by Version and update check)
```

### Execution Steps

**Run the project** (recommended) — autopilot reads this contract, plans dependency waves, runs independent phases in parallel, and gates on failure:

```bash
/ideation:autopilot docs/ideation/automated-updates/contract.md
```

**Or run it unattended** — a `/goal` is a durability wrapper around the same autopilot run: Claude re-checks the condition before it is allowed to stop, so failures get repaired and re-run. Generated by `contract-gen --print-goal`; this is the only copy of that string:

```
/goal Drive the Automated Updates contract (automated-updates) to completion with /ideation:autopilot.

1. Run `/ideation:autopilot docs/ideation/automated-updates/contract.md`. All commits belong on branch ideation/automated-updates — switch to it before any run.
2. It dispatches a BACKGROUND workflow. Wait for the completion notification — never start a second autopilot run while one is in flight.
3. Then run the ideation plugin's `scripts/verify.mjs` against `docs/ideation/automated-updates/contract-data.json` and leave its VERIFY line in the conversation. Resolve the plugin's install directory first — `${CLAUDE_PLUGIN_ROOT}/scripts/verify.mjs` is a placeholder, not a shell variable, and bash will not expand it. That line is the only evidence this goal is judged on.
4. If anything failed, fix the spec or the implementation and go back to step 1. Autopilot skips phases that already have commits.

Done when the most recent VERIFY line reads fail=0 and commits=4/4 — or when two consecutive VERIFY lines are identical and still failing, in which case name the failing checks and stop, because a contract whose checks have rotted must not trap the run.
```

**Or run phases manually** in dependency order:

**Strategy**: Sequential (the phases share one build folder on the Sim PC)

1. **Phase 1** — Version and update check _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/automated-updates/spec-phase-1.md
   ```

2. **Phase 2** — One-click install _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/automated-updates/spec-phase-2.md
   ```

3. **Phase 3** — Release command _(blocking)_

   ```bash
   /ideation:execute-spec docs/ideation/automated-updates/spec-phase-3.md
   ```

4. **Phase 4** — Teammates' versions _(blocked by Version and update check)_

   ```bash
   /ideation:execute-spec docs/ideation/automated-updates/spec-phase-4.md
   ```

5. **Phase 5** — Signing key and real update _(blocking)_

   ```bash
   # Review: Signing key and real update
   ```

---

_This contract was generated from brain dump input. Review and approve before proceeding to specification._
