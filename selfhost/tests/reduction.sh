#!/bin/sh
# From the project root, after building the development compiler.
set -eu
t=${TITUS_TEST_CLI:-"$PWD/selfhost/build/bin/titus"}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
for kind in reduction numeric; do
    src="selfhost/tests/$kind.titus"
    expected="selfhost/tests/expected/$kind.txt"
    PATH=/no-tools "$t" run "$src" >"$temp/vm"
    cmp "$expected" "$temp/vm"
    PATH=/no-tools "$t" build "$src" -o "$temp/$kind"
    "$t" build "$src" --target c11 -o "$temp/$kind-c"
    for bin in "$temp/$kind" "$temp/$kind-c"; do
        PATH=/no-tools "$bin" >"$temp/direct"
        cmp "$expected" "$temp/direct"
    done
done
"$t" emit selfhost/tests/numeric.titus > "$temp/numeric.c"
grep -q 'r_zSafeSquares(' "$temp/numeric.c"
printf 'print sum_squares(["text"])\n' > "$temp/wrong.titus"
if "$t" check "$temp/wrong.titus" >"$temp/out" 2>"$temp/err"; then exit 1; fi
printf 'function sum_squares(x)\n  return x + 1\nprint sum_squares(5)\n' > "$temp/name.titus"
"$t" run "$temp/name.titus" | grep -Fxq 6
printf 'xs = [9223372036854775807, 1, -1]\ntotal = 0\nfor each v in xs\n  total = total + v\nprint total\n' >"$temp/overflow.titus"
"$t" build "$temp/overflow.titus" -o "$temp/overflow"
if "$temp/overflow" >"$temp/out" 2>"$temp/err"; then exit 1; fi
grep -Fq 'line 4: number too large' "$temp/err"
test ! -s "$temp/out"
echo 'VM, direct and C11 agree. Invalid types, shadowing and overflow checks passed.'
