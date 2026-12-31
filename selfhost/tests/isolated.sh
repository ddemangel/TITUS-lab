#!/bin/sh
# Linux. Allow only the system toolchain, utilities and OpenSSL's CLI.
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
tools="$d/tools"
base="$d/test"
mkdir -p "$tools" "$base/selfhost" "$base/titus/core" "$base/titus/native" "$base/examples"
for name in cc as ld make uname sh mkdir cat cp rm mv cmp ln dirname basename chmod install \
    mktemp grep sed tr sha256sum touch openssl printf diff cut head tail wc env sort; do
    binary=$(command -v "$name")
    case "$binary" in
        /*) ln -s "$binary" "$tools/$name" ;;
    esac
done
cp -R src runtime tests Makefile prepare-seed.sh seed.sha256 spec.json "$base/selfhost/"
cp build/seed.c "$base/selfhost/seed.c"
cp ../titus/core/parse.titus "$base/titus/core/"
for name in runtime sql once range pack transport crypto keys; do
    cp "../titus/native/$name.c" "$base/titus/native/"
done
cp -R ../titus/apps "$base/titus/"
cp -R ../examples/*.titus ../examples/quickstart "$base/examples/"
env -i HOME="$d" PATH="$tools" LC_ALL=C /bin/sh -eu -c '
    cd "$1/selfhost"
    if command -v python || command -v python3 || command -v cargo || command -v rustc; then exit 1; fi
    make -s test
    make -s install PREFIX="$1/local"
    PATH=/no-tools "$1/local/bin/titus" demo > "$1/out"
    cmp "$1/out" ../examples/quickstart/04_orders_with_signature.txt
    PATH=/no-tools "$1/local/bin/titus" build ../examples/shop.titus -o "$1/shop"
    PATH=/no-tools "$1/shop" > "$1/result"
    cmp "$1/result" tests/expected/shop.txt
    echo "Isolated rebuild, installation and execution passed"
' sh "$base"
