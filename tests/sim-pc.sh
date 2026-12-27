#!/usr/bin/env bash
# Builds and tests this working tree on the Sim PC (Windows) over SSH.
#   tests/sim-pc.sh build | unit | installer | smoke <toggles|status|window|settings|move|stacks|graphs|lineup|menu|choices|reference|vrlayer|vrstacks|import|update|updateinstall>
# SIM_PC overrides the host. SMOKE_FORCE_FAIL=1 flips one smoke assertion, to prove a failure is reported.
set -euo pipefail

usage() { echo "usage: tests/sim-pc.sh build | unit | installer | smoke <toggles|status|window|settings|move|stacks|graphs|lineup|menu|choices|reference|vrlayer|vrstacks|import|update|updateinstall>" >&2; exit 2; }

cmd="${1:-}"
args=("$cmd")
case "$cmd" in
    build|unit|installer) [ $# -eq 1 ] || usage ;;
    smoke)
        [ $# -eq 2 ] || usage
        case "$2" in toggles|status|window|settings|move|stacks|graphs|lineup|menu|choices|reference|vrlayer|vrstacks|import|update|updateinstall) ;; *) usage ;; esac
        args+=("$2")
        if [ "${SMOKE_FORCE_FAIL:-}" = 1 ]; then args+=(-ForceFail); fi ;;
    *) usage ;;
esac

cd "$(dirname "$0")/.."
host="${SIM_PC:-john@skytech.local}"
opts=(-o BatchMode=yes -o ConnectTimeout=10)
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# The working tree, not HEAD: tracked plus new files. Ignored files (keys, config) are never listed.
git ls-files -coz --exclude-standard | while IFS= read -r -d '' f; do
    if [ -e "$f" ]; then printf '%s\0' "$f"; fi
done > "$tmp/files"
COPYFILE_DISABLE=1 tar --null -T "$tmp/files" -czf "$tmp/slide-guide-ci.tgz"
cp tests/sim-pc.ps1 "$tmp/slide-guide-ci.ps1"

scp -q "${opts[@]}" "$tmp/slide-guide-ci.tgz" "$tmp/slide-guide-ci.ps1" "$host:"
ssh "${opts[@]}" "$host" "powershell -NoProfile -ExecutionPolicy Bypass -File slide-guide-ci.ps1 ${args[*]}" < /dev/null
