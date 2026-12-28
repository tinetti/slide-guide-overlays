#!/usr/bin/env bash
# Writes the signed manifest of a release (update-msi.signed) to stdout. The app checks it with the public key in Update.cpp.
#   installer/sign-update.sh <key.pem> <package> <version>
#   installer/sign-update.sh --public-key <key.pem>      the key's public half: X then Y, 128 hex characters
# The key is an unencrypted ECDSA P-256 key. Only openssl reads it (OPENSSL overrides which one).
set -euo pipefail

usage() { echo "usage: installer/sign-update.sh <key.pem> <package> <version> | --public-key <key.pem>" >&2; exit 2; }
fail() { echo "sign-update: $1" >&2; exit 1; }
hex() { od -An -v -tx1 | tr -d ' \n'; }

openssl="${OPENSSL:-openssl}"

public_key() {
    local der
    der="$("$openssl" pkey -in "$1" -pubout -outform DER | hex)" || fail "can't read the key"
    # What comes before X and Y in every uncompressed P-256 key
    local prefix=3059301306072a8648ce3d020106082a8648ce3d03010703420004
    [[ "$der" == "$prefix"* && ${#der} -eq $((${#prefix} + 128)) ]] || fail "not an ECDSA P-256 key"
    printf '%s' "${der#"$prefix"}"
}

if [ "${1:-}" = --public-key ]; then
    [ $# -eq 2 ] || usage
    public="$(public_key "$2")"
    printf '%s\n' "$public"
    exit 0
fi

[ $# -eq 3 ] || usage
key="$1" package="$2" version="$3"
# Like parseVersion() in Update.cpp
[[ "$version" =~ ^[2-9][0-9]{3}\.([1-9]|1[0-2])\.([1-9]|[12][0-9]|3[01])(\.[1-9][0-9]{0,2})?$ ]] || fail "not a version: $version"
[ -f "$package" ] || fail "no such package: $package"
size="$(wc -c < "$package" | tr -d ' ')"
[ "$size" -ge 1 ] && [ "$size" -le 104857600 ] || fail "the package must have 1 byte to 100 MB, not $size bytes"
public_key "$key" > /dev/null

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
sha256="$("$openssl" dgst -sha256 -binary "$package" | hex)"
printf '{"version":"%s","size":%s,"sha256":"%s"}' "$version" "$size" "$sha256" > "$tmp/body"
"$openssl" dgst -sha256 -sign "$key" -out "$tmp/signature" "$tmp/body" || fail "can't sign with the key"

# DER holds r and s as numbers, so without leading zeros and maybe with a 00 in front. The app wants 64 characters each.
signature=
count=0
while read -r number; do
    while [ ${#number} -gt 64 ] && [ "${number:0:2}" = 00 ]; do number="${number:2}"; done
    while [ ${#number} -lt 64 ]; do number="0$number"; done
    [ ${#number} -eq 64 ] || fail "unexpected signature"
    signature="$signature$number"
    count=$((count + 1))
done < <("$openssl" asn1parse -inform DER -in "$tmp/signature" | sed -n 's/.*INTEGER *:\([0-9A-Fa-f]*\)$/\1/p' | tr 'A-F' 'a-f')
[ "$count" -eq 2 ] || fail "unexpected signature"

printf '%s\n' "$signature"
cat "$tmp/body"
