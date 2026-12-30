#!/bin/sh
# Private Linux measurements from the TITUS project root. Independent of compiler sources.
set -eu
src=${COMPARE_DIR:-comparison}
out=${RESULTS_DIR:-results}
t=${TITUS_TEST_CLI:-"$PWD/bin/titus"}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
mkdir -p "$out"
out=$(cd "$out" && pwd)
cc -O2 -Wall -Wextra -Werror -std=c11 bench/measure.c -o "$temp/measure"
py=$(command -v python3)
"$py" -c 'import math; assert hasattr(math, "sumprod")'
"$py" --version
"$t" --version
if [ "${ONLY_PYTHON:-0}" != 1 ];then
    rustc --version --verbose
    for checks in on off;do
        rustc --edition 2021 -C opt-level=3 -C target-cpu=native -C overflow-checks=$checks "$src/numeric.rs" -o "$temp/Rust_$checks"
    done
fi
for name in numeric wide dot sum orders;do
    source=bench/$name.titus
    if [ "$name" = numeric ];then source=selfhost/tests/numeric.titus;fi
    "$t" build "$source" -o "$temp/TITUS-$name"
    pyfile=$src/numeric.py
    if [ "$name" = orders ];then pyfile=$src/cases/orders.py;fi
    { printf '#!%s\n' "$py";cat "$pyfile"; } >"$temp/Python-$name"
    chmod +x "$temp/Python-$name"
    set -- TITUS Python
    if [ "${ONLY_PYTHON:-0}" != 1 ];then
        if [ "$name" = orders ]; then
            cargo build --release --locked --manifest-path "$src/Cargo.toml" --bin orders
            cp "$src/target/release/orders" "$temp/Rust-orders"
            set -- "$@" Rust
        else
            for token in Rust_on Rust_off;do cp "$temp/$token" "$temp/$token-$name";done
            set -- "$@" Rust_on Rust_off
        fi
    fi
    (cd "$temp" && TITUS_BENCH_SEED=1212 TITUS_BENCH_CASE=$name ./measure "$@" > "$out/$name.tsv")
    cat "$out/$name.tsv"
done
