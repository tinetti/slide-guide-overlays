# Implementation Spec: Automated Updates - Phase 1: Version and update check

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

The exe learns its own version from an MSBuild property. At start it downloads one small signed file from the latest GitHub release on a detached thread, and the main thread verifies it with the public key in the exe. If it names a newer version, the Slide Guide window and the tray menu say so. There is no install button yet (phase 2).

Pure code (versions, signature, choosing the source) goes in `Update.h/.cpp` without window, config or iRacing dependencies, so `tests/telemetry_tests.cpp` can test it. The network part is a class that follows `LapImport`: a shared `Job`, a detached thread, `tick()` on the main thread.

Work test-first: failing tests in `suite update`, then the code.

## Decisions Considered and Rejected

- **Updates come from GitHub Releases** - rejected: Google Drive or the relay server. Public, stable URLs without credentials.
- **Manifest signed with John's own ECDSA P-256 key** - rejected: HTTPS with a checksum only, or a paid certificate. The update runs with administrator rights, so access to the GitHub account must not be enough.
- **Check once at each start** - rejected: every 6 hours or every hour. John's choice.
- **Opt-out only in config.json** - rejected: a switch in the window, or none. The window is already fairly full.
- **Only dev builds accept test overrides (version, address and public key)** - rejected: no stated way to test. A released app must not accept any other key.
- **Placeholder public key until John creates the real one** - rejected: needing the key first. A build with the placeholder never checks. Never generate the real key.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit` (then `tests/sim-pc.sh smoke update`)

**Playground**: Unit tests for the pure code; for the page, open `ui/panel.html` in a browser, where it shows sample state.

**Why this approach**: Version, signature and source rules are pure, and there is no Windows compiler on the Mac, so the Sim PC script is the fastest loop there is.

## File Changes

### New Files

| File Path | Purpose |
| --- | --- |
| `Version.h` | `appVersion()` |
| `Version.cpp` | The version string, from the build property |
| `Update.h` | Version compare, signed manifest, source choice, `Updater` |
| `Update.cpp` | Their implementation, BCrypt and WinHTTP |
| `installer/sign-update.sh` | Writes the signed manifest for a package; prints a key's public half |
| `testdata/update_vector.txt` | Throwaway public key and a manifest signed with openssl |

### Modified Files

| File Path | Changes |
| --- | --- |
| `iron.vcxproj` | New files, `winhttp.lib` (x64), `AppVersion` property |
| `iron.vcxproj.filters` | New files |
| `app.rc` | Version resource |
| `main.cpp` | Create and tick the `Updater`, state for page and tray, log the version |
| `ControlPanel.h` | `panel_setTrayUpdate()` |
| `ControlPanel.cpp` | The tray menu's update entry |
| `PanelMessages.h` | Version and update state in `PanelState` |
| `PanelMessages.cpp` | Write them as JSON |
| `ui/panel.html` | Version line |
| `tests/telemetry_tests.cpp` | `suite update` |
| `tests/telemetry-tests.vcxproj` | `Update.cpp`, `winhttp.lib` |
| `tests/smoke.ps1` | `FakeUpdateServer`, case `update` |
| `tests/sim-pc.sh` | Case `update` |
| `tests/sim-pc.ps1` | Case `update`, version in `Invoke-Build`, version check in `Test-Installer` |
| `installer/build-installer.ps1` | Takes the version from the exe |
| `installer/README.txt` | User docs |
| `CLAUDE.md` | Developer docs |

## Implementation Details

### Version

**Overview**: `msbuild ... /p:AppVersion=2026.12.27` builds the version in. Without it the version is `dev`.

- Format: `year.month.day` or `year.month.day.n`, no leading zeros (the resource compiler can read them as octal), n from 1 to 999. Compare the numbers; a missing n is 0.
- Put the preprocessor definition on the `Version.cpp` item only, so another version recompiles one file. Pass the bare number and stringize it in C++.
- `app.rc` gets a `VERSIONINFO` with `ProductVersion` as a string and the numeric version (use a property function to turn dots into commas). `dev` builds say `dev` and 0,0,0,0. The build must pick up a changed or removed `AppVersion` incrementally: check that building with one, then without, gives `dev`.
- `build-installer.ps1` reads `ProductVersion` from the exe and uses it for `version.txt` instead of date plus commit.

**Feedback loop**:
- **Playground**: `Test-Installer` in `tests/sim-pc.ps1` builds with `AppVersion=2020.1.2`.
- **Experiment**: the exe's `ProductVersion` and `version.txt` are both `2020.1.2`; the next `build` gives `dev`.
- **Check command**: `tests/sim-pc.sh installer`

### Signed manifest

**Pattern to follow**: `hmacSha256()` in `TeamTelemetry.cpp` (BCrypt), `testdata/hmac_vector.txt` (shared vector)

One release asset, `update.signed`, so the signature and the content can't come from different releases. The first line is the signature: 128 hex characters, r then s. The rest is the signed body, byte for byte:

```
{"version":"2026.12.27","size":1234567,"sha256":"<64 hex>"}
```

```cpp
bool parseVersion( const std::string& s, int out[4] );
int  compareVersions( const std::string& a, const std::string& b );     // both valid

struct UpdateInfo { std::string version, sha256; uint64_t size = 0; };

// Checks the signature before it looks at the body. `error` says why not, for the log.
bool parseSignedUpdate( const std::string& text, const std::string& publicKeyHex, UpdateInfo& out, std::string& error );

struct UpdateSource { bool enabled = false; std::string version, baseUrl, publicKey, why; };
// `env` returns an environment variable or "". Overrides count only when the version is "dev" and all three are set.
UpdateSource updateSource( const std::string& appVersion, const std::string& builtInKey, const std::function<std::string(const char*)>& env );
```

- ECDSA P-256 over the SHA-256 of the body. The public key is X then Y, 128 hex characters.
- Limits: text at most 4096 bytes; size from 1 byte to 100 MB, a whole number.
- The built-in key is one constant in `Update.cpp`, 128 zeros for now. With that placeholder, `updateSource()` is disabled.
- Overrides: `SLIDE_GUIDE_TEST_VERSION`, `SLIDE_GUIDE_TEST_UPDATE_URL`, `SLIDE_GUIDE_TEST_UPDATE_KEY`. Plain http is allowed only for an overridden address.
- `sign-update.sh <key.pem> <package> <version>` writes `update.signed` to stdout; `sign-update.sh --public-key <key.pem>` prints the 128 hex characters. Convert openssl's DER signature to r and s, each padded to 64 characters. It must work with both Homebrew's openssl and `/usr/bin/openssl`. Never print the key.

**Feedback loop**:
- **Playground**: `suite update` in `tests/telemetry_tests.cpp` with the openssl vector.
- **Experiment**: the vector passes; flip one byte in the body, in r and in s; another key; no newline; empty; 4097 bytes; version `2026.01.05`, `2026.1`, `2026.1.5.0`; size 0, 1.5 and 100 MB + 1.
- **Check command**: `tests/sim-pc.sh unit`

### Updater

**Pattern to follow**: `LapImport.h/.cpp`

```cpp
class Updater   // main thread only
{
public:
    void start( const UpdateSource& source );   // returns at once
    void tick();                                // every frame
    const PanelUpdate& state() const;
};
```

- Gets `<base>/latest/download/update.signed`; base `https://github.com/tinetti/slide-guide-overlays/releases`.
- WinHTTP, synchronous on the thread, automatic proxy, 10 s timeouts, at most 4096 bytes read. User agent `slide-guide-overlays`, nothing about the user or PC. Status other than 200 is a failure.
- The thread only fetches bytes. Parsing (picojson) is on the main thread, in `tick()`.
- `main.cpp` starts it once after `team_init()`, if `General.check_updates` (default true) is true. Don't write the setting to disk for this. Never block exit on it.
- Log exactly one line when it ends: `update: 2026.12.28 is available`, `update: up to date`, `update: check failed: <why>` or `update: not checking: <why>`. The smoke test waits for these.

### Window and tray

- `PanelState` gets `version` and `PanelUpdate { std::string status, version; }`, status `none` or `available`.
- The page shows one quiet line near the footer: `Version 2026.12.27`, and `Version 2026.12.27 - 2026.12.28 is available` when there is one. A failed check shows only the version.
- `panel_setTrayUpdate( const std::string& label )` (main thread; empty = none), passed on like `panel_setState()`: post, never send. The tray menu then has `Update to 2026.12.28...` above Exit, which opens the window.

**Feedback loop**:
- **Playground**: `ui/panel.html` in a browser with sample state.
- **Experiment**: with and without an update; long version `2026.12.27.999`; narrow window.
- **Check command**: `tests/sim-pc.sh smoke update`

### Smoke case `update`

`FakeUpdateServer` (C#, like `FakeRelay`): a `TcpListener` on loopback, a new P-256 key from `ECDsaCng` for each run, and it counts requests. `Start-App` sets the three variables for the app only.

Cases, each with its own start of the app: newer version (window text, and tray entry also with the window closed); same version; bad signature; server gone; `check_updates` false (no request). For every "nothing is offered" case, wait for the log line first, then assert. All of it must fit in the harness's 120 s.

## Testing Requirements

- `suite update` prints `suite update: ok` like the other suites.
- Tests that a versioned build ignores all three overrides, that a dev build without all of them is off, and that the placeholder key turns it off.
- `parsePanelCommand` is unchanged; test the new state JSON.
- `tests/sim-pc.sh smoke window`, `smoke status` and `smoke settings` still pass.

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| Offline, timeout, HTTP error, no release yet | One log line, nothing in the window, next try at the next start |
| Bad signature or content | Same, with the reason |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Updater | Hangs | Dead proxy | Must not delay exit or the main loop | Detached thread, shared job, timeouts |
| Source choice | Release accepts a test key | Override in a versioned build | Foreign code with administrator rights | Checked in one pure function, unit test |
| Version | Stale version after an incremental build | Changed property not noticed | Wrong or endless offers | Installer test builds with, then without |
| sign-update.sh | Short r or s | Leading zero bytes, about 1 in 128 signatures | Update rejected | Pad to 64; loop 300 signatures in a check while developing |

## Validation Commands

```bash
tests/sim-pc.sh build
out=$(tests/sim-pc.sh unit) && printf '%s\n' "$out" | grep -q 'suite update: ok'
tests/sim-pc.sh installer
tests/sim-pc.sh smoke update
tests/sim-pc.sh smoke window
tests/sim-pc.sh smoke status
tests/sim-pc.sh smoke settings
```
