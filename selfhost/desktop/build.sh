#!/bin/sh
# Cross-build a reduced desktop distribution. Intended for a Linux build host.
# Run from selfhost with Zig 0.17.1 and a C compiler for the packer.
set -eu
ZIG=${ZIG:-zig}
CC=${CC:-cc}
out=${OUT:-build/desktop}
mkdir -p "$out/tools" "$out/includes"
cp "${ZLIB_INCLUDE:-/usr/include}/zconf.h" "${ZLIB_INCLUDE:-/usr/include}/zlib.h" "$out/includes/"
"$CC" -std=c11 -O2 runtime/mkkit.c -o "$out/tools/mkkit"
for target in macos-arm64 macos-x86_64 windows-x86_64; do
    dest=$out/$target
    mkdir -p "$dest/bin" "$dest/lib/titus"
    ext=''
    case "$target" in
      windows-x86_64)
        triple=x86_64-windows-gnu
        "$ZIG" dlltool -m i386:x86-64 -d desktop/winsqlite3.def -l "$out/tools/winsqlite3.lib"
        set -- "$out/tools/winsqlite3.lib" runtime/windows.c -lbcrypt
        ext=.exe
        ;;
      macos-arm64) triple=aarch64-macos; set -- -Ldesktop -lsqlite3 -lz ;;
      macos-x86_64) triple=x86_64-macos; set -- -Ldesktop -lsqlite3 -lz ;;
    esac
    cross(){
        "$ZIG" cc -target "$triple" -std=c11 -O2 -s -DTITUS_DESKTOP \
            -Iruntime -I../titus/native -I"$out/includes" "$@"
    }
    cross -c runtime/rt.c -o "$out/tools/$target.o"
    cross runtime/image.c "$out/tools/$target.o" "$@" -o "$out/tools/$target$ext"
    "$out/tools/mkkit" "$out/tools/$target$ext" "$dest/lib/titus/$target.kit"
    cross build/seed.c "$out/tools/$target.o" "$@" -o "$dest/bin/titus$ext"
    cp ../titus/apps/stock/main.titus "$dest/lib/titus/demo.titus"
    sh tests/assets.sh "$dest/lib/titus"
    echo "Built $target"
done
