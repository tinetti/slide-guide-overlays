#!/usr/bin/env bash
# Publishes main as a GitHub release, which the installed apps then offer as an update. Runs on the Mac.
#   installer/release.sh               asks before it starts; the Sim PC builds and tests the package
#   installer/release.sh --self-test   tries this script on temporary repositories; publishes nothing
# The version is today's date, then .1, .2 and so on. The signing key is in ~/.config/slide-guide/update-key.pem
# (SLIDE_GUIDE_UPDATE_KEY overrides the path). Only openssl reads it. See "Releases" in CLAUDE.md.
set -euo pipefail

usage() { echo "usage: installer/release.sh [--self-test]" >&2; exit 2; }
fail() { echo "release: $1" >&2; exit 1; }

openssl="${OPENSSL:-openssl}"
repo=github.com/tinetti/slide-guide-overlays  # where Update.cpp looks for releases
package_name=SlideGuideOverlaysSetup.exe

# The self-test replaces these three. Nothing else may choose others.
github() { gh "$@"; }
build_package() { tests/sim-pc.sh package "$1"; }
today() { date +%Y.%-m.%-d; }

# --- Versions

is_version() { [[ "$1" =~ ^[2-9][0-9]{3}\.([1-9]|1[0-2])\.([1-9]|[12][0-9]|3[01])(\.[1-9][0-9]{0,2})?$ ]]; }  # like parseVersion() in Update.cpp

is_higher() {
    local i a b
    IFS=. read -r -a a <<< "$1.0"  # the added 0 is the fourth number, if there are three
    IFS=. read -r -a b <<< "$2.0"
    for i in 0 1 2 3; do
        if [ "${a[i]}" -ne "${b[i]}" ]; then [ "${a[i]}" -gt "${b[i]}" ]; return; fi
    done
    return 1
}

# The first version of today without a tag on the remote
next_version() {
    local tags day version n=0
    tags="$(git ls-remote --tags origin)" || fail "can't read the tags of origin"
    day="$(today)"
    version="$day"
    while [[ "$tags"$'\n' == *$'\t'"refs/tags/v$version"$'\n'* ]]; do
        n=$((n + 1))
        version="$day.$n"
    done
    is_version "$version" || fail "no version is left for today: $version"
    printf '%s' "$version"
}

# --- Signature

# The key that the app checks updates with
app_public_key() {
    local key
    key="$(sed -n '/UPDATE_PUBLIC_KEY =/,/;/p' Update.cpp | sed -n 's/^[^"]*"\([^"]*\)".*$/\1/p' | tr -d '\n' | tr 'A-F' 'a-f')"
    [[ "$key" =~ ^[0-9a-f]{128}$ ]] || fail "can't find the public key in Update.cpp"
    printf '%s' "$key"
}

# 64 hex characters as a DER number: no leading zeros, but a 00 if it would look negative
der_number() {
    local n="$1"
    while [ ${#n} -gt 2 ] && [ "${n:0:2}" = 00 ]; do n="${n:2}"; done
    if [[ "$n" == [89a-f]* ]]; then n="00$n"; fi
    printf '02%02x%s' $((${#n} / 2)) "$n"
}

# Is <update.signed> right for <package> and <version>, with <public key>? As the app checks it.
verify_update() {
    local signed="$1" package="$2" version="$3" public="$4" work signature expected numbers
    work="$(mktemp -d "$tmp/verify.XXXXXX")"
    signature="$(head -n 1 "$signed")"
    [[ "$signature" =~ ^[0-9a-f]{128}$ ]] || fail "update.signed has no signature"
    expected="$(printf '{"version":"%s","size":%s,"sha256":"%s"}' "$version" \
        "$(wc -c < "$package" | tr -d ' ')" "$(shasum -a 256 < "$package" | cut -d ' ' -f 1)")"
    printf '%s\n%s' "$signature" "$expected" > "$work/expected"
    cmp -s "$work/expected" "$signed" || fail "update.signed doesn't describe this package and version"

    printf '%s' "$expected" > "$work/body"
    numbers="$(der_number "${signature:0:64}")$(der_number "${signature:64}")"
    printf '30%02x%s' $((${#numbers} / 2)) "$numbers" | xxd -r -p > "$work/signature"
    {
        echo "-----BEGIN PUBLIC KEY-----"
        # What comes before X and Y in every uncompressed P-256 key
        printf '3059301306072a8648ce3d020106082a8648ce3d03010703420004%s' "$public" | xxd -r -p | "$openssl" base64
        echo "-----END PUBLIC KEY-----"
    } > "$work/public.pem"
    "$openssl" dgst -sha256 -verify "$work/public.pem" -signature "$work/signature" "$work/body" > /dev/null 2>&1 ||
        fail "the signature of update.signed is wrong"
}

# --- Package

# The Sim PC checks this too. The package is public, so a key or settings in it would be as well.
repo_files="installer/setup.ps1 installer/setup.cmd installer/uninstall.ps1 installer/README.txt xr_layer/install-vr-layer.ps1
    xr_layer/uninstall-vr-layer.ps1 xr_layer/XR_APILAYER_slideguide_overlay.json webview2/WebView2Loader.dll"    # packaged as they are
check_package() {
    local package="$1" version="$2" found known packaged f
    if ! found="$(tar -tf "$package" 2> /dev/null)"; then
        echo "Note: tar can't list the package here, so only the Sim PC checked what is in it."
        return
    fi
    known="$(awk '/^\$Files +=/ { on = 1 } on { print; if (!/, *$/) exit }' installer/setup.ps1 | grep -o "'[^']*'" | tr -d "'")"
    known="$(printf '%s\n' "$known" setup.ps1 setup.cmd version.txt | LC_ALL=C sort)"
    found="$(printf '%s\n' "$found" | LC_ALL=C sort)"
    [ "$found" = "$known" ] || fail "the package has other files than it should: $(diff <(echo "$known") <(echo "$found") | sed -n 's/^</missing/p; s/^>/extra/p' | tr '\n' ' ')"
    packaged="$(tar -xOf "$package" version.txt | tr -d '\r\n')" || fail "can't read version.txt in the package"
    [ "$packaged" = "$version" ] || fail "the package has version $packaged, not $version"

    # Another session can sync other sources to the same folder on the Sim PC in between
    for f in $repo_files; do
        cmp -s <(LC_ALL=C tr -d '\r' < "$f") <(tar -xOf "$package" "${f##*/}" | LC_ALL=C tr -d '\r') ||
            fail "${f##*/} in the package isn't the one in this commit; did another run use the Sim PC?"
    done
}

# --- The release

check_tree() {
    local changes
    [ "$(git symbolic-ref --short -q HEAD)" = main ] || fail "not on main"
    changes="$(git status --porcelain --untracked-files=all)" || fail "git status failed"
    [ -z "$changes" ] || fail "there are changed or new files; commit or remove them first"
}

release() {
    local commit key mode app_key own_key version releases tag draft latest answer remove
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT

    github auth status --active --hostname github.com > /dev/null 2>&1 || fail "gh isn't logged in; run: gh auth login"
    check_tree
    git fetch --quiet origin || fail "can't fetch from origin"
    commit="$(git rev-parse HEAD)"
    [ "$commit" = "$(git rev-parse refs/remotes/origin/main)" ] || fail "main isn't the same as origin/main; push or pull first"

    key="${SLIDE_GUIDE_UPDATE_KEY:-$HOME/.config/slide-guide/update-key.pem}"
    [ -f "$key" ] && [ -r "$key" ] || fail "no signing key at $key"
    mode="$(/usr/bin/stat -L -f %Lp "$key")"
    if [ $((8#$mode & 8#077)) -ne 0 ]; then echo "Warning: others can read the signing key; run: chmod 600 $key" >&2; fi
    app_key="$(app_public_key)"
    [[ "$app_key" =~ [^0] ]] || fail "Update.cpp still has the placeholder instead of the public key"
    own_key="$(installer/sign-update.sh --public-key "$key")" || fail "can't use the signing key"
    [ "$own_key" = "$app_key" ] || fail "the signing key doesn't belong to the public key in Update.cpp, so no app would accept the update"

    version="$(next_version)"
    remove="gh release delete v$version --yes --repo $repo"
    releases="$(github release list --repo "$repo" --limit 1000 --json tagName,isDraft,isLatest \
        --jq '.[] | "\(.tagName) \(.isDraft) \(.isLatest)"')" || fail "can't list the releases"
    while read -r tag draft latest; do
        if [ "$tag" = "v$version" ] && [ "$draft" = true ]; then fail "there is a draft of $version already; delete it with: $remove"; fi
        [ "$latest" = true ] || continue
        is_version "${tag#v}" || fail "the latest release, $tag, isn't a version"
        is_higher "$version" "${tag#v}" || fail "$version isn't higher than the latest release, $tag; is the clock right?"
    done <<< "$releases"

    echo "Version $version from $(git log -1 --format='%h %s')"
    echo "The Sim PC builds it and runs the unit and installer tests, but not the smoke tests."
    echo "Run those first: tests/sim-pc.sh smoke window, status, settings, update, updateinstall and what you changed."
    printf 'Publish it to everyone? [y/N] '
    read -r answer || answer=
    [ "$answer" = y ] || fail "stopped; nothing was published"

    build_package "$version" || fail "the Sim PC couldn't build or test the package; nothing was published"
    # That took minutes, and it built the files, not the commit
    check_tree
    [ "$(git rev-parse HEAD)" = "$commit" ] || fail "main changed during the build; nothing was published"

    # A copy, so that nothing can replace it between these steps
    cp "x64/$package_name" "$tmp/$package_name"
    check_package "$tmp/$package_name" "$version"
    installer/sign-update.sh "$key" "$tmp/$package_name" "$version" > "$tmp/update.signed" || fail "can't sign the package"
    verify_update "$tmp/update.signed" "$tmp/$package_name" "$version" "$app_key"

    # Apps don't see a draft, so they never find a release without its files
    github release create "v$version" --repo "$repo" --draft --target "$commit" --title "$version" \
        --notes "To install, download and run $package_name. Installed apps offer this update by themselves." \
        "$tmp/$package_name" "$tmp/update.signed" ||
        fail "the upload failed. It may have left a draft, which apps don't see; delete it with: $remove"
    github release edit "v$version" --repo "$repo" --draft=false --latest ||
        fail "publishing failed. If gh release list --repo $repo still shows a draft, delete it with: $remove"
    echo "Published $version: https://$repo/releases/tag/v$version"
}

# --- Self-test

# A repository in $1/work on main, with its origin beside it, and the public key $2 in Update.cpp
test_repository() {
    local f
    git init -q --bare "$1/origin"
    git init -q "$1/work"
    cd "$1/work"
    git symbolic-ref HEAD refs/heads/main
    mkdir installer xr_layer webview2
    for f in $repo_files installer/sign-update.sh; do cp "$root/$f" "$f"; done
    printf 'x64/\n' > .gitignore
    awk -v key="$2" '/UPDATE_PUBLIC_KEY =/ {
            print "const char* const UPDATE_PUBLIC_KEY =\n    \"" substr(key, 1, 64) "\"\n    \"" substr(key, 65) "\";"; skip = 1 }
        !skip { print }
        /;/ { skip = 0 }' "$root/Update.cpp" > Update.cpp
    git add .
    git commit -q -m "first"
    git remote add origin "$1/origin"
    git push -q origin main
}

# test_package <version> [another file]: puts a package in x64/. Like the real one, tar can list it.
test_package() {
    local files="$PWD/x64/files" f
    mkdir -p "$files"
    for f in slide-guide-overlays.exe slide-guide-xr-layer.dll ${2:+"$2"}; do echo "$f" > "$files/$f"; done
    for f in $repo_files; do cp "$f" "$files/"; done
    awk '{ sub(/\r$/, ""); printf "%s\r\n", $0 }' installer/setup.cmd > "$files/setup.cmd"  # as build-installer.ps1 does
    printf '%s\r\n' "$1" > "$files/version.txt"
    pack_files
}

pack_files() { (cd x64/files && tar -cf "../$package_name" -- *); }

# expect <what> <exit code> <text in the output> [commands before the release, in the repository]
# A refusal must not have created a release, unless the text says that a draft may be left.
expect() {
    local what="$1" want="$2" text="$3" prepare="${4:-}" dir out status problem=
    dir="$(mktemp -d "$tests/case.XXXXXX")"
    set +e  # not "if" or "||", which would switch off set -e inside
    out="$(
        exec 2>&1
        set -e
        calls="$dir/calls" releases_now='' create_status=0 edit_status=0 answer=y
        test_repository "$dir" "$test_public"
        eval "$prepare"
        release <<< "$answer"
    )"
    status=$?
    set -e
    [ "$status" -eq "$want" ] || problem="exit code $status, not $want"
    [[ "$out" == *"$text"* ]] || problem="${problem:+$problem; }no \"$text\""
    if [ "$want" -ne 0 ] && [[ "$text" != *draft,* ]] && grep -q '^release [ce]' "$dir/calls" 2> /dev/null; then problem="${problem:+$problem; }it called gh to publish"; fi
    if [ "$want" -eq 0 ]; then
        # Created as a draft of the commit with both files, and published last
        [[ "$(grep '^release create' "$dir/calls")" == *" --draft --target $(git -C "$dir/work" rev-parse HEAD) "*"/$package_name "*/update.signed ]] || problem="${problem:+$problem; }wrong draft"
        [[ "$(tail -n 1 "$dir/calls")" == "release edit v"*" --draft=false --latest" ]] || problem="${problem:+$problem; }not published last"
    fi
    if [ -z "$problem" ]; then echo "ok: $what"; return; fi
    echo "FAILED: $what: $problem"
    printf '%s\n' "$out" | sed 's/^/    /'
    failures=$((failures + 1))
}

# check <what> <expected> <found>
check() {
    if [ "$2" = "$3" ]; then echo "ok: $1"; return; fi
    echo "FAILED: $1: '$3', not '$2'"
    failures=$((failures + 1))
}

# These run in a subshell, because the functions they call exit on failure
outcome() { if ("$@") > /dev/null 2>&1; then echo yes; else echo no; fi; }

# shellcheck disable=SC2016  # expect runs the text in single quotes later
self_test() {
    local root="$PWD" failures=0 f test_key other_key test_public zeros
    # shellcheck disable=SC2086
    unset SLIDE_GUIDE_UPDATE_KEY ${!GIT_@}
    export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
    export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.com GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.com
    tests="$(mktemp -d)"
    trap 'rm -rf "$tests"' EXIT
    tmp="$tests"

    # From here on, nothing reaches GitHub or the Sim PC
    github() {
        echo "$*" >> "$calls"
        case "$1 $2" in
            "auth status") return 0 ;;
            "release list") printf '%s\n' "$releases_now" ;;
            "release create") return "$create_status" ;;
            "release edit") return "$edit_status" ;;
            *) echo "unexpected: gh $*"; return 1 ;;
        esac
    }
    build_package() { test_package "$1"; }
    today() { echo 2026.12.9; }

    # The home folder is a temporary one, with a new key in the usual place
    export HOME="$tests/home"
    test_key="$HOME/.config/slide-guide/update-key.pem" other_key="$tests/other.pem"
    mkdir -p "${test_key%/*}"
    (umask 077; for f in "$test_key" "$other_key"; do "$openssl" ecparam -name prime256v1 -genkey -noout -out "$f"; done)
    test_public="$(installer/sign-update.sh --public-key "$test_key")"
    zeros="$(printf '%0128d' 0)"

    check "the public key in Update.cpp is found" 128 "$(app_public_key | wc -c | tr -d ' ')"
    check "a later day is higher" yes "$(outcome is_higher 2026.12.10 2026.12.9.5)"
    check "a second release on a day is higher" yes "$(outcome is_higher 2026.12.9.1 2026.12.9)"
    check "10 is higher than 9" yes "$(outcome is_higher 2026.12.9.10 2026.12.9.9)"
    check "the same version isn't higher" no "$(outcome is_higher 2026.12.9 2026.12.9)"
    check "an earlier year isn't higher" no "$(outcome is_higher 2025.12.31.9 2026.1.1)"
    check "a DER number without leading zeros" 02017f "$(der_number "${zeros:0:62}7f")"
    check "a DER number that would look negative" 02020080 "$(der_number "${zeros:0:62}80")"

    echo "a package" > "$tests/package"
    echo "b package" > "$tests/changed"
    installer/sign-update.sh "$test_key" "$tests/package" 2026.12.9 > "$tests/signed"
    installer/sign-update.sh "$other_key" "$tests/package" 2026.12.9 > "$tests/other.signed"
    check "a signature verifies" yes "$(outcome verify_update "$tests/signed" "$tests/package" 2026.12.9 "$test_public")"
    check "not with another key" no "$(outcome verify_update "$tests/other.signed" "$tests/package" 2026.12.9 "$test_public")"
    check "not for another package" no "$(outcome verify_update "$tests/signed" "$tests/changed" 2026.12.9 "$test_public")"
    check "not for another version" no "$(outcome verify_update "$tests/signed" "$tests/package" 2026.12.9.1 "$test_public")"

    expect "first release of the day" 0 "Published 2026.12.9:"
    expect "second release of the day" 0 "Published 2026.12.9.1:" 'git push -q origin HEAD:refs/tags/v2026.12.9; releases_now="v2026.12.9 false true"'
    expect "eleventh release of the day" 0 "Published 2026.12.9.10:" \
        'for n in "" .1 .2 .3 .4 .5 .6 .7 .8 .9; do git push -q origin HEAD:refs/tags/v2026.12.9$n; done; releases_now="v2026.12.9.9 false true"'
    expect "a tag that is only here doesn't count" 0 "Published 2026.12.9:" 'git tag v2026.12.9'
    expect "a key in another place" 0 "Published" 'export SLIDE_GUIDE_UPDATE_KEY="$dir/key" HOME="$dir"; cp -p "$test_key" "$dir/key"'
    expect "others can read the key" 0 "Warning: others can read" 'export SLIDE_GUIDE_UPDATE_KEY="$dir/key"; cp "$test_key" "$dir/key"; chmod 644 "$dir/key"'
    expect "tar can't list the package" 0 "only the Sim PC checked" 'build_package() { mkdir -p x64; echo MZ > "x64/$package_name"; }'

    expect "not logged in" 1 "gh isn't logged in" 'github() { return 1; }'
    expect "a changed file" 1 "changed or new files" 'echo x >> Update.cpp'
    expect "a staged file" 1 "changed or new files" 'echo x >> Update.cpp; git add .'
    expect "a new file" 1 "changed or new files" 'echo x > new'
    expect "another branch" 1 "not on main" 'git checkout -q -b other'
    expect "no branch" 1 "not on main" 'git checkout -q --detach'
    expect "a commit that isn't pushed" 1 "push or pull first" 'git commit -q --allow-empty -m second'
    expect "a commit that isn't pulled" 1 "push or pull first" 'git commit -q --allow-empty -m second; git push -q origin main; git reset -q --hard HEAD^; git update-ref refs/remotes/origin/main HEAD'
    expect "origin can't be reached" 1 "can't fetch" 'mv "$dir/origin" "$dir/gone"'
    expect "no key" 1 "no signing key" 'export HOME="$dir"'
    expect "not a key" 1 "can't use the signing key" 'export SLIDE_GUIDE_UPDATE_KEY="$PWD/Update.cpp"'
    expect "another key" 1 "doesn't belong to the public key" 'export SLIDE_GUIDE_UPDATE_KEY="$other_key"'
    test_public="$zeros" expect "the placeholder key" 1 "still has the placeholder"
    expect "a higher release exists" 1 "isn't higher than the latest release" 'releases_now="v2026.12.10 false true"'
    expect "the latest release isn't a version" 1 "isn't a version" 'releases_now="nightly false true"'
    expect "a draft is left" 1 "there is a draft of 2026.12.9 already" 'releases_now="v2026.12.9 true false"'
    expect "releases can't be listed" 1 "can't list the releases" 'github() { [ "$1" = auth ]; }'
    expect "the answer is no" 1 "stopped; nothing" 'answer=n'
    expect "no answer" 1 "stopped; nothing" 'answer='
    for step in build "unit test" "Defender scan"; do
        expect "a failing $step" 1 "couldn't build or test" "build_package() { test_package \"\$1\"; echo 'FAIL: $step'; return 1; }"
    done
    expect "a file changed during the build" 1 "changed or new files" 'build_package() { test_package "$1"; echo x >> Update.cpp; }'
    expect "a commit during the build" 1 "main changed during the build" 'build_package() { test_package "$1"; git commit -q --allow-empty -m second; }'
    expect "a team key in the package" 1 "extra team_key.txt" 'build_package() { test_package "$1" team_key.txt; }'
    expect "settings in the package" 1 "extra config.json" 'build_package() { test_package "$1" config.json; }'
    expect "a file is missing in the package" 1 "missing README.txt" \
        'build_package() { test_package "$1"; rm x64/files/README.txt; pack_files; }'
    for f in setup.ps1 WebView2Loader.dll; do
        expect "another $f in the package" 1 "$f in the package isn't the one in this commit" \
            "build_package() { test_package \"\$1\"; echo x >> x64/files/$f; pack_files; }"
    done
    expect "a dev build in the package" 1 "the package has version dev" 'build_package() { test_package dev; }'
    expect "the upload fails" 1 "draft, which apps don't see; delete it with: gh release delete v2026.12.9 --yes" 'create_status=1'
    expect "publishing fails" 1 "draft, delete it with: gh release delete v2026.12.9 --yes" 'edit_status=1'

    [ "$failures" -eq 0 ] || fail "$failures self-tests failed"
    echo "PASS: self-test"
}

case "${1:-}" in
    "") [ $# -eq 0 ] || usage ;;
    --self-test) [ $# -eq 1 ] || usage ;;
    *) usage ;;
esac
case "${SLIDE_GUIDE_UPDATE_KEY:-/}" in
    /*) ;;
    *) SLIDE_GUIDE_UPDATE_KEY="$PWD/$SLIDE_GUIDE_UPDATE_KEY" ;;
esac
cd "$(dirname "$0")/.."
if [ $# -eq 1 ]; then self_test; else release; fi
