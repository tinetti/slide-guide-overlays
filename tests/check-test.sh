#!/usr/bin/env bash
# Tests tests/check.sh in a terminal, with stand-ins for what it runs. Doesn't use the Sim PC.
set -euo pipefail

cd "$(dirname "$0")/.."
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
mkdir "$dir/tests" "$dir/installer"
cp tests/check.sh "$dir/tests/"
cat > "$dir/tests/sim-pc.sh" <<'S'
#!/usr/bin/env bash
if [ "$1" = cases ]; then printf '%s\n' toggles graphs vrstacks; exit; fi
echo "sim-pc $*" >> "$CALLS"
[ "$1" != "${BREAK:-}" ]
S
cat > "$dir/installer/release.sh" <<'S'
#!/usr/bin/env bash
echo "release $*" >> "$CALLS"
S
chmod +x "$dir"/*/*.sh
export CALLS="$dir/calls"
failures=0

# expect_run <what> <exit code> <calls, with ; after each> <text in the output> <command>...
expect_run() {
    local what="$1" want="$2" calls="$3" text="$4" out status=0 found
    shift 4
    : > "$CALLS"
    out="$("$@" 2>&1 < /dev/null)" || status=$?
    found="$(tr '\n' ';' < "$CALLS")"
    if [ "$status" -eq "$want" ] && [ "$found" = "$calls" ] && [[ "$out" == *"$text"* ]]; then echo "ok: $what"; return; fi
    echo "FAILED: $what: exit code $status, calls '$found'"
    printf '%s\n' "$out" | sed 's/^/    /'
    failures=$((failures + 1))
}

# Presses keys in the checklist, in Tcl notation
press() {
    /usr/bin/expect -c "
        set timeout 10
        spawn -noecho $dir/tests/check.sh
        expect { {enter runs} {} timeout { exit 99 } }
        foreach key {$1} { send -- [subst \$key]; after 50 }
        expect { eof {} timeout { exit 99 } }
        exit [lindex [wait] 3]"
}

check="$dir/tests/check.sh"
expect_run "checks by name" 0 "sim-pc unit;sim-pc smoke graphs vrstacks;" "PASS: unit graphs vrstacks" "$check" vrstacks unit graphs
expect_run "all of them" 0 "release --self-test;sim-pc unit;sim-pc installer;sim-pc scan;sim-pc smoke toggles graphs vrstacks;" "PASS" "$check" all
expect_run "the others run after a failure" 1 "sim-pc unit;sim-pc scan;" "FAIL: unit" env BREAK=unit "$check" unit scan
expect_run "an unknown name" 2 "" "usage" "$check" unit nonsense
expect_run "no terminal and no names" 2 "" "usage" "$check"

expect_run "space ticks and the arrows move" 0 "sim-pc unit;sim-pc scan;" "PASS: unit scan" press '{\033\[B} { } {\033\[B} {\033\[B} { } {\r}'
expect_run "space again unticks" 0 "sim-pc unit;" "PASS: unit" press '{ } { } j { } {\r}'
expect_run "a ticks all" 0 "release --self-test;sim-pc unit;sim-pc installer;sim-pc scan;sim-pc smoke toggles graphs vrstacks;" "PASS" press 'a {\r}'
expect_run "a again unticks all" 0 "" "Nothing to run" press 'a a {\r}'
expect_run "s ticks the smoke cases" 0 "sim-pc smoke toggles graphs vrstacks;" "PASS" press 's {\r}'
expect_run "up from the first goes to the last" 0 "sim-pc smoke vrstacks;" "PASS: vrstacks" press '{\033\[A} { } {\r}'
expect_run "q runs nothing" 130 "" "Nothing was run" press 'a q'

[ "$failures" -eq 0 ] || { echo "FAIL: $failures check tests"; exit 1; }
echo "PASS: check tests"
