#!/bin/sh
# Private Debian 13 / amd64 package. Does not publish to any repository.
set -eu
test "$(dpkg --print-architecture)" = amd64
test "$(bin/titus --version)" = "TITUS 0.13.0-dev"
out=${1:-selfhost/build/titus-lab_0.13.0~dev1_amd64.deb}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
base=$temp/pkg
mkdir -p "$base/DEBIAN" "$base/usr/bin" "$base/usr/lib/titus" "$base/usr/share/doc/titus-lab"
cp bin/titus "$base/usr/bin/titus"
cp -R lib/titus/. "$base/usr/lib/titus/"
cp LICENSE "$base/usr/share/doc/titus-lab/copyright"
cp -R licenses "$base/usr/share/doc/titus-lab/"
cat >"$base/DEBIAN/control" <<'END'
Package: titus-lab
Version: 0.13.0~dev1
Architecture: amd64
Maintainer: TITUS laboratory <titus@localhost.invalid>
Depends: libc6 (>= 2.41)
Suggests: gcc, libssl-dev (>= 3.5), libsqlite3-dev, zlib1g-dev
Conflicts: titus
Description: TITUS private native development kit
 Compiler, command-line tools, prelinked runtimes and bundled examples.
END
chmod -R u+rwX,go+rX "$base"
dpkg-deb --root-owner-group --build "$base" "$out"
dpkg-deb -x "$out" "$temp/check"
test "$("$temp/check/usr/bin/titus" --version)" = "TITUS 0.13.0-dev"
"$temp/check/usr/bin/titus" demo stock > "$temp/out"
cmp selfhost/tests/expected/app-stock.txt "$temp/out"
