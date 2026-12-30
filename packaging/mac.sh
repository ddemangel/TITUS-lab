#!/bin/sh
# Local package, no publication and no signer credentials.
set -eu
arch=$(uname -m)
dist=platforms/macos-$arch
test "$("$dist/bin/titus" --version)" = "TITUS 0.15.0"
if test "$arch" = arm64; then codesign --verify --strict "$dist/bin/titus"; fi
mkdir -p "$dist/share/doc/titus"
cp LICENSE "$dist/share/doc/titus"
cp -R licenses "$dist/share/doc/titus/"
pkgbuild --root "$dist" --identifier com.github.ddemangel.titus \
    --install-location /usr/local/opt/titus --version 0.15.0 \
    TITUS-0.15.0-macos-$arch.pkg
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
pkgutil --expand-full TITUS-0.15.0-macos-$arch.pkg "$tmp/expanded"
test "$("$tmp/expanded/Payload/bin/titus" --version)" = 'TITUS 0.15.0'
"$tmp/expanded/Payload/bin/titus" demo stock > "$tmp/demo"
cmp selfhost/tests/expected/app-stock.txt "$tmp/demo"
