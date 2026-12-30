#!/bin/sh
# Run from the extracted project root on macOS, or exercise the same workflow on Linux.
set -eu
case "$(uname -s)/$(uname -m)" in
  Darwin/arm64) platform=macos-arm64 ;;
  Darwin/x86_64) platform=macos-x86_64 ;;
  Linux/x86_64) platform=linux-x86_64 ;;
  Linux/aarch64) platform=linux-arm64 ;;
  *) exit 1 ;;
esac
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
t="$PWD/platforms/$platform/bin/titus"
src="$PWD/titus/apps/stock/main.titus"
expected="$PWD/selfhost/tests/expected/app-stock.txt"
test "$("$t" --version)" = "TITUS 0.15.0"
test "$("$t" spec --json)" = "$(cat selfhost/spec.json)"
"$t" check "$src" --json | grep -Fx '{"ok":true,"diagnostics":[]}'
"$t" demo stock >"$d/demo"
"$t" run "$src" >"$d/vm"
"$t" build "$src" -o "$d/stock"
"$d/stock" >"$d/app"
for run in demo vm app;do cmp "$expected" "$d/$run";done
"$t" convert examples/quickstart/03_simple_shop.titus --to python >"$d/catalog.py"
"$t" convert "$d/catalog.py" --to titus >"$d/catalog.titus"
"$t" run "$d/catalog.titus" >"$d/catalog"
cmp selfhost/tests/expected/03_simple_shop.txt "$d/catalog"
decimals="$PWD/selfhost/tests/negative-decimal.titus"
"$t" run "$decimals" >"$d/decimal-vm"
"$t" build "$decimals" -o "$d/decimal"
"$d/decimal" >"$d/decimal-direct"
for mode in vm direct; do cmp selfhost/tests/expected/negative-decimal.txt "$d/decimal-$mode"; done
echo "Decimal negation confirmed on $platform"
echo "Local application, conversion and CLI passed on $platform"
guard="$PWD/selfhost/tests/guard.titus"
"$t" run "$guard" >"$d/guard-vm"
"$t" build "$guard" -o "$d/guard"
"$d/guard" >"$d/guard-direct"
for mode in vm direct; do cmp selfhost/tests/expected/guard.txt "$d/guard-$mode"; done
echo "Error recovery and rollback passed on $platform"
for kind in products columns receipts dynamic propagate; do
    "$t" run "selfhost/tests/$kind.titus" >"$d/check-vm"
    "$t" build "selfhost/tests/$kind.titus" -o "$d/$kind"
    "$d/$kind" >"$d/check-native"
    cmp "selfhost/tests/expected/$kind.txt" "$d/check-vm"
    cmp "selfhost/tests/expected/$kind.txt" "$d/check-native"
done
echo "Numeric columns, dot products and receipts passed on $platform"
