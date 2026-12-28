#!/usr/bin/env bash
# Runs the checks you tick in a list, or the ones you name.
#   tests/check.sh                  shows the list
#   tests/check.sh all | <name>...  names as in the list
# All of them run, also after a failure. Exit code 1 if any failed. Written for the Mac's bash 3.2.
set -euo pipefail

cd "$(dirname "$0")/.."
others=(release unit installer scan)
# shellcheck disable=SC2207
smoke=($(tests/sim-pc.sh cases))
names=("${others[@]}" "${smoke[@]}")
count=${#names[@]}
ticked=()
for ((i = 0; i < count; i++)); do ticked[i]=0; done

usage() { echo "usage: tests/check.sh [all | <name>...], of: ${names[*]}" >&2; exit 2; }

describe() {
    case "$1" in
        release)   echo "the release script on stand-ins; only on this Mac" ;;
        unit)      echo "unit tests" ;;
        installer) echo "version, files and hashes in the MSI" ;;
        scan)      echo "Defender scan of the MSI, the exe and the VR layer" ;;
        *)         echo "smoke test in the real window" ;;
    esac
}

draw() {
    local i mark pointer
    for ((i = 0; i < count; i++)); do
        mark=' ' pointer=' '
        if [ "${ticked[i]}" = 1 ]; then mark=x; fi
        if [ "$i" = "$at" ]; then pointer='>'; fi
        printf '\033[K%s [%s] %-14s %s\n' "$pointer" "$mark" "${names[i]}" "$(describe "${names[i]}")"
    done
}

# Ticks everything from number $1 on, or unticks it if all of that is ticked
toggle_from() {
    local i to=0
    for ((i = $1; i < count; i++)); do if [ "${ticked[i]}" = 0 ]; then to=1; fi; done
    for ((i = $1; i < count; i++)); do ticked[i]=$to; done
}

pick() {
    local key rest
    at=0
    echo "space ticks, a all, s all smoke tests, enter runs them, q quits"
    printf '\033[?25l'  # no cursor
    trap 'printf "\033[?25h"' EXIT
    draw
    while IFS= read -rsn1 key; do
        case "$key" in
            $'\033')
                rest=
                IFS= read -rsn2 -t 1 rest || true
                case "$rest" in '[A') key=k ;; '[B') key=j ;; esac ;;
        esac
        case "$key" in
            k) at=$(((at + count - 1) % count)) ;;
            j) at=$(((at + 1) % count)) ;;
            ' ') ticked[at]=$((1 - ticked[at])) ;;
            a) toggle_from 0 ;;
            s) toggle_from ${#others[@]} ;;
            q) echo "Nothing was run"; exit 130 ;;
            '') break ;;  # enter
        esac
        printf '\033[%dA' "$count"
        draw
    done
    printf '\033[?25h'
}

if [ $# -eq 0 ]; then
    [ -t 0 ] && [ -t 1 ] || usage
    pick
elif [ "$*" = all ]; then
    toggle_from 0
else
    for name in "$@"; do
        found=
        for ((i = 0; i < count; i++)); do if [ "${names[i]}" = "$name" ]; then ticked[i]=1 found=1; fi; done
        [ -n "$found" ] || usage
    done
fi

chosen=() cases=() failed=()
# run <name> <command>...
run() {
    local name="$1"
    shift
    echo "=== $name"
    "$@" || failed+=("$name")
}
for ((i = 0; i < count; i++)); do
    [ "${ticked[i]}" = 1 ] || continue
    chosen+=("${names[i]}")
    case "${names[i]}" in
        release) run release installer/release.sh --self-test ;;
        unit | installer | scan) run "${names[i]}" tests/sim-pc.sh "${names[i]}" ;;
        *) cases+=("${names[i]}") ;;  # together, with one build
    esac
done
if [ ${#chosen[@]} -eq 0 ]; then echo "Nothing to run"; exit; fi
if [ ${#cases[@]} -gt 0 ]; then run smoke tests/sim-pc.sh smoke "${cases[@]}"; fi

echo
if [ ${#failed[@]} -gt 0 ]; then echo "FAIL: ${failed[*]}"; exit 1; fi
echo "PASS: ${chosen[*]}"
