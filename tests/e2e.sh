#!/usr/bin/env bash
set -u

compiler="$1"
examples="$2"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

fail=0

for src in "$examples"/*.HC; do
    [ -e "$src" ] || continue
    name="$(basename "$src" .HC)"
    expected="$examples/expected/$name.out"
    [ -f "$expected" ] || continue

    if ! "$compiler" "$src" -o "$tmp/$name"; then
        echo "compile failed: $name"
        fail=1
        continue
    fi

    "$tmp/$name" > "$tmp/$name.actual" 2>&1

    if diff -u "$expected" "$tmp/$name.actual"; then
        echo "ok: $name"
    else
        echo "output mismatch: $name"
        fail=1
    fi
done

if "$compiler" "$examples/bad/undefined.HC" -o "$tmp/bad" >/dev/null 2>&1; then
    echo "expected compilation failure for bad/undefined.HC"
    fail=1
else
    echo "ok: bad/undefined rejected"
fi

exit "$fail"
