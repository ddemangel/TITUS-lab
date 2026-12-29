#!/bin/sh
set -eu
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
curl -fsSL --retry 2 https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip -o "$temp/sql.zip"
test "$(openssl dgst -sha3-256 -r "$temp/sql.zip" | cut -d' ' -f1)" = d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
unzip -p "$temp/sql.zip" sqlite-amalgamation-3550000/sqlite3.c > "$temp/sqlite3.c"
test "$(openssl dgst -sha3-256 -r "$temp/sqlite3.c" | cut -d' ' -f1)" = 0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156
cp "$temp/sqlite3.c" vendor/sqlite3.c
