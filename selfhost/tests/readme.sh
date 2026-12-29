#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
t=${TITUS_TEST_CLI:-"$PWD/bin/titus"}
awk -v d="$tmp" '
    /^\x60\x60\x60titus$/ { n++; emit=1; next }
    /^\x60\x60\x60$/ { emit=0; next }
    emit {print > (d "/" n ".titus")}
    END {if(n!=10)exit 1}
' README.md
printf '1300\n8\n' >"$tmp/1.txt"
printf '1480\n' >"$tmp/2.txt"
cp "$tmp/2.txt" "$tmp/3.txt"
cmp "$tmp/3.titus" examples/invoice.titus
printf '25\n' >"$tmp/4.txt"
cp "$tmp/4.txt" "$tmp/5.txt"
for i in 1 2 3 4 5; do
    cmp "$tmp/$i.titus" "$tmp/$((i+5)).titus"
    for j in "$i" "$((i+5))"; do
        PATH=/no-tools "$t" run "$tmp/$j.titus" >"$tmp/output"
        cmp "$tmp/$i.txt" "$tmp/output"
        PATH=/no-tools "$t" build "$tmp/$j.titus" -o "$tmp/$j.app"
        PATH=/no-tools "$tmp/$j.app" >"$tmp/output"
        cmp "$tmp/$i.txt" "$tmp/output"
    done
done
echo 'English and French README examples passed in the interpreter and as native executables'
