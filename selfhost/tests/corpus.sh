#!/bin/sh
# Run from the repository root. Read only the checked-in source files.
set -eu
t=${TITUS_TEST_CLI:-"$PWD/selfhost/build/bin/titus"}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
printf 'source\tstatus\tdiagnostic\n'
find examples titus/apps playground/studio -type f -name '*.titus' | LC_ALL=C sort | while read -r path; do
    if "$t" check "$path" --json >"$temp/ok" 2>"$temp/error";then
        printf '%s\taccepted\t%s\n' "$path" "$(cat "$temp/ok")"
    else
        printf '%s\toutside\t%s\n' "$path" "$(cat "$temp/error")"
    fi
done
