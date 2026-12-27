# Context Map: automated-updates

**Phase**: 4
**Gates**: 5/5 ready
**Verdict**: GO

Phases 1, 2 and 3 were each 5/5, GO, and are implemented (f22b57f, 1a5b33d, 9eddf8c, a490b93). Main was merged in between (1ff54f6): the package is the same for everyone and setup asks for the team key.

Read-only scouts. Nothing was built or run, and the Sim PC was not contacted. Points marked (unverified) come from general knowledge of the tool or API, not from this repo. Line numbers in the Phase 4 sections are current (a490b93). Those in the Phase 3, 2 and 1 sections are from before each of those phases was built.

## Gates

| Gate                 | Status | Evidence |
| -------------------- | ------ | -------- |
| Scope clarity        | ready  | Phase 4 names 10 modified files and no new ones. All exist, and the places to change are listed under "Phase 4: where each change goes". One small choice is open: how the version gets into `TeamTelemetry.cpp`; see the risks. (Phases 1, 2, 3: ready) |
| Pattern familiarity  | ready  | `encodeBody()`, `decodePacket()`, the peer functions, `updateSource()`, `parseVersion()`, `panelStateJson()`, `buildPanelState()`, the page's `render()`, `FakeRelay`, `FakeUpdateServer` and `Test-Status` were read. (Phases 1, 2, 3: ready) |
| Dependency awareness | ready  | Users of `Packet`, `PeerTable`, `PanelState`, `FakeRelay` and `Test-Status` were searched, and the relay's `Header` was read: it ignores unknown fields; see "Phase 4: dependencies". (Phases 1, 2, 3: ready) |
| Edge case coverage   | ready  | See "Phase 4: edge cases". (Phases 1, 2, 3: ready) |
| Test strategy        | ready  | `tests/sim-pc.sh unit` with `suite versions: ok`, then `smoke status` and `smoke window`; `ui/panel.html` in a browser for the text. (Phases 1, 2, 3: ready) |

## Phase 4: key patterns

- `TeamTelemetry.cpp:43-95` `encodeBody()` - Builds a `picojson::object`; the echo branch returns early (50-54), so a field added after it is never in an echo. `lap` is written only while driving; `app` must be written outside those `if`s.
- `TeamTelemetry.cpp:169-258` `decodePacket()` - Optional fields: `find`, `is<T>()`, and a malformed one is left out while the packet stays valid. Everything but the header is inside `if( !p.echo )`.
- `TeamTelemetry.cpp` `drivingPeer()`, `peerByName()` - Pure functions that take the `PeerTable` and are tested directly; the `team_*` functions at the end of the file are thin wrappers around `g_peers` and `g_myName` (`team_names()`, `team_teammateName()` at 821). `outdatedPeers()` and `team_outdated()` follow that split.
- `Update.h:14-15` - `parseVersion( s, int[4] )` and `compareVersions( a, b )`; the latter needs two valid versions (an invalid one counts as 0.0.0.0).
- `main.cpp:354-380, 701` - `buildPanelState()` already gets `updates.version`, which is the version from `updateSource()`: the test one in a dev build with the three variables, else `appVersion()`.
- `ui/panel.html:199-204, 420` - `teammateLine()` plus `setText()`; one function that returns the text, one call in `render()`.
- `tests/smoke.ps1:562-635` `FakeRelay` - `Drive`, `DriveData` and `DriveLap` each replace the `Driver` entry; `OnTick` writes the JSON by hand.
- `tests/smoke.ps1:2242-2249` - The three test variables, passed with `Start-App $vars`.

## Phase 4: where each change goes

- `TeamTelemetry.h:24-35` - `std::string app` in `Packet`. Comments at 48 (what an echo carries) and 52-54 (optional fields) should mention it. Declare `outdatedPeers()` near `drivingPeer()` / `peerByName()`, `team_outdated()` near `team_names()` (113).
- `TeamTelemetry.cpp:43` - Write `app` after the echo branch, only if it isn't empty.
- `TeamTelemetry.cpp:169` - Read it in the non-echo part: a string that is `dev` or passes `parseVersion()`, else empty. Needs `#include "Update.h"`; that header includes `windows.h`, and `winsock2.h` is already first in this file, which must stay so.
- `TeamTelemetry.cpp:651-661` `sendPacket()` - Set `p.app`, outside `if( driving )`.
- `main.cpp:262, 408, 520` - Calls of `team_init()` and `team_tick()`. `updates` is made at 412, after the first `team_init()`, and before the first `team_tick()`.
- `main.cpp:371-373` - Fill `s.outdated` beside the other team fields.
- `PanelMessages.h:56-77` - `std::vector<std::string> outdated` (names, UTF-8). `PanelMessages.cpp`, end of `panelStateJson()` - an array of strings.
- `ui/panel.html:150` - A `<p class="secondary">` with an id, right after `#teammate`; the text function near 200; `setText()` near 420; the sample state (488-515) needs `outdated`, or `render()` fails in the browser.
- `tests/telemetry_tests.cpp:474` - Key count 17 becomes 18. New tests and `suite versions` beside `suite update` (2924-2931). `test_largest_packet()` (703-729) should set `in.app` to the longest version, `2026.12.27.999`.
- `tests/smoke.ps1:571-592` - A version in `Driver` and a way to set it, for example an overload of `Drive`; the JSON at 609-613. `Test-Status` at 1042-1076.
- `installer/README.txt:12-14` (THE WINDOW) or 70-71 (older versions). `CLAUDE.md:185` (optional packet fields), and the Updates section if useful.

## Phase 4: dependencies

- `Packet` - used by `TeamTelemetry.cpp` and `tests/telemetry_tests.cpp` only. Members are set by name, so a new one breaks nothing. `echoAccept()` copies the sent packet into `g_self`; harmless.
- `PeerTable` - peers are never removed until the key changes or telemetry stops, so "heard from" means since the app started, as in `team_names()`. A teammate who has left stays listed; the spec accepts going by the latest packet.
- Relay - `relay/src/lib.rs:13-20` `Header` has only `v`, `name`, `seq` and `ts` and doesn't deny unknown fields; the original bytes are forwarded. No change there, and `testdata/hmac_vector.txt` stays as it is.
- Older apps - `decodePacket()` ignores unknown keys, so they accept the new packets.
- `PanelState` / `panelStateJson()` - `main.cpp:354`, `ui/panel.html`, and tests at 425, 483, 1082, 1712 and 2832 of `tests/telemetry_tests.cpp`.
- `FakeRelay` - used by status, stacks, graphs, lineup, menu, choices and reference. Those apps run as `dev`, so nobody is listed and their output doesn't change. Keep `Drive( name, swing )` working without a version: it stands for older versions.
- `tests/telemetry-tests.vcxproj` - Contains `TeamTelemetry.cpp` and `Update.cpp`, but **not `Version.cpp`**.
- Panel labels such as "needs the new version" come from `RowSource::LiveOldVersion` and `RowData::extra`. Leave both alone.

## Phase 4: edge cases

- Field: missing, a number, null, an object, `""`, `"2026.1"`, `"DEV"`, trailing space, embedded NUL, very long; all read as empty and the packet stays valid. Present in an echo: ignored.
- Encoding with an empty `app`: leave the field out.
- Not driving: the version is still sent and read.
- User's version: `dev`, empty or invalid gives an empty list.
- Teammate: equal, newer, older, `dev` (never listed), none or malformed (listed), `2026.12.27` against `2026.12.27.1`, `.9` against `.10`.
- Own name in the peer table (after a rename, or another PC with the same name): not listed. Own name still unknown (empty).
- A teammate updates: the next accepted packet takes them off the list, because `Peer::last` is replaced.
- Page: 0, 1, 2, 3 and 5 names; `has` for one, `have` for more; names with `<b>`, quotes and non-ASCII letters; 32 wide characters. State from the app always has the array.
- Telemetry not set up: `g_peers` is empty, so the line is empty.

## Phase 4: conventions

- C++: 4 spaces, Allman braces, `if( x )`, short comments that say why. Pure half above, runtime half below in `TeamTelemetry.cpp`.
- Page: text through `setText()` / `textContent` only. An empty `p.secondary` takes no height (margin 0), as with `#noMates`.
- Tests: `CHECK( cond )`; write the failing test first. Suites print `suite versions: ok` exactly.
- Smoke: ASCII only, C# 5, `$script:flip = [bool]$ForceFail` before the first assertion, `Wait-Text` for page text.

## Phase 4: risks

- **`appVersion()` in `TeamTelemetry.cpp` would not link in the unit tests**, because `Version.cpp` isn't in that project, and it would be the wrong version in the smoke test. Pass the version from `updateSource()` in from `main.cpp`. The spec doesn't say how: a parameter or a small setter both work. `team_init()` is also called from `handleConfigChange()` (262), which doesn't have the version, and `team_shutdown()` clears team state when the key is empty, so don't let either one lose it.
- **The spec's 1000-character string doesn't fit**: with the smallest test body (name `A`, the `slipGeom` text at `tests/telemetry_tests.cpp:192`) the body is 1185 bytes and the limit is 1168. Such a packet is rejected for its size, not kept with an empty version. Use a shorter one for the malformed-field test, at most 983 characters with that body, and say so in the notes. Don't raise the limit.
- **Packet size is no problem**: the worst case in `test_largest_packet()` has a body of about 790 of 1168 bytes by calculation, and `app` adds at most 23.
- **Key count check**: `tests/telemetry_tests.cpp:474` fails until it is 18.
- **Smoke test variables**: all three are needed, and the key must not be only zeros, or the check is off (the version still counts). The app reads them only as `dev`, which is what `Invoke-Build` makes for `smoke`. With an address that refuses, the check fails on its own thread and only logs a line; don't use `Wait-UpdateLog` there without need. Give the variables only to the first app start, so that the second half of `Test-Status` stays as it is.
- **`Test-Status` with a versioned user**: the existing `$relay.Drive($name, 0)` sends no version, so that teammate is now listed, and stays listed after `Stop`. This also tests markup in a name. For the same-version teammate use another name, and wait until they are heard from (`<name> is driving now`) before asserting that they aren't named, or the check can pass too early.
- **120 s limit** for each smoke case (`tests/sim-pc.ps1:507`): `Test-Status` already starts the app three times. Add checks to the first start rather than another one.
- **Window height**: the client area is 560 x 884 (`ControlPanel.cpp:34-35`). The new line shows only when someone is behind, and can wrap to two lines with long names. Check in the browser. `smoke window` is in the validation commands for this reason.
- **Text for more than two** is only partly given ("the first two and `and 3 more`"); `Austin, Pauly and 3 more have an older version of Slide Guide` is the plain reading. The first two are the first by name, because `PeerTable` is a sorted map.
- **Outside the file list**: `README.md:101` describes the window but needs no change. `docs/ideation/team-telemetry-relay/spec-phase-1.md` has the original wire format; `CLAUDE.md` is where later fields are documented.
- **Decision log**: no contradiction. Only dev builds accept the overrides (`Update.cpp:168-181`), and the user's version comes from `updateSource()` as the spec says.
- **Sharing the Sim PC**: run the spec's waiting loop before every `tests/sim-pc.sh` call, and repeat a run that overlapped with another.

---

# Phase 3 (done)

The sections below are kept from the phase 3 scout. What was built differs in places; see `implementation-notes-phase-3.html`.

## Phase 3: key patterns

- `installer/sign-update.sh` - Shell style to follow: header comment with usage, `set -euo pipefail`, `usage()` exits 2, `fail()` prints `<script>: <reason>` to stderr and exits 1, `OPENSSL` chooses the binary, `mktemp -d` with an EXIT trap. Version regex at line 33; the same rule is in `Update.cpp` `parseVersion()` and in the `CheckAppVersion` target of `iron.vcxproj`. Output: 128 hex characters (r then s), a newline, then the JSON body without a final newline. `--public-key` prints X then Y as 128 lowercase hex characters.
- `tests/sim-pc.sh:9-35` - Checks all arguments before any work; `opts` array for ssh and scp; relative remote paths; the ssh call is the last line, with `< /dev/null`.
- `tests/sim-pc.ps1:11` - A global `trap` prints `FAIL: ...` and exits 1, so helpers just `throw` a sentence. Ends with `PASS: ...`.
- `tests/sim-pc.ps1:59-63` - `Invoke-Build([string]$version)` already passes `/p:AppVersion`.
- `tests/sim-pc.ps1:396-404` - `Assert-ExeVersion $want $numbers` checks `ProductVersion`, the four numbers and the text in the code. It reads `$TestVersion` from the caller's scope.
- `tests/sim-pc.ps1:406-440` - `Test-Installer`: builds 2020.1.2, checks setup functions, packages, checks the manifest (`asInvoker`), `version.txt` and both file lists, then builds without a version and checks for `dev`.

## Phase 3: where each change goes

- `tests/sim-pc.sh:3, 7` usage texts; `11-19` a `package)` case with exactly 2 arguments and the version regex, before `git ls-files`; `35` keep the output of ssh (for example with `tee` into `$tmp`) to read the printed SHA-256, then scp `$host:slide-guide-ci/x64/SlideGuideOverlaysSetup.exe`, `mkdir -p x64` (it does not exist on the Mac) and compare. Copy to a temporary name and rename once the hash matches, so that a bad copy never has the real name.
- `tests/sim-pc.ps1:4` ValidateSet, a new `-Version` parameter; `484` builds without a version for every command: for `package` build with the version there instead; `485-492` the new case.
- `tests/sim-pc.ps1:406-440` - Split: setup function tests and package checks for a given version, without building, used by both `installer` and `package`; the two builds and the `dev` check stay in `installer`. Keep `$TestVersion` visible to `Assert-ExeVersion`, or make it a parameter. Numbers are the version plus `.0` for three parts, unchanged for four.
- Exact file list: setup.ps1's `$Files` (56-57, 8 names) plus `setup.ps1`, `setup.cmd`, `version.txt` = 11 names. The loops at 428-433 already compare both ways.
- `installer/build-installer.ps1:9-11` new `[switch]$AllowDev`; after `39-40` throw when `$version -ceq 'dev'`. Move the version check before staging if that keeps it simple. Header comment 1-7.
- `installer/publish.ps1:15-18` usage, `20-26` `-Version`, `45-52` early checks (check the version and tag here too, before the build), `61` `/p:AppVersion=$Version`, `65` package.
- `installer/release.sh` new, mode 755 like `sign-update.sh`.
- `README.md:28-32` "Where to Download" says that this fork must be built from source; `85` says that the app needs no installation, which stays true for a copied exe.
- `CLAUDE.md:28-34` sim-pc commands, `44` installer, `46` Version ("a package of a dev build says dev" becomes a refusal), `157` signing. The docs for John belong near 157.
- Key constant: `Update.cpp:15-17`, two string literals of 64 characters on two lines, ended by `;`. Join them, and fail unless the result is exactly 128 hex characters. All zeros is the placeholder.

## Phase 3: dependencies

- `build-installer.ps1` - called by `tests/sim-pc.ps1:419` (after a versioned build, so no `-AllowDev` needed) and `installer/publish.ps1:65`. `Test-Installer` (416-418) refuses the parameters `TeamKeyFile` and `ConfigFile`; `AllowDev` is fine.
- `Test-Installer` - called only at `tests/sim-pc.ps1:490`. `Invoke-Build` - at 408, 437, 484.
- `sign-update.sh` - called by people only so far; its public key and vector are checked in `tests/telemetry_tests.cpp` through `testdata/update_vector.txt`.
- What the app downloads, so names that must match exactly: `/latest/download/update.signed` (`Update.cpp:395`) and `/download/v<version>/SlideGuideOverlaysSetup.exe` (`Update.cpp:453`), so the tag is `v<version>`. Drafts and prereleases are not "latest".
- `tests/telemetry_tests.cpp:2726` - checks that `UPDATE_PUBLIC_KEY` has 128 characters. Don't change the constant in this phase.
- Phase 4 changes other files (except `CLAUDE.md`), so there is no conflict.

## Phase 3: edge cases

- No release yet: at the time of scouting the repo (public, default branch `main`) had no releases and no tags. `gh release view` then exits 1 with `release not found`, but `gh release list --json tagName,isDraft,isLatest` prints `[]` and exits 0. Use the latter, so that "none" and "gh failed" differ.
- Versions: `.10` is higher than `.9`; `2026.12.27` is lower than `2026.12.27.1`; more than 999 on one day; a tag of another form as the latest release; a local tag that isn't on the remote. `git ls-remote --tags` lists annotated tags twice (`^{}`); match the whole ref name.
- A draft left by a failed upload has no tag on the remote, so the next run picks the same version. Detect a draft with that tag and stop with the delete command, or two drafts share a name.
- `HEAD` ahead of, behind or diverged from `origin/main`; detached `HEAD`; fetch fails; changed, staged and untracked files. Check again after the build, before publishing: it takes minutes, and `sim-pc.sh` sends the working tree, not the commit.
- Key: missing, a folder, not readable, not P-256, readable by group or others (a warning only), another key than in `Update.cpp`, placeholder in `Update.cpp`.
- Answer other than `y`, or end of input: stop with nothing created.
- Package on the Mac: extra file, missing file, `version.txt` with `dev` or another version, listing not possible (say so and go on, as the spec allows).
- Verification must use the public key from `Update.cpp`, not the private key, and compare version, size and SHA-256 with the package.
- Upload fails after the draft was created, and publishing fails after a complete upload: both leave a draft. `gh release delete v<version> --yes` removes it.
- `sim-pc.sh package` with no version, `2020.01.02`, or a third argument: exit 2 before anything is copied.
- `publish.ps1`: `-Version` missing without `-SkipBuild`; tag not on the remote; tag on another commit; `-SkipBuild` with a dev exe. The spec doesn't say whether `-NoUpload` also needs a published version; the plain reading is yes.

## Phase 3: conventions

- bash 3.2 (`/bin/bash` is the only one): no associative arrays, no `mapfile`, no `${x,,}`, and expanding an empty array under `set -u` is an error. macOS tools: `/usr/bin/stat` (`-f %Lp`), `/bin/date` (`+%Y.%-m.%-d`), `/usr/bin/tar` is bsdtar 3.5.3. `shasum` and `/sbin/sha256sum` exist.
- PowerShell: ASCII only, Windows PowerShell 5.1, `$ErrorActionPreference = 'Stop'`. A native command that writes to stderr is fatal there if stderr is redirected (see `quser` at `tests/sim-pc.ps1:21`); this applies to `git` and `MpCmdRun` too.
- Tests: plain checks, no framework, one clear sentence for each failure.

## Phase 3: risks

- **Never publish, tag or create the real key.** `gh` is logged in on this Mac with full rights to the real repo, so a self-test that reaches the real `gh` could publish. Replace `gh` and the Sim PC step before anything else runs in the self-test, and use only temporary repositories with a local bare `origin`. `~/.config/slide-guide` does not exist; leave it so.
- **Stand-ins only from the self-test**: no environment variable or option may choose them. Shell functions that the self-test redefines in a subshell do this. Fixed dates for the version cases need the same treatment.
- **`set -e` is off inside a function called from `if`, `&&`, `||` or `!`**. A self-test that calls the release steps that way would run on after a failing command, and test something else than the real run. Run each case in a subshell with its own `set -e` and read `$?` afterwards, or end every step with an explicit `|| fail`.
- **Command substitutions** in `local x="$(cmd)"` hide failures; declare first, as `sign-update.sh:15-16` does.
- **The self-test must not depend on John's setup**: unset `SLIDE_GUIDE_UPDATE_KEY` and `GIT_*`, and set a name, e-mail and an empty global git config for the temporary repositories.
- **Other sessions use the Sim PC**: one was running a series of smoke tests during this scout, so expect waits. A sync by another run between build, test and package can swap sources or the exe. Comparing the hash of the exe before the tests with the staged one afterwards would show it for the exe; the SHA-256 comparison only covers the copy to the Mac. The spec's waiting loop looks for `^bash tests/sim-pc.sh`, so `release.sh` should `cd` to the root and call it by that relative path, or other sessions won't see it. The spec doesn't ask `release.sh` to wait by itself.
- **SHA-256 from the PC**: Windows output has CR line endings and uppercase hex from `Get-FileHash`. Print it on a line of its own with a fixed prefix; strip CR and change the case.
- **Defender**: the path is `%ProgramFiles%\Windows Defender\MpCmdRun.exe`, newer copies are under `%ProgramData%\Microsoft\Windows Defender\Platform\` (unverified). Exit code 2 means a threat or an error (unverified). If the program is missing, that must fail too. The unsigned exe has been flagged before (`Sabsik.FL.A!ml`, `CLAUDE.md`), so a failure can be real: report it, don't work around it.
- **Reading the package with macOS `tar`**: libarchive can find a cabinet inside an exe, but may only search its beginning (unverified). No package was on this Mac to try. Try it on the file that `package 2020.1.2` returns. In the self-test, any archive that bsdtar reads can stand in for the package.
- **Dev exe on the Mac**: the contract wants the self-test to refuse a package with a dev exe. The PC side does it with `build-installer.ps1` and `Assert-ExeVersion`; on the Mac `version.txt` from the package is the only easy evidence. Together with the file list this covers all three contract cases (team key, settings, dev exe).
- **Verifying with openssl**: it wants the public key and the signature in DER. The key is the prefix in `sign-update.sh:18` plus the 128 characters; r and s need leading zeros removed and a `00` in front when the first bit is set. Two versions are installed, `/opt/homebrew/bin/openssl` (OpenSSL 4.0.3) and `/usr/bin/openssl` (LibreSSL 3.3.6): try both through `OPENSSL`, with enough signatures to hit short numbers.
- **`gh release create` asks questions in a terminal** when title or notes are missing: pass `--title` and `--notes`. `--target` takes a branch or the full commit SHA. The tag appears only when the draft is published (unverified).
- **`publish.ps1` builds again**, so the Drive copy has the released version and commit but not the same bytes, and it isn't the tested file. The spec accepts that. It must run in a real git clone: `slide-guide-ci` on the Sim PC is only an extracted archive.
- **Decision log**: no contradiction with this phase's decisions. `tests/sim-pc.sh` still can't return a file or pass on a version; only `Invoke-Build` can already take one. The contract's scope item on per-person installers that carry the team key no longer applies since #21; don't bring back `-TeamKeyFile` or `-ConfigFile`.
- **After `package`**, `x64\Release` holds a versioned exe until the next command builds without a version. Every command does that first (line 484).

---

# Phase 2 (done)

The sections below are kept from the phase 2 scout. What was built differs in places; see `implementation-notes-phase-2.html`.

## Phase 2: key patterns

- `Update.cpp:184-295` - What phase 1 left. `Updater::Job` has `url`, atomic `done`, `text`, `error`. `start()` returns early if the source isn't enabled. `tick()` moves the job out once done and parses it. **The `UpdateInfo` in `tick()` is a local variable and is lost**: keep it as a member, because `install()` needs version, size and sha256.
- `Update.cpp:193-253` - `download()` reads into a `std::string` of `limit + 1` bytes. The package can be 100 MB, so give it a sink or write to a file in chunks, and share the connection code. It already has 10 s timeouts for each step, a check for status 200 and the GetLastError-first `fail()`.
- `Update.cpp:79-95` - One-shot `BCryptHash` with `BCRYPT_SHA256_ALG_HANDLE`. For a file use `BCryptCreateHash`, `BCryptHashData`, `BCryptFinishHash` with the same pseudo handle; destroy the hash on every path as in `TeamTelemetry.cpp:20-37`.
- `LapImport.cpp:6-63` - Thread pattern: shared `Job`, atomics `stop`, `done`, `percent`; the result belongs to the thread until `done`; detached; `tick()` copies the percent and prints on the main thread only.
- `VrLayerSetup.cpp:54-78` - Process pattern: `CreateProcessW` with an explicit path and quoted command line, `CloseHandle( pi.hThread )`, and `printf` of the error number.
- `ControlPanel.cpp:119` and `ReferenceLap.cpp:385` - `SHGetKnownFolderPath( FOLDERID_LocalAppData )` plus `CoTaskMemFree`. `ReferenceLap.cpp` is already in the test project, so this links there.
- `installer/setup.ps1:132-133` - Functions that tests load on their own by AST have no script-level dependencies. `Install-Files` and `Test-LayerEnabled` must likewise take everything as parameters.
- `tests/sim-pc.ps1:76-151` - `Test-TeamKey`: finds functions with `FunctionDefinitionAst`, dot-sources them, uses a scratch folder in `%TEMP%` with a GUID, a `finally` that deletes it, and `throw` with a sentence for each failure.
- `tests/smoke.ps1:2203-2271` - `Test-Update`: test variables given only to the app through `Start-App $vars`, `Wait-UpdateLog`, a stopwatch in the log.

## Phase 2: where each change goes

- `Update.h:36-48` - `install()`, `startPackage( bool simRunning )`, the stored `UpdateInfo`, and an update folder. A pure, testable function that opens and checks a file (path, size, sha256 in; handle and error out) covers the spec's "File check" unit test, including a missing file, which a smoke test can only hit by a race.
- `main.cpp:607-609` - Compares the status with `"available"` before and after `tick()` to set the tray label. With more states this still works, but a return to `available` sets it again (harmless).
- `main.cpp:523` - `vrLayer.tick( status != ConnectionStatus::DISCONNECTED )` is the `simRunning` to reuse; compute it once. It says whether a session is in shared memory, not whether `iRacingSim*` runs; `setup.ps1` checks the process too.
- `main.cpp:465-470` - `exitApp` lambda (saves pending VR nudges, sets `quit`). Call it when `startPackage()` returns true, after `updater.tick()`.
- `main.cpp:613-687` - Command loop. Add `InstallUpdate` beside `VrLayer` (658), before the final `else`, which saves the settings.
- `main.cpp:355-381` - `buildPanelState()` copies `updater.state()`; new fields in `PanelUpdate` arrive by themselves.
- `main.cpp:399-415` - Place to clear the update folder at start.
- `PanelMessages.h:18` (enum), `48-52` (`PanelUpdate`: add percent and error), `76-95` (list of commands). `PanelMessages.cpp:177-180` (commands without fields), `345-347` (JSON).
- `ui/panel.html:176` (footer line), `221-223` (`versionLine()`), `427` (`render()`), `469-472` (click handlers), `502` (browser sample state).
- `installer/setup.ps1`: params 20-23, 64-bit relaunch 30-36, elevated stage 229-263 (file loop 233, layer script 256), user stage 265-338 (intro 271-274, key 276-281, waits 283-284, elevated arguments 286-287, declined prompt 290-293, exit code 294, final dialog 312-333, catch 335-338).
- `tests/sim-pc.ps1:209-238` - `Test-Installer`: call the new tests beside `Test-TeamKey`.
- Smoke case lists, six places as before: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and the switch near its end. `CLAUDE.md:32, 35` name them too.
- Docs: `CLAUDE.md` "Update check", the installer paragraph, and the VR support row. `installer/README.txt:31-37` and `113-114`.

## Phase 2: dependencies

- `Updater` - consumed by `main.cpp` (355, 414, 607-610) and `test_update_state()` in `tests/telemetry_tests.cpp`. `PanelUpdate` - by `Update.h/.cpp`, `PanelMessages.cpp:345` and `ui/panel.html`.
- `tests/telemetry_tests.cpp:473` - Checks for exactly 17 top-level keys in the state. New fields inside `update` don't change that; a new top-level key would (phase 4 adds one).
- `tests/smoke.ps1` `Test-Update` checks the exact text of `#version` (`Version 2026.12.27 - 2026.12.27.1 is available`), the exact tray menu, and through `Wait-UpdateLog` that the log has **exactly one** line starting with `update: `. Keep the button outside `#version`, and print nothing with that prefix at start, for example about clearing the folder.
- `FakeUpdateServer.Offer( version, goodSignature )` - used by `Test-Update`, with fixed size 1234567 and a dummy hash; `goodSignature = false` works by replacing `1234567`. Add an overload for a real package and keep this one. Its replies are ASCII strings, so package bytes need a byte array path and a `Content-Length` that can differ from what is sent. Phase 4 uses this server too.
- `setup.ps1` `$Files` - read by name by `Test-Installer` through `Get-AssignedStrings`; keep it one plain assignment.
- `setup.ps1` functions `Read-Settings`, `Get-KeyState`, `Get-ActiveConfig`, `ConvertTo-TeamKey`, `Save-TeamKey`, `Read-TeamKey` - loaded by name in `tests/sim-pc.ps1`. `Read-TeamKey` must keep the text `[void]$form.ShowDialog()`.
- `setup.cmd` runs `setup.ps1` without arguments, so the variable is the only signal there. No change needed.
- Phase 3 refactors `Test-Installer` and uses its package check; phase 4 changes `PanelMessages`, `main.cpp`, `panel.html` and `smoke.ps1` again.

## Phase 2: edge cases

- `install()` twice, while checking or downloading, with nothing offered, or while iRacing runs: false, and a log line as for `vrLayer`.
- iRacing starts during the download: the package must not start. The spec gives no text for this; end in a state from which a retry works, with the same `close iRacing to update` wording.
- Server closes early (WinHTTP may report an error or a short file), sends more than signed, answers 404, or stops mid-way.
- Folder can't be created, disk full, a leftover package that is still locked by a running setup: use a message, don't crash.
- Failed, then retried: the old handle and file must be gone first, or the new file can't be written.
- Exit during a download: the thread is detached; the partial file is cleared at the next start.
- `ERROR_VIRUS_INFECTED` (225) and `ERROR_VIRUS_DELETED` (226) can come from opening the file as well as from `CreateProcessW`. A signed file that isn't an exe gives error 193 (unverified).
- `Install-Files`: fresh folder without old files (nothing to rename back; undo must delete the new ones), a leftover `.old` that is still locked, leftover `.new`, a source file missing (must fail before any rename), the last file locked.
- `Test-LayerEnabled`: no key, no value, value 1, value 0, a value that isn't a DWORD. The value's name is a full path with backslashes; `GetValue` and `GetValueKind` on the key avoid wildcard surprises.
- `setup.ps1` in update mode: Cancel in `Wait-Closed`, prompt declined, elevated stage failed, exception, exe missing.

## Phase 2: conventions

- Main thread owns `printf`, picojson and `g_cfg`; the download thread owns only its job. Log prefix `update: `.
- Error text on the page is short and plain and goes in with `textContent`. `setText()` writes only on change, which matters for a percent that changes often.
- PowerShell: ASCII only, 5.1. C# in `Add-Type` is C# 5. `$ErrorActionPreference = 'Stop'` everywhere.
- Smoke: `$script:flip = [bool]$ForceFail` before an assertion; processes that the test starts go through `Start-App`, so that cleanup knows them.

## Phase 2: risks

- **Clearing the folder from `Updater::start()` would hit the unit tests**: `test_update_state()` calls `start()` on the Sim PC, and `start()` returns early when checks are off, while the folder must be cleared at every start. (Solved: the folder is passed to the constructor.)
- **The error 740 check can pass falsely over SSH**: an SSH session of an administrator normally has the full token (unverified). (Solved: checked once in the desktop session; `Test-Installer` also checks for `asInvoker` in the package's manifest.)
- **Share modes**: the write handle must be closed before the file is opened again sharing only reading, and the check must go through that second handle. Keep it not inheritable, and close it only after `CreateProcessW`.
- **Environment**: the child must get the whole environment plus `SLIDE_GUIDE_UPDATE=1`. Remove the variable from the app right after, on failure too.
- **`exit` in helper functions**: `Wait-Closed` calls `exit 1` itself, and so do the declined prompt, the failed stage and the catch block. In update mode all of them must reach the one place that starts the app. (Solved: a `finally`, which the installer test shows to run after `exit` in 5.1.) `uninstall.ps1` has its own copy of `Wait-Closed`, which stays as it is.
- **Final dialog**: update mode also skips the "Start" button's code (331), so reuse that Explorer line. Start through the Start menu shortcut only if it exists; the spec's condition is that the exe exists.
- **Read the layer state before replacing files**, and in the elevated stage, because that stage decides whether to run the script. Without `-Update` the script always runs, as today.
- **Renames succeed on running files**: Windows lets a running exe or loaded DLL be renamed but not deleted (unverified). A stale `.old` can therefore stay locked and block the next rename. Handle that as a normal failure with rollback.
- **`EstimatedSize`** (`setup.ps1:240`) sums every file in the folder, so remove `.old` files before it.
- **The app's folder in the smoke test is John's real one**: `%LOCALAPPDATA%\SlideGuideOverlays\update` isn't redirected by the scratch config. The test should leave no package there, and touch nothing beside it.
- **The stand-in exe**: it needs the run folder's path compiled in, must exit by itself, and an unsigned fresh exe may be flagged by Defender. Its file name on disk is `SlideGuideOverlaysSetup.exe`, which `Get-Process 'slide-guide-overlays*'` doesn't match.
- **120 s limit**: the manifest is read once per start, so test the damaged, short, long and 404 answers and then the good one in one app run, by changing only the served package. Only the signed file that isn't an exe needs a second start with another manifest.
- **iRacing in the smoke test**: start the app first, call `Wait-Page` (which expects "iRacing isn't running"), then create `FakeSim`, with `$LapsSetting` in the config or laps go to John's real folder. Dispose it before the enabled check.
- **Window height**: the footer line gets a button and longer messages (`ControlPanel.cpp:34-35`, 560 x 884). `.last` wraps. Check in the browser with a four-part version and the longest message.
- **Outside the file list, report rather than change**: `uninstall.ps1:84` keeps the `update` folder when the user keeps their settings, so a downloaded package can stay behind. `README.md:112` says that the installer registers the layer on every install and update.
- **Decision log**: no contradiction in this phase's decisions. The contract's scope still speaks of per-person installers and a packaged team key; since the merge of main the package has neither and setup asks for the key.
- **Sharing the Sim PC**: run the spec's waiting loop before every `tests/sim-pc.sh` call, and repeat a run that overlapped with another.

---

# Phase 1 (done)

The sections below are kept from the phase 1 scout.

## Key Patterns

- `LapImport.h`, `LapImport.cpp:6-63` - Template for `Updater`. A private `struct Job` with `std::atomic<bool> stop, done` and a result that belongs to the thread until `done`; `std::make_shared<Job>()`; `std::thread( lambda, m_job ).detach()`; `tick()` returns early without a job, reads the result once `done`, resets the job and prints one log line. The header includes `PanelMessages.h` for its state struct (`PanelImport`), so `PanelUpdate` belongs in `PanelMessages.h` and `Update.h` includes it.
- `TeamTelemetry.cpp:20-37` - BCrypt style: static algorithm handle from a lambda, `BCRYPT_SUCCESS()` checks, handle destroyed on every path, returns bool.
- `testdata/hmac_vector.txt`, `tests/telemetry_tests.cpp:69-98` - Vector file is `name=hex` lines, read by `std::getline` with `\r` stripped, through `TESTDATA_DIR`. Store the signed body as hex too: there is no `.gitattributes`, so a Windows checkout may change line endings in raw text.
- `tests/telemetry_tests.cpp:2540-2577` - Suites: `const int beforeX = g_failures; ...; if( g_failures == beforeX ) printf( "suite x: ok\n" );`. Print exactly `suite update: ok`.
- `ControlPanel.cpp:687-721` - Main thread to window thread: value under `g_panel->mutex`, then `PostMessageA`.
- `ControlPanel.cpp:375-388` - `showTrayMenu()`: ids 1 = Open, 2 = Exit, `trackMenu()` returns the id. The update entry goes between them with id 3, and choosing it calls `showWindow()`.
- `PanelMessages.cpp:324-343` - Nested objects (`import`, `vrLayer`) in the state JSON; follow that for `update`.
- `ui/panel.html:166-178, 407-426, 474-500` - Footer, `render()` with `setText()` (writes only on change), and the browser sample state, which needs `version` and `update` too.
- `tests/smoke.ps1:564-636` - `FakeRelay`: `IDisposable` C# class with a lock and a port from a loopback bind to 0. `Add-Type` already references `System.Core` (home of `ECDsaCng`) and uses `System.Security.Cryptography` (lines 44-56).
- `tests/smoke.ps1:837-868` - `Get-Menus`, `[Win]::MenuItems`, `[Win]::ClickMenuItem`, `[Win]::Escape` to read and close menus.
- `tests/sim-pc.ps1:98-112` - `Test-Installer`.

## Where each change goes

- `main.cpp:387` `team_init()`: start the `Updater` after it, once. Read the setting with `g_cfg.getBool( "General", "check_updates", true )` and don't call `save()`. The getter puts the default into the in-memory JSON (`Config.cpp:110-119`), so it reaches disk with the next ordinary save, like every other setting.
- `handleConfigChange()` also calls `team_init()` (`main.cpp:260`). Do not start the updater there: the check is once per start.
- `main.cpp:479-480`: `VrLayerSetup` and `LapImport` live here. `panel_start()` is at 482, so `panel_setTrayUpdate()` may only be called after that (`g_panel` is null before). Tick beside `lapImport.tick()` (577) and set the tray label only when it changes.
- `main.cpp:352-375, 661`: `buildPanelState()` takes each source by const reference; add the version and `updater.state()`.
- `main.cpp:397-420`: startup log, where the version line fits. The log is unbuffered and truncated at every start (`openLog()`, 332-341).
- `ControlPanel.cpp:40-50`: new `trayUpdate` string in `Panel`, guarded by `mutex` (update the comment on line 43). The menu is built when it opens, so storing the label under the mutex is enough; a message is only needed if something must happen at once. Never use SendMessage.
- `iron.vcxproj:131, 150`: x64 `AdditionalDependencies`, add `winhttp.lib`. The Win32 lists (97, 115) already lack `ws2_32.lib` and `bcrypt.lib`, so leave Win32 alone. Sources at 154-172, headers 173-198, `app.rc` 199-201.
- `iron.vcxproj.filters`: starts with a UTF-8 BOM; keep it. `ResourceCompile` is at line 66.
- `app.rc`: two lines before phase 1, icon id 1 and `PANEL_HTML`. A `VERSIONINFO` with id 1 doesn't clash with the icon (another resource type).
- `tests/telemetry-tests.vcxproj:57` libraries, 78-93 sources, 94-105 headers, 107 test data.
- `tests/sim-pc.ps1:58-61`: `Invoke-Build` gets an optional version, passed as `/p:AppVersion=...`; add nothing to the command line without one.
- `installer/build-installer.ps1:44-59`: the date plus commit block to replace; `$version` is used again at line 130.
- The list of smoke cases is in 6 places: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and its switch at 2106-2121. `CLAUDE.md` lists them too.

## Dependencies

- `PanelMessages.h` `PanelState` / `panelStateJson()` - consumed by `main.cpp:352-374`, `ui/panel.html` (`render()`), and tests at `tests/telemetry_tests.cpp:420-493, 1079-1084, 1709-1715`.
- `tests/telemetry_tests.cpp:471` checked that the state JSON has exactly 15 keys; phase 1 made it 17 (now line 473).
- `ControlPanel.h` - consumed by `main.cpp` and the overlay code (menu button). A new function breaks nobody. `ControlPanel.cpp` is not in the test project.
- `ControlPanel.cpp` `showTrayMenu()` - called only from `wndProc` (line 559).
- `installer/build-installer.ps1` - called by `tests/sim-pc.ps1:101` and `installer/publish.ps1:65`.
- `version.txt` - read by `installer/setup.ps1:57-59`, which writes it to `DisplayVersion` in Add/Remove Programs (159). Any one-line string works.
- `Invoke-Build` - called once for every command (`tests/sim-pc.ps1:156`), before the command itself.
- `Start-App` - used by every smoke case. Default behaviour must stay the same.
- Later phases build on this: phase 2 extends `Updater`, `PanelUpdate` and `FakeUpdateServer`; phase 3 uses `sign-update.sh`, the version parameter and the built-in key constant; phase 4 uses `parseVersion()`, `compareVersions()` and the version from `updateSource()`.

## Conventions

- **Naming**: files in PascalCase; free functions and methods in camelCase; members `m_x`; constants in UPPER_CASE; module functions such as `panel_setState`, `team_init`.
- **Formatting**: 4 spaces, Allman braces, spaces inside parentheses (`if( !ok )`, `f( a, b )`), `#pragma once`. Comments are short and say why.
- **Imports**: system headers first, then project headers in quotes. `TeamTelemetry.cpp` includes `winsock2.h` before `windows.h`. `NOMINMAX` is defined by the projects.
- **Error handling**: functions return bool, with an `error` string for the log. Log lines have a lowercase prefix (`window: ...`, `laps: ...`), so `update: ...` fits. picojson throws `std::overflow_error` on numbers such as 1e999; `parsePanelCommand()` (`PanelMessages.cpp:67-82`) catches it and also checks that the whole text was consumed. Do both for the manifest body.
- **Types**: plain structs with default member values; std::string holds UTF-8.
- **Threads**: picojson, `g_cfg` and `printf` about results on the main thread only; the worker only fetches bytes.
- **Scripts**: PowerShell files are pure ASCII and run on Windows PowerShell 5.1, so C# in `Add-Type` is limited to C# 5. Shell scripts use `set -euo pipefail`.
- **Testing**: `CHECK( cond )`, no framework. Smoke cases set `$script:flip = [bool]$ForceFail` before an assertion so that `SMOKE_FORCE_FAIL=1` works, use `Wait-Until`, `Wait-Text`, `Assert`, and end with `Exit-App`.
- **Project files**: no globbing; add new files to `iron.vcxproj` and `.filters` by hand.

## Edge cases

- Versions: leading zeros, two parts, `n` of 0 or above 999, signs, spaces, trailing text, very long digit strings (avoid int overflow), empty, `dev`. `2026.12.27` is lower than `2026.12.27.1`, and `.10` is higher than `.9`.
- Signed text: no newline, 127 or 129 hex characters, non-hex, CRLF after the signature, trailing bytes after the JSON, missing or wrongly typed fields, sha256 of the wrong length, size as a fraction, over 4096 bytes. The reader must notice more than 4096 bytes and not cut the text off silently.
- Signature is checked before the body is parsed; a public key that isn't on the curve makes the BCrypt import fail, which must be a rejection and not a crash.
- Overrides: all three set with a versioned build (ignored), one or two set with a dev build (off), all three with a dev build (on), placeholder key (off).
- Older or equal version with a valid signature: logs `update: up to date`.
- `check_updates` false: `update: not checking: <why>`, and no request. The `why` field in `UpdateSource` can carry this reason.
- Exit while the request is still running; window closed when the result arrives; web view recreated later (the stored state is sent again by `sendState()`).
- `sign-update.sh`: r or s shorter than 64 hex digits, or with a leading 00 byte in DER.

## Risks

- **State key count**: expected change from 15 to 17 keys (done).
- **Which version to show**: with overrides, the smoke test needs the overridden version in the window. Use `UpdateSource::version` for the page and the comparison (phase 4 states the same), with `appVersion()` as its value otherwise.
- **`publish.ps1` until phase 3**: it builds without `AppVersion`, so its packages say `dev`. Phase 3 adds `-Version`. Don't publish an installer in between.
- **Incremental version change**: `Test-Installer` must build with `2020.1.2`, package, check, then build without a version and check for `dev`. Otherwise the versioned exe stays in `x64\Release` until the next command builds again. That the resource compiler step notices a changed `/p:` value was (unverified); this test is what proves it.
- **Resource compiler**: stringizing a bare `2026.12.27` in `app.rc` is common practice but was (unverified) here. If it fails, define a quoted string for the `ResourceCompile` item only.
- **Automatic proxy detection**: it may add seconds, also for loopback (unverified). There are five app starts in the 120 s limit, so measure the server-gone case early. WinHTTP timeouts apply per step, so the total can exceed 10 s.
- **Redirects**: `latest/download` on GitHub redirects to another host. WinHTTP follows https to https by default and refuses https to http (unverified); don't loosen that. Check for status 200 after the redirects.
- **Key formats**: BCrypt wants r then s, 64 bytes, and an `ECCPUBLICBLOB` of an 8-byte header plus X and Y. `ECDsaCng.SignHash` returns r then s, and `CngKey.Export( EccPublicBlob )` has the same 8-byte header (unverified). Convert only the openssl side from DER.
- **Two openssl versions on this Mac**: `/opt/homebrew/bin/openssl` is OpenSSL 4.0.3, `/usr/bin/openssl` is LibreSSL 3.3.6. Run `sign-update.sh` and the 300-signature loop with both. Use a throwaway key in a temp folder; never create the real key and never print a private key.
- **Test variables must not leak**: set the three `SLIDE_GUIDE_TEST_*` variables on the started process only (`StartInfo.EnvironmentVariables`), not on the smoke script, and leave `Start-App` unchanged for other cases.
- **Tray menu in the smoke test**: `WM_PANEL_TRAY` is `WM_APP + 3` (0x8003), private to `ControlPanel.cpp:24`; `wndProc` reads the event from `LOWORD(lParam)` (`WM_CONTEXTMENU`, 0x7B) and the position from `wParam`. Post it, read with `Get-Menus` and `MenuItems`, then close the menu before the next step. Phase 1 added `Open-TrayMenu` and `Assert-TrayMenu` for this.
- **`Exit-App` needs the page**. After the check with the window closed, open the window again and call `Wait-Page` first. Choosing the tray entry does that and tests it too.
- **Log checks**: `Select-String -Path $AppLog` on the running app's log is already used. The log is truncated at each start, so each start sees only its own line, but wait for the new process before reading.
- **Window height**: the client area is fixed at 560 x 884 (`ControlPanel.cpp:34-35`), and one more footer line can cause scrolling. Check in the browser with `2026.12.27.999` and an available update.
- **Decision log**: no contradiction found in phase 1. bcrypt is already linked for x64, `origin` is `tinetti/slide-guide-overlays` as in the spec's address, and a comment in `installer/publish.ps1:13` said the repo is public. "No release yet" is a handled failure.
- **Sim PC availability**: all checks depend on it, and it was not contacted. If it is unreachable or nobody is logged in, smoke results can't be claimed.
