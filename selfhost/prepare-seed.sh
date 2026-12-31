#!/bin/sh
# Run in selfhost. Never replace a good build input with an unverified one.
set -eu
export LC_ALL=C
mkdir -p build
tmp=$(mktemp -d build/seed.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
if test -f seed.c.in; then
    version=$(sed -n 's/^  "version": "\([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\)",$/\1/p' spec.json)
    test -n "$version" || { echo "Missing TITUS release version in spec.json" >&2; exit 1; }
    sed "s/@TITUS_VERSION@/$version/g" seed.c.in > "$tmp/seed.c"
elif test -f seed.c; then
    # Release archives and isolated rebuilds already carry the expanded seed.
    cp seed.c "$tmp/seed.c"
else
    "${1:?A previous TITUS compiler is required without a seed}" self build/compiler.titus -o "$tmp/seed.c"
fi
(
    cd "$tmp"
    if command -v sha256sum >/dev/null; then
        sha256sum -c ../../seed.sha256
    else
        shasum -a 256 -c ../../seed.sha256
    fi
)
mv "$tmp/seed.c" build/seed.c
