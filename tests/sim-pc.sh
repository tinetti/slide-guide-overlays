#!/usr/bin/env bash
# Builds and tests this working tree on the Sim PC (Windows) over SSH.
#   tests/sim-pc.sh build | unit | side | installer | scan | package <version> | smoke all | smoke <case>... | cases
# side measures the estimated position on John's recordings there (testdata/side_recordings.txt).
# package builds that version's installer, without tests, and copies it to x64/ here. scan has Defender scan a
# dev installer and what is in it. cases lists the smoke cases.
# Runs from any worktree on this Mac take turns, because they share one folder and one desktop there.
# SIM_PC overrides the host. SMOKE_FORCE_FAIL=1 flips one smoke assertion, to prove a failure is reported.
# A smoke run with every case fails if the cases take over 300 s together. SMOKE_LIMIT=<seconds> sets the limit of any smoke run.
set -euo pipefail

smoke_cases=(toggles status window settings move palette stacks graphs gear metrics lineup menu choices reference drivers corners side widgets vrlayer vrstacks zoom layouts layoutfile import coach update updateinstall)

usage() { echo "usage: tests/sim-pc.sh build | unit | side | installer | scan | package <version> | cases | smoke all | smoke <case>..., of: ${smoke_cases[*]}" >&2; exit 2; }

cmd="${1:-}"
args=("$cmd")
case "$cmd" in
    build|unit|side|installer|scan) [ $# -eq 1 ] || usage ;;
    cases) printf '%s\n' "${smoke_cases[@]}"; exit ;;
    package)
        [ $# -eq 2 ] || usage
        # Like parseVersion() in Update.cpp
        [[ "$2" =~ ^[2-9][0-9]{3}\.([1-9]|1[0-2])\.([1-9]|[12][0-9]|3[01])(\.[1-9][0-9]{0,2})?$ ]] || { echo "sim-pc: not a version: $2" >&2; exit 2; }
        args+=(-Version "$2") ;;
    smoke)
        [ $# -ge 2 ] || usage
        cases=("${@:2}")
        if [ "${cases[*]}" = all ]; then cases=("${smoke_cases[@]}"); fi
        for c in "${cases[@]}"; do
            case " ${smoke_cases[*]} " in *" $c "*) ;; *) usage ;; esac
        done
        args+=("$(IFS=+; echo "${cases[*]}")")  # PowerShell would split at a comma
        if [ "${SMOKE_FORCE_FAIL:-}" = 1 ]; then args+=(-ForceFail); fi
        limit=300
        for c in "${smoke_cases[@]}"; do
            case " ${cases[*]} " in *" $c "*) ;; *) limit="" ;; esac  # not a full run
        done
        limit="${SMOKE_LIMIT:-$limit}"
        if [ -n "$limit" ]; then
            [[ "$limit" =~ ^[1-9][0-9]{0,5}$ ]] || usage
            args+=(-LimitSeconds "$limit")
        fi ;;
    *) usage ;;
esac

# lockf holds the lock until this script ends, however it ends
if [ -z "${SIM_PC_LOCKED:-}" ]; then
    lock="${SIM_PC_LOCK:-$HOME/Library/Caches/slide-guide-sim-pc.lock}"
    lockf -s -k -t 0 "$lock" true || echo "sim-pc: waiting for another run to finish" >&2
    SIM_PC_LOCKED=1 exec lockf -k "$lock" "$0" "$@"
fi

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
package=x64/SlideGuideOverlays.msi
if [ "$cmd" = package ]; then rm -f "$package"; fi  # so that a failure leaves no older one

scp -q "${opts[@]}" "$tmp/slide-guide-ci.tgz" "$tmp/slide-guide-ci.ps1" "$host:"
ssh "${opts[@]}" "$host" "powershell -NoProfile -ExecutionPolicy Bypass -File slide-guide-ci.ps1 ${args[*]}" < /dev/null | tee "$tmp/output"

if [ "$cmd" = package ]; then
    want="$(tr -d '\r' < "$tmp/output" | sed -n 's/^SHA-256: \([0-9A-Fa-f]\{64\}\)$/\1/p' | tr 'A-F' 'a-f')"
    scp -q "${opts[@]}" "$host:slide-guide-ci/$package" "$tmp/package"
    got="$(shasum -a 256 < "$tmp/package" | cut -d ' ' -f 1)"
    [ "$got" = "$want" ] || { echo "FAIL: the package that arrived isn't the one that was built" >&2; exit 1; }
    mkdir -p x64
    mv "$tmp/package" "$package"
    echo "Copied to $package"
fi
