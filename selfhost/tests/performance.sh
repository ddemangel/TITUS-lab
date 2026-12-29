#!/bin/sh
set -eu
t=${TITUS_TEST_CLI:-"$PWD/selfhost/build/bin/titus"}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for kind in products columns receipts;do
    src=selfhost/tests/$kind.titus
    want=selfhost/tests/expected/$kind.txt
    PATH=/no-tools "$t" run "$src" >"$d/vm"
    cmp "$d/vm" "$want"
    PATH=/no-tools "$t" build "$src" -o "$d/native-$kind"
    "$t" build "$src" --target c11 -o "$d/c-$kind"
    for bin in "$d/native-$kind" "$d/c-$kind"; do
        PATH=/no-tools "$bin" >"$d/actual"
        cmp "$want" "$d/actual"
    done
done
"$t" emit selfhost/tests/columns.titus >"$d/columns.c"
test "$(grep -c 'rt_columns(' "$d/columns.c")" -eq 2
test "$(grep -c 'rt_rows(' "$d/columns.c")" -eq 1
"$t" emit selfhost/tests/products.titus >"$d/products.c"
grep -q 'r_zSafePrefixDot(' "$d/products.c"
for s in 'print dot([1],["a"])' 'print dot([1])' 'print column([2], "units")'; do
    echo "$s" >"$d/wrong.titus"
    if "$t" check "$d/wrong.titus" >"$d/log" 2>&1;then exit 1;fi
done
cat > "$d/shadow.titus" <<'END'
function dot(a,b)
  return a + b
function column(x,y)
  return x - y
print dot(10,4)
print column(10,4)
END
"$t" run "$d/shadow.titus" >"$d/out"
printf '14\n6\n'|cmp - "$d/out"
cat >"$d/short.titus" <<'END'
x = [1, 2]
y = [5]
s = 0
for each i in range(0,len(x))
  s = s + x[i] * y[i]
print s
END
"$t" build "$d/short.titus" -o "$d/short"
if "$d/short" >"$d/out" 2>"$d/error";then exit 1;fi
grep -q 'line 5: index out of range' "$d/error"
sed 's/x = \[1, 2\]/x = [9223372036854775807, 2]/' "$d/short.titus" >"$d/prior.titus"
"$t" build "$d/prior.titus" -o "$d/prior"
if "$d/prior" >"$d/out" 2>"$d/error";then exit 1;fi
grep -q 'line 5: number too large' "$d/error"
echo "Dot, snapshots, query layouts, overflow order, duplicates and rollback passed"
sh selfhost/tests/parallel-shop.sh
