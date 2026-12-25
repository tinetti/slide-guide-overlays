# team-relay

UDP relay for team telemetry (protocol v1: 32-byte HMAC-SHA256 tag + JSON body, max 1200 bytes).
It verifies each packet with the team key, drops replays, echoes a signed reply to the sender and forwards the original bytes to every other live peer (peers expire after 10 s of silence).

## Build

    cargo build --release --manifest-path relay/Cargo.toml
    cargo test --manifest-path relay/Cargo.toml

## Install (owner, on the server)

Needs `cargo` and `sudo`. From a checkout on the server:

    relay/install.sh

The first run installs the binary and the unit, creates an empty `/etc/team-relay/env` (mode 0600) and stops. Fill in the key with `sudoedit /etc/team-relay/env` (one line: `TEAM_KEY=<key>`; generate it with `openssl rand -hex 32`, typed straight into the editor), then run the script again. It enables and restarts the service and checks that it is listening on UDP 47800. Run it again after a `git pull` to upgrade. Optional `BIND=host:port` in the same file (default `0.0.0.0:47800`).

Deploy checklist:
1. `relay/install.sh`, set the key, `relay/install.sh` again
2. Forward UDP 47800 to the server and set DNS (below)
3. From outside the LAN, check that `%TEMP%\slide-guide-overlays.log` on a client shows `team: ... echoes=N` with N > 0 while driving

## Network

Forward UDP port 47800 on the router to the server.

DNS: clients default to `slideguide.tinetti.net`. Point its public A record at the WAN IP. The router has no NAT hairpinning, so LAN clients must resolve the same name to the server's LAN IP (split DNS: a local DNS override, or a hosts-file entry on each LAN PC).

## Teammates

Give each teammate the key over a private channel (not chat logs or email threads you keep); they put it in their app config. Rotating means editing the env file, `systemctl restart team-relay`, and redistributing.

The relay logs only peer join/expire lines with names, never the key.
