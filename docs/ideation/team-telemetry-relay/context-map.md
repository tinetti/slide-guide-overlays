# Context Map: team-telemetry-relay

**Phase**: 2
**Gates**: 5/5 ready
**Verdict**: GO

## Gates (Phase 2)

| Gate | Status | Evidence |
| ---- | ------ | -------- |
| Scope clarity | ready | New: `TeamTelemetry.h/.cpp`, `OverlaySlipAngleRemote.h`, `tests/telemetry-tests.vcxproj`, `tests/telemetry_tests.cpp` (no `tests/` dir exists yet). Modify: `OverlaySlipAngleFrontRear.h` (ctor l.42-45, inputs l.126-135), `main.cpp` (g_cfg.load l.183, overlays l.219-222, ir_tick l.237, exit l.360-365, enabled default l.137), `iron.vcxproj` (AdditionalDependencies l.96/113 x64, ClCompile l.151-159, ClInclude l.162-173) + `.filters`, `slide-guide-overlays.sln` (l.6-23), `CLAUDE.md`. |
| Pattern familiarity | ready | Read `OverlaySlipAngleFrontRear.h` (ctor, `canShowInVr` l.67, inputs l.126-135), `Overlay.h:42-76` virtuals, `VrPublisher.cpp:191` stats printf, `main.cpp` loop, sln project/config layout, `testdata/hmac_vector.txt` (hex key/body/mac lines). |
| Dependency awareness | ready | `OverlaySlipAngleFrontRear` consumed only by `main.cpp:220` and hotkey toggle `main.cpp:338`; new subclass is the only other consumer. `testdata/hmac_vector.txt` shared with `relay/src/lib.rs` (do not edit). Linker deps additive. |
| Edge case coverage | ready | Spec lists: bad MAC/wrong key/every truncation/malformed JSON/v:2/name 0 or 33 chars/missing slip; replay seq equal/lower, accept after 10 s; >1200 B var dropping; empty team_key = inactive; DNS fail retry 30 s; WSAECONNRESET ignored; 1 s lastSeen -> neutral; p95 empty -> n/a not logged; rate catch-up reset when >100 ms behind; non-driving 1 Hz keepalive. |
| Test strategy | ready | `msbuild tests\telemetry-tests.vcxproj /p:Configuration=Release /p:Platform=x64 && x64\Release\telemetry-tests.exe`; full `msbuild slide-guide-overlays.sln ...`; `grep -rq hmac_vector.txt tests/`; driver-PC awk on `telemetry-latency.log`. CAVEAT: Windows-only; current agent host is macOS (darwin) with no msbuild, so C++ build/tests cannot be executed here. |

## Gates (Phase 1, retained)

| Gate | Status | Evidence |
| ---- | ------ | -------- |
| Scope clarity | ready | relay crate + `testdata/hmac_vector.txt` + `.gitignore`. Done in commit eb8ff8d. |
| Pattern familiarity | ready | Spec-pinned Rust API; slip/geom key names from `OverlaySlipAngleFrontRear.h:126-135`. |
| Dependency awareness | ready | Standalone crate; hmac vector shared with phase 2. |
| Edge case coverage | ready | len bounds, MAC flips, v!=1, name length, replay, expiry, NAT rebinding, TEAM_KEY missing. |
| Test strategy | ready | `~/.cargo/bin/cargo test/fmt/clippy --manifest-path relay/Cargo.toml`. |

## Key Patterns

- `testdata/hmac_vector.txt` — three lines `key=<hex>`, `body=<hex>`, `mac=<hex>`; key is ASCII `team-relay-test-key-v1`; body JSON key order: v,name,driving,seq,ts,slip{VelocityX,VelocityY,YawRate,SteeringWheelAngle},geom{cg_to_front_axle_m,cg_to_rear_axle_m,steering_ratio},vars{Throttle,Brake}. Note `vars` is a JSON object (not array) — `Packet::vars` pair-vector must serialize as object, preserving order (picojson::object is std::map => alphabetical on re-encode; fine since MAC is over received bytes).
- `OverlaySlipAngleFrontRear.h:42-45` — only ctor, hardcodes name; add protected `(const char* name)` ctor. `canShowInVr` at l.67 is `virtual ... const` in protected section; geom reads l.133-135 use `m_name`, so the remote overlay's own section would be read if left in place — must move into base `readInputs`, and remote override supplies sender geom.
- Neutral sample: when `readInputs` returns false, zeroed inputs already give 0 deg via the `velocityMagnitude > minVelocity` guard (~l.157); simplest is zero inputs + default geom.
- `VrPublisher.cpp:191` — console stats printf style, 30 s cadence.
- `Overlay.h:46-47,76` — `canEnableWhileNotDriving`, `canEnableWhileDisconnected`, `canShowInVr` virtuals.
- irsdk lookup: `irsdkCVar(const char*)` (`irsdk/irsdk_client.h:115`), `irsdk_varNameToIndex` (`irsdk_defines.h:396`). Driver name: `Car::userName` (`iracing.h:55`).
- sln: projects use GUID type `{8BC9CEB8-...}`, only Debug|x64/Release|x64 configs (l.11-23); new test project needs a fresh GUID + 4 config lines.

## Dependencies

- `OverlaySlipAngleFrontRear.h` — consumed by `main.cpp:220` (instantiation), `main.cpp:338` (hotkey toggles its `enabled`), and new `OverlaySlipAngleRemote.h`.
- `main.cpp:137` — `handleConfigChange` uses `g_cfg.getBool(name,"enabled",true)` for every overlay: remote overlay would default ENABLED. Spec requires default false; needs a per-overlay default (e.g. virtual or special-case) — touch this.
- `iron.vcxproj` — x64 configs are the Debug|x64/Release|x64 ItemDefinitionGroups at l.96 and l.113 (they include dwmapi.lib); l.128/146 are Win32.
- `testdata/hmac_vector.txt` — also consumed by `relay/src/lib.rs` (`include_str!`); read-only for phase 2.
- `relay/` (phase 1) — wire-format peer; no code changes.

## Conventions

- **Naming**: `team_init/team_tick/team_shutdown` mirror `ir_tick` style; overlay classes `OverlayXxx`, header-only; config sections = overlay name; `General.*` keys for app-wide.
- **Imports**: `#pragma once`; picojson needs `PICOJSON_USE_RVALUE_REFERENCE=0` (also in test project) plus `NOMINMAX`, `_CRT_SECURE_NO_WARNINGS`.
- **Error handling**: printf to console, never block the loop; never print `team_key`.
- **Types**: plain structs, std::string/std::vector, minimal STL.
- **Testing**: no existing C++ harness; new assert-based `CHECK` macro console exe; testdata path via `/D TESTDATA_DIR` from `$(SolutionDir)`.
- New files must be added by hand to `iron.vcxproj` and `.filters`.

## Risks

- Platform: builder/scout host is macOS with no msbuild; C++ compile and `telemetry-tests.exe` cannot run here. Pure codec could be smoke-compiled with clang only if BCrypt/Winsock are stubbed — not available. Builder must report that Windows build/tests were not executed.
- Spec inconsistency: File Changes table says `team_drivingTeammate(SlipInputs&, std::string& name)`; Implementation step 5 and remote overlay use `(SlipInputs&, SlipGeom&, std::string&)`. Use the 3-arg form.
- `readInputs` signature in spec has no name param; remote overlay stores `m_teammate` and must draw it in the readout (`DrawText` ~l.453) — base needs a hook or the subclass must override drawing minimally.
- `main.cpp:137` enabled-default-true would turn the remote overlay on by default; contradicts spec rollout ("defaults false").
- Moving geom reads into base `readInputs` keeps them keyed on `m_name`; base default must still use `m_name` (local overlay) — remote never reads its own geom section.
- `team_tick` geom for sending must read the `OverlaySlipAngleFrontRear` section explicitly, not `m_name`.
- picojson object is std::map: re-encoding reorders keys; never re-serialize to verify — MAC over raw received body bytes.
- Only one overlay may publish to VR (`Overlay.h:76`); remote must return false.
- Spec stats: "Only emitted while DRIVING"; log line omitted if no echoes (n/a console only).
- Decision log: no contradictions with codebase (picojson vendored at `picojson.h`, no TLS/WinHTTP code present, relay exists in `relay/`).
