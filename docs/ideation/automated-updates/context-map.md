# Context Map: automated-updates

**Phase**: 1
**Gates**: 5/5 ready
**Verdict**: GO

Read-only scout. Nothing was built or run, and the Sim PC was not contacted. Points marked (unverified) come from general knowledge of the tool or API, not from this repo.

## Gates

| Gate                 | Status | Evidence |
| -------------------- | ------ | -------- |
| Scope clarity        | ready  | The spec names 6 new and 17 modified files. All the modified ones exist and were read in the relevant places; insertion points are listed below. |
| Pattern familiarity  | ready  | `LapImport.h/.cpp`, `hmacSha256()` (`TeamTelemetry.cpp:20-37`), `test_hmac_vector()` (`tests/telemetry_tests.cpp:69`), `FakeRelay` (`tests/smoke.ps1:564`), `panel_setState()` (`ControlPanel.cpp:687`) were read. |
| Dependency awareness | ready  | Consumers of every changed interface were searched with `rg`; see Dependencies. No existing code uses WinHTTP, `VERSIONINFO` or `AppVersion`. |
| Edge case coverage   | ready  | The spec lists the bad inputs; more are listed under Edge cases. |
| Test strategy        | ready  | `tests/sim-pc.sh build`, `unit`, `installer`, `smoke update`, `smoke window`, `smoke status`, `smoke settings`. Smoke needs John logged in at the Sim PC's desktop, with iRacing and the app closed (`tests/sim-pc.ps1:17-28`). |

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
- `app.rc`: two lines today, icon id 1 and `PANEL_HTML`. A `VERSIONINFO` with id 1 doesn't clash with the icon (another resource type).
- `tests/telemetry-tests.vcxproj:57` libraries, 78-93 sources, 94-105 headers, 107 test data.
- `tests/sim-pc.ps1:58-61`: `Invoke-Build` gets an optional version, passed as `/p:AppVersion=...`; add nothing to the command line without one.
- `installer/build-installer.ps1:44-59`: the date plus commit block to replace; `$version` is used again at line 130.
- The list of smoke cases is in 6 places: `tests/sim-pc.sh:3, 7, 15`, `tests/sim-pc.ps1:5`, `tests/smoke.ps1:5` and its switch at 2106-2121. `CLAUDE.md` lists them too.

## Dependencies

- `PanelMessages.h` `PanelState` / `panelStateJson()` - consumed by `main.cpp:352-374`, `ui/panel.html` (`render()`), and tests at `tests/telemetry_tests.cpp:420-493, 1079-1084, 1709-1715`.
- **`tests/telemetry_tests.cpp:471` checks that the state JSON has exactly 15 keys.** Adding `version` and `update` makes it 17; update that check on purpose.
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

- **State key count**: `tests/telemetry_tests.cpp:471` fails as soon as the JSON grows. Expected; change it to 17 if the two new keys are `version` and `update`.
- **Which version to show**: with overrides, the smoke test needs the overridden version in the window. Use `UpdateSource::version` for the page and the comparison (phase 4 states the same), with `appVersion()` as its value otherwise.
- **`publish.ps1` until phase 3**: it builds without `AppVersion` (line 61), so after this phase its packages say `dev` instead of date plus commit. Phase 3 adds `-Version`. Don't publish an installer in between; `publish.ps1` is not in this phase's file list.
- **Incremental version change**: `Test-Installer` must build with `2020.1.2`, package, check, then build without a version and check for `dev`. Otherwise the versioned exe stays in `x64\Release` until the next command builds again. That the resource compiler step notices a changed `/p:` value is (unverified); this test is what proves it.
- **Resource compiler**: stringizing a bare `2026.12.27` in `app.rc` is common practice but (unverified) here. If it fails, define a quoted string for the `ResourceCompile` item only.
- **Automatic proxy detection**: it may add seconds, also for loopback (unverified). There are five app starts in the 120 s limit (`tests/sim-pc.ps1:130`), so measure the server-gone case early. WinHTTP timeouts apply per step, so the total can exceed 10 s.
- **Redirects**: `latest/download` on GitHub redirects to another host. WinHTTP follows https to https by default and refuses https to http (unverified); don't loosen that. Check for status 200 after the redirects.
- **Key formats**: BCrypt wants r then s, 64 bytes, and an `ECCPUBLICBLOB` of an 8-byte header plus X and Y. `ECDsaCng.SignHash` returns r then s, and `CngKey.Export( EccPublicBlob )` has the same 8-byte header (unverified). Convert only the openssl side from DER.
- **Two openssl versions on this Mac**: `/opt/homebrew/bin/openssl` is OpenSSL 4.0.3, `/usr/bin/openssl` is LibreSSL 3.3.6. Run `sign-update.sh` and the 300-signature loop with both. Use a throwaway key in a temp folder; never create the real key and never print a private key.
- **Test variables must not leak**: set the three `SLIDE_GUIDE_TEST_*` variables on the started process only (`StartInfo.EnvironmentVariables`), not on the smoke script, and leave `Start-App` unchanged for other cases.
- **Tray menu in the smoke test**: no existing case opens it. `WM_PANEL_TRAY` is `WM_APP + 3` (0x8003), private to `ControlPanel.cpp:24`; `wndProc` reads the event from `LOWORD(lParam)` (`WM_CONTEXTMENU`, 0x7B) and the position from `wParam`. Post it, read with `Get-Menus` and `MenuItems`, then close the menu before the next step.
- **`Exit-App` needs the page** (`tests/smoke.ps1:702`). After the check with the window closed, open the window again and call `Wait-Page` first. Choosing the tray entry does that and tests it too.
- **Log checks**: `Select-String -Path $AppLog` on the running app's log is already used (for example line 1089). The log is truncated at each start, so each start sees only its own line, but wait for the new process before reading.
- **Window height**: the client area is fixed at 560 x 884 (`ControlPanel.cpp:34-35`), and one more footer line can cause scrolling. Check in the browser with `2026.12.27.999` and an available update.
- **Decision log**: no contradiction found. bcrypt is already linked for x64 (`iron.vcxproj:131, 150`), `origin` is `tinetti/slide-guide-overlays` as in the spec's address, and a comment in `installer/publish.ps1:13` says the repo is public. Whether a release exists was not checked; "no release yet" is a handled failure.
- **Sim PC availability**: all checks depend on it, and it was not contacted. If it is unreachable or nobody is logged in, smoke results can't be claimed.
