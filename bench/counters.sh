#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
printf 'program\tallocations\tresizes\tprepare_v2\texec\tstep\n'
for example in shop columns range dot find; do
    "$1/bin/titus" emit "bench/$example.titus" >"$tmp/program.c"
    cc -O2 -std=c11 -I"$1/lib/titus" "$tmp/program.c" "$1/lib/titus/rt.o" bench/counters.c \
        -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=sqlite3_prepare_v2,--wrap=sqlite3_exec,--wrap=sqlite3_step \
        -l:libsqlite3.so.0 -lcrypto -lz -o "$tmp/measure"
    "$tmp/measure" > "$tmp/output" 2>"$tmp/counts"
    printf '%s\t' "$example"
    cat "$tmp/counts"
done
