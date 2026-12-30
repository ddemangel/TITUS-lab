#!/bin/sh
set -eu
t=${TITUS_TEST_CLI:-"$PWD/bin/titus"}
"$t" --version
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for case_name in numeric wide orders find shop dot range columns frames sum; do
    src=bench/$case_name.titus
    if [ "$case_name" = numeric ];then src=selfhost/tests/numeric.titus;fi
    "$t" build "$src" -o "$d/$case_name"
    "$d/$case_name"
done
