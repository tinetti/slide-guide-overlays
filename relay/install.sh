#!/usr/bin/env bash
# Build and (re)install the relay on this Linux server. Safe to re-run for upgrades.
# Never writes the key: creates an empty env file once, then stops until you fill it.
set -euo pipefail
cd "$(dirname "$0")"

cargo test --release
cargo build --release

sudo install -m 0755 target/release/team-relay /usr/local/bin/team-relay
sudo install -m 0644 team-relay.service /etc/systemd/system/team-relay.service
sudo install -d -m 0700 /etc/team-relay
sudo test -e /etc/team-relay/env || sudo install -m 0600 /dev/null /etc/team-relay/env
sudo systemctl daemon-reload

if ! sudo grep -q '^TEAM_KEY=.' /etc/team-relay/env; then
    echo "No TEAM_KEY yet. Run: sudoedit /etc/team-relay/env   (one line: TEAM_KEY=<openssl rand -hex 32>)"
    echo "Then re-run this script."
    exit 1
fi

sudo systemctl enable team-relay
sudo systemctl restart team-relay
sleep 1
systemctl is-active team-relay
sudo ss -ulpn | grep ':47800 ' >/dev/null && echo "listening on UDP 47800" || { echo "not listening on 47800 (custom BIND?)"; exit 1; }
