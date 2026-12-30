#!/bin/sh
# Native builds only. Run at the repository root, from a clean checkout.
set -eu
dest="$PWD/platforms"
cd selfhost
if command -v sha256sum >/dev/null; then sha256sum -c seed.sha256; else shasum -a 256 -c seed.sha256; fi
mkdir -p build
flags="-std=c11 -O2 -DTITUS_DESKTOP -I../titus/native -Iruntime"
ext=""
case "$(uname -s)/$(uname -m)" in
  Darwin/arm64|Darwin/x86_64)
    platform=macos-$(uname -m)
    cc=cc
    ssl=$(brew --prefix openssl@3)
    flags="$flags -I$ssl/include"
    strip_flag="-Wl,-dead_strip"
    set -- "$ssl/lib/libssl.a" "$ssl/lib/libcrypto.a" -lsqlite3 -lz -pthread -framework Security -framework CoreFoundation
    "$ssl/bin/openssl" version ;;
  MINGW*/x86_64|MSYS*/x86_64|UCRT*/x86_64)
    cc=gcc
    platform=windows-x86_64
    ext=.exe
    flags="$flags -D_WIN32_WINNT=0x0601 -DWIN32_LEAN_AND_MEAN -ffunction-sections -fdata-sections"
    strip_flag="-Wl,--gc-sections"
    set -- "$dest/$platform/lib/titus/windows.o" -static -s -Wl,--stack,16777216 -lsqlite3 -lssl -lcrypto -lz -lwinpthread -lws2_32 -lcrypt32 -lbcrypt -ladvapi32 -luser32 -lgdi32
    pacman -Q mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-zlib ;;
  *) echo "Use a native desktop runner" >&2; exit 1 ;;
esac
out="$dest/$platform"
kit="$out/lib/titus"
mkdir -p "$kit" "$out/bin"
if test -n "$ext"; then
    "$cc" $flags -c runtime/windows.c -o "$kit/windows.o"
fi
"$cc" $flags -c runtime/rt.c -o "$kit/rt.o"
"$cc" -std=c11 -O2 runtime/mkkit.c -o "build/mkkit$ext"
"$cc" $flags runtime/image.c "$kit/rt.o" "$@" -o "build/host$ext"
"build/mkkit$ext" "build/host$ext" "$kit/$platform.kit"
"$cc" -std=c11 -DTITUS_SMALL -O2 runtime/mkkit.c -o "build/mkkit-small$ext"
"$cc" $flags "$strip_flag" -DTITUS_SMALL runtime/image.c "$kit/rt.o" "$@" -o "build/small$ext"
"build/mkkit-small$ext" "build/small$ext" "$kit/$platform-small.kit"
ls -l "$kit"/*.kit
"$cc" $flags seed.c "$kit/rt.o" "$@" -o "$out/bin/titus$ext"
cp runtime/rt.h "$kit/"
cp ../titus/apps/stock/main.titus "$kit/demo.titus"
sh tests/assets.sh "$kit"
if test -n "$ext"; then
    # The COFF linker preserves many unreferenced archive members when it
    # sees the full runtime object. LTO can remove unused calls before the
    # library scan. Only the prelinked small image needs whole-program scope.
    if test "${TITUS_COMPARE_KITS:-0}" = 1; then
        mkdir -p build/reference
        cp -R "$out"/bin "$out"/lib build/reference/
    fi
    "$cc" $flags -DTITUS_SMALL -O3 -flto -fwhole-program "$strip_flag" \
        runtime/image.c runtime/rt.c "$@" -o "build/lean$ext"
    "build/mkkit-small$ext" "build/lean$ext" "build/lean.kit"
    if test "$(wc -c <build/lean.kit)" -lt "$(wc -c <"$kit/$platform-small.kit")"; then
        cp build/lean.kit "$kit/$platform-small.kit"
    fi
    ls -l build/lean.kit "$kit/$platform-small.kit"
    objdump -p "$out/bin/titus$ext" | grep 'DLL Name' >build/imports
    cat build/imports
    mkdir -p "$out/notices"
    for package in openssl sqlite3 zlib winpthreads libwinpthread gcc-libs;do
        dir="/ucrt64/share/licenses/$package"
        if test -d "$dir";then cp -R "$dir" "$out/notices/";fi
    done
    if grep -Ei 'sqlite|libssl|crypto-|zlib|winpthread|libgcc' build/imports; then exit 1;fi
else
    otool -L "$out/bin/titus"
    if otool -L "$out/bin/titus" | grep -q homebrew;then exit 1;fi
fi
"$out/bin/titus$ext" --version
