#!/bin/sh
# Replay frozen 0.7 standard output hashes in a fresh directory per program.
set -eu
umask 077
mode=${1:-direct}
T=${TITUS_TEST_CLI:-"$PWD/selfhost/build/bin/titus"}
base=$PWD
d=$(mktemp -d)
pid=
cleanup() {
    if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    rm -rf "$d"
}
trap cleanup EXIT
trap 'exit 1' INT TERM
export TITUS_KEY_PASSWORD
TITUS_KEY_PASSWORD=$(od -An -N32 -tx1 /dev/urandom | tr -d ' \n')
build_case(){
    case "$mode" in
      run) : ;;
      direct) PATH=/no-tools "$T" build "$1.titus" -o "$1.exe" ;;
      c11|llvm) "$T" build "$1.titus" --target "$mode" -o "$1.exe" ;;
      arm64) PATH=/no-tools "$T" build "$1.titus" --target linux-arm64 -o "$1.exe" ;;
      *) exit 2 ;;
    esac
}
invoke(){
    case "$mode" in
      run) PATH=/no-tools "$T" run "$1.titus" ;;
      arm64) "$QEMU" -L "$SYSROOT" -E LD_LIBRARY_PATH=/usr/lib/aarch64-linux-gnu -E PATH=/no-tools "$1.exe" ;;
      *) PATH=/no-tools "$1.exe" ;;
    esac
}
play(){
    build_case "$work/$1"
    invoke "$work/$1"
}
n=0
while read -r program previous expected;do
    if test "$program" = source;then continue;fi
    n=$((n+1))
    work="$d/$n"
    mkdir "$work"
    folder=$(dirname "$program")
    for item in "$base/$folder"/*;do
        case "$item" in
            *.titus|*.bin|*.txt|*.csv|*.json) cp "$item" "$work/" ;;
        esac
    done
    case "$program" in
       examples/load.titus) play save >/dev/null ;;
       */audit/verify.titus) play audit >/dev/null ;;
       */sign/verify.titus) play sign >/dev/null ;;
       */vault/open.titus) play seal >/dev/null ;;
       */schema/main.titus|*/schema/before.titus) play setup >/dev/null ;;
    esac
    play "$(basename "$program" .titus)" >"$work/output"
    if test "$program" = titus/apps/vault/open.titus;then cmp "$work/sample.bin" "$work/recovered.bin";fi
    actual=$(sha256sum "$work/output" | cut -d' ' -f1)
    if test "$actual" != "$expected";then echo "$mode $program mismatch" >&2;exit 1;fi
    printf '%s\t%s\t%s\n' "$program" "$mode" "$actual"
done <selfhost/results/reference07.tsv
test "$n" = 39
# The invoice is new. Keep all frozen outputs and check its result separately.
work="$d/invoice"
mkdir "$work"
cp "$base/examples/invoice.titus" "$work/"
play invoice >"$work/output"
printf '1480\n' | cmp - "$work/output"
cd "$d"
cp "$base/examples/demo.titus" .
cp "$base/titus/apps/database/"* .
for name in demo import list;do
    build_case "./$name"
    invoke "./$name"
done >actual
sed -n '2,7p;9,13p' "$base/selfhost/results/legacy.txt" >expected
diff -u expected actual
test ! -e private.db
echo "$mode | permission catch and database import/list passed"
cat actual
for app in api shop stream requests;do
    mkdir "$app";cd "$app"
    handler="$base/titus/apps/$app/server.titus"
    case "$app" in
       requests) count=5;input=client;handler="$base/titus/apps/api/server.titus" ;;
       api) count=3;input=client ;;
       shop) count=7;input=client
             cp "$base/titus/apps/shop/setup.titus" .
             build_case ./setup
             invoke ./setup ;;
       stream) count=25;input=main ;;
    esac
    if test "$app" = stream;then
        cp "$base/selfhost/tests/sensor.titus" server.titus
    else
        sed -e 's/:8765/:0/g' -e "s/handle, 0)/handle, $count)/" "$handler" >server.titus
    fi
    build_case ./server
    # Create the readiness file before the parent starts polling it.
    : >ready
    (
        case "$mode" in
           run) PATH=/no-tools exec "$T" run server.titus ;;
           arm64) exec "$QEMU" -L "$SYSROOT" -E LD_LIBRARY_PATH=/usr/lib/aarch64-linux-gnu -E PATH=/no-tools ./server.exe ;;
           *) PATH=/no-tools exec ./server.exe ;;
        esac
    ) >ready 2>diagnostics &
    pid=$!
    attempts=0
    while ! grep -q '^TITUS API http://127.0.0.1:[0-9][0-9]*$' ready;do
        attempts=$((attempts+1))
        if test "$attempts" -gt 300 || ! kill -0 "$pid" 2>/dev/null;then cat diagnostics >&2;exit 1;fi
        sleep 0.05
    done
    port=$(cut -d : -f3 ready)
    source="$base/titus/apps/$app/$input.titus"
    if test "$app" = requests;then source="$base/selfhost/tests/requests.titus";fi
    sed "s/:8765/:$port/g" "$source" >client.titus
    build_case ./client
    if ! invoke ./client >received;then cat received diagnostics;exit 1;fi
    if ! wait "$pid";then cat diagnostics;exit 1;fi
    pid=
    test ! -s diagnostics || { cat diagnostics;exit 1; }
    cat received
    case "$app" in
      requests) cp "$base/selfhost/tests/expected/requests.txt" expected ;;
      api) sed -n '16,18p' "$base/selfhost/results/legacy.txt" >expected ;;
      stream) tail -5 "$base/selfhost/results/legacy.txt" >expected ;;
      shop) sed -n '21,25p' "$base/selfhost/results/legacy.txt" >expected
            printf 'line 29: HTTP 403\nline 34: HTTP 409\n8\n' >>expected
            cat >confirm.titus <<'TITUS'
allow database "shop.db"
db = database("shop.db")
orders = db sql
  SELECT id, sku, qty, total FROM orders ORDER BY id
ensure(len(orders) == 1, "wrong order count")
item = orders[0]
ensure(item.id == "WEB-42" and item.sku == "A5" and item.qty == "2" and item.total == "1300", "wrong order")
TITUS
            build_case ./confirm
            invoke ./confirm ;;
    esac
    diff -u expected received
    echo "$mode | $app passed"
    cd ..
done
echo "$mode | 39 reference outputs and 8 additional program paths passed"
