# team-relay

UDP relay for team telemetry (protocol v1: 32-byte HMAC-SHA256 tag + JSON body, max 1200 bytes).
It verifies each packet with the team key, drops replays, echoes a signed reply to the sender and forwards the original bytes to every other live peer (peers expire after 10 s of silence).

## Build

    cargo build --release --manifest-path relay/Cargo.toml
    cargo test --manifest-path relay/Cargo.toml

## Install (owner, on the server)

    sudo install -m 0755 relay/target/release/team-relay /usr/local/bin/team-relay
    sudo install -m 0644 relay/team-relay.service /etc/systemd/system/team-relay.service
    sudo install -d -m 0700 /etc/team-relay
    sudo install -m 0600 /dev/null /etc/team-relay/env
    sudoedit /etc/team-relay/env     # one line: TEAM_KEY=<long random string>
    sudo systemctl daemon-reload && sudo systemctl enable --now team-relay
    systemctl status team-relay

Generate a key with e.g. `openssl rand -hex 32`, typed straight into the editor. Optional `BIND=host:port` in the same file (default `0.0.0.0:47800`).

## Network

Forward UDP port 47800 on the router to the server.

DNS: clients default to `slideguide.tinetti.net`. Point its public A record at the WAN IP. The router has no NAT hairpinning, so LAN clients must resolve the same name to the server's LAN IP (split DNS: a local DNS override, or a hosts-file entry on each LAN PC).

## Teammates

Give each teammate the key over a private channel (not chat logs or email threads you keep); they put it in their app config. Rotating means editing the env file, `systemctl restart team-relay`, and redistributing.

The relay logs only peer join/expire lines with names, never the key.
