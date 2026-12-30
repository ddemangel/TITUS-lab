#!/bin/sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
compiler=$d/titus
san_cc() {
    "${CC:-cc}" -std=c11 -O0 -g -fno-omit-frame-pointer -fno-pie -no-pie \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        -Iruntime -I../titus/native "$@"
}
san_link() {
    san_cc "$1" "$d/rt.o" -l:libsqlite3.so.0 -lssl -lcrypto -lz -o "$2"
}
san_cc -c runtime/rt.c -o "$d/rt.o"
san_link build/seed.c "$compiler"
"$compiler" self build/compiler.titus -o "$d/seed.c"
cmp build/seed.c "$d/seed.c"
for file in tests/dynamic.titus tests/batch.titus tests/guard.titus tests/propagate.titus tests/values.titus tests/reduction.titus tests/products.titus tests/receipts.titus tests/columns.titus tests/negative-decimal.titus ../examples/*.titus ../examples/quickstart/*.titus ../titus/apps/*/main.titus; do
    case "$file" in
        */save.titus|*/load.titus) continue ;;
        ../titus/apps/*) case "$file" in
            */stock/*|*/orders/*|*/budget/*|*/outbox/*|*/agent/*|*/status/*) ;;
            *) continue ;;
        esac ;;
    esac
    "$compiler" run "$file" > "$d/expected"
    "$compiler" emit "$file" > "$d/check.c"
    san_link "$d/check.c" "$d/check"
    "$d/check" > "$d/out"
    cmp "$d/expected" "$d/out"
    echo "ASan + UBSan passed for $file"
done
for file in ../examples/quickstart/*.titus; do
    "$compiler" convert "$file" --to python > "$d/test.py"
    "$compiler" convert "$d/test.py" --to rust > "$d/test.rs"
    "$compiler" convert "$d/test.rs" --to titus > "$d/test.titus"
    cp "$d/test.rs" "$d/$(basename "$file" .titus).rs"
done
manifest=$PWD/tests/exports-rs.sha256
(cd "$d"; sha256sum --quiet -c "$manifest")
echo 'Instrumented bootstrap and five conversion cycles passed'
