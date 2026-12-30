#!/bin/sh
# Private package, no publication and no signer credentials.
set -eu
dist=platforms/macos-arm64
test "$("$dist/bin/titus" --version)" = "TITUS 0.13.1-dev"
codesign --verify --strict "$dist/bin/titus"
mkdir -p "$dist/share/doc/titus-lab"
cp LICENSE "$dist/share/doc/titus-lab"
cp -R licenses "$dist/share/doc/titus-lab/"
pkgbuild --root "$dist" --identifier com.github.ddemangel.titus.lab \
    --install-location /usr/local/opt/titus-lab --version 0.13.1 \
    TITUS-0.13.1-dev-macos-arm64.pkg
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
pkgutil --expand-full TITUS-0.13.1-dev-macos-arm64.pkg "$tmp/expanded"
test "$("$tmp/expanded/Payload/bin/titus" --version)" = 'TITUS 0.13.1-dev'
"$tmp/expanded/Payload/bin/titus" demo stock > "$tmp/demo"
cmp selfhost/tests/expected/app-stock.txt "$tmp/demo"
