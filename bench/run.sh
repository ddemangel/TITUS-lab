#!/bin/sh
# Run from the source root. Arguments are paths to native TITUS compilers.
set -eu
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    echo "Usage: sh bench/run.sh OLD_011 NEW_012 [SCALAR_012]" >&2
    exit 2
fi
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
build_suite() {
    label=$1
    compiler=$2
    "$compiler" --version >&2
    for case_name in numeric wide orders find shop dot range columns frames sum; do
        source=bench/$case_name.titus
        if [ "$case_name" = numeric ]; then source=selfhost/tests/numeric.titus; fi
        PATH=/no-tools "$compiler" build "$source" -o "$temp/$label-$case_name"
    done
}
build_suite old "$1"
build_suite new "$2"
if [ "$#" -ge 3 ]; then build_suite scalar "$3"; fi

"${CC:-cc}" -O2 -Wall -Wextra -Werror -std=c11 bench/measure.c -o "$temp/measure"
(cd "$temp"
    case $# in
        2) ./measure old new ;;
        3) ./measure old new scalar ;;

    esac
)
