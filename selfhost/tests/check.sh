#!/bin/sh
# Both engines must match the independent 0.7 reference files.
set -eu
umask 077
T="$PWD/build/bin/titus"
E="$PWD/tests/expected"
Q="$PWD/../examples/quickstart"
A="$PWD/../titus/apps"
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
export TITUS_KEY_PASSWORD
TITUS_KEY_PASSWORD=$(openssl rand -hex 32)

fail() { echo "FAILED $*" >&2; exit 1; }
reject() {
    if "$@" >"$D/stdout" 2>"$D/stderr"; then fail "unexpected success $*"; fi
    grep -q 'TITUS error' "$D/stderr" || fail "missing diagnostic $*"
}
run() {
    file="$root/$1.titus"
    "$T" check "$file" > "$D/status"
    grep -qx OK "$D/status" || fail "check $file"
    if test "$mode" = run; then
        PATH=/no-tools "$T" run "$file" > "$D/output"
    else
        "$T" build "$file" -o "$root/$1.exe"
        PATH=/no-tools "$root/$1.exe" > "$D/output"
    fi
    cmp "$E/$1.txt" "$D/output"
}

PATH=/no-tools "$T" demo >"$D/output"
cmp "$Q/04_orders_with_signature.txt" "$D/output"
for mode in run build; do
    root="$D/$mode with spaces"
    mkdir "$root"
    cp ../examples/*.titus "$Q"/*.titus "$Q/events.txt" "$root/"
    cp "$A/vault/"* "$A/sign/document.txt" "$A/sign/verify.titus" "$root/"
    cp "$A/sign/sign.titus" "$root/file-sign.titus"
    cp "$A/schema/setup.titus" "$root/setup.titus"
    for app in orders stock agent schema outbox status budget; do
        cp "$A/$app/main.titus" "$root/app-$app.titus"
    done
    for name in math users lists sign encrypt shop orders save load 01_sign_message \
        02_encrypt_note 03_simple_shop 04_orders_with_signature 05_admin_report \
        app-orders app-stock app-agent app-outbox app-status app-budget setup \
        app-schema seal open file-sign verify; do
        run "$name"
    done
    cmp "$root/sample.bin" "$root/recovered.bin"
    printf 'edit\n' >> "$root/document.txt"
    if test "$mode" = run; then
        reject "$T" run "$root/verify.titus"
    else
        reject "$root/verify.exe"
    fi
    grep -q 'signature rejected' "$D/stderr"
    echo "26 reference programs passed ($mode), edited document rejected"
done

cp "$Q/events.txt" "$D/"
# Regenerate both syntaxes and verify the exact bytes against 0.10.1 fixtures.
for f in "$Q"/*.titus; do
    stem=$(basename "$f" .titus)
    PATH=/no-tools "$T" convert "$f" --to python > "$D/$stem.py"
    PATH=/no-tools "$T" convert "$f" --to rust > "$D/$stem.rs"
done
for ext in py rs; do (cd "$D"; sha256sum --quiet -c "$E/../exports-$ext.sha256"); done
for f in "$Q"/*.titus; do
    stem=$(basename "$f" .titus)
    for lang in python rust; do
        if test "$lang" = python; then ext=py; otherext=rs
        else ext=rs; otherext=py; fi
        PATH=/no-tools "$T" convert "$D/$stem.$otherext" --to "$lang" > "$D/converted"
        cmp "$D/$stem.$ext" "$D/converted"
        PATH=/no-tools "$T" convert "$D/$stem.$ext" --to titus > "$D/recovered.titus"
        "$T" "$D/recovered.titus" > "$D/output"
        cmp "$E/$stem.txt" "$D/output"
    done
done
echo '30 conversions passed'

cat > "$D/cases.titus" <<'CASES'
value = 4
sum1 = 0
for each i in range(0, value)
  value = 1
  sum1 = sum1 + i
ensure(sum1 == 6, "range bounds must be captured")
xs = [1, 2, 3]
result = 0
for each i in xs
  xs = [9]
  result = result + i
ensure(result == 6, "iterable must be captured")
ensure(true or xs[42] == 1, "short circuit")
ensure(not (false and xs[42] == 1), "short circuit")
ensure(sum(range(-3, 5)) == 4, "series")
ensure(len("🎈 café") == 6, "UTF-8")
message = "Bonjour 東京, ""TITUS"" {{OK}}"
ensure(unpack_text(pack_text(message)) == message, "pack")
allow database ":memory:"
db = database(":memory:")
db sql
  CREATE TABLE events (id INTEGER PRIMARY KEY, label TEXT)
for each i in range(0, 100)
  label = "row {i}"
  db sql
    INSERT INTO events VALUES ({i}, {label})
  hits = db sql
    SELECT id, label FROM events WHERE id = {i}
  ensure(hits[0].id == i and hits[0].label == label, "stale binding")
print "passed"
CASES
"$T" build "$D/cases.titus" -o "$D/cases"
"$T" run "$D/cases.titus" > "$D/vm"
"$D/cases" > "$D/native"
grep -qx passed "$D/vm"
cmp "$D/native" "$D/vm"
reject "$T" build "$D/cases.titus" -o "$D/cases"
reject "$T" emit "$D/cases.titus" -o "$D/native"
"$D/cases" > "$D/post"
cmp "$D/post" "$D/native"

cat > "$D/once.titus" <<'ONCE'
allow database "orders.db"
db = database("orders.db")
db sql
  CREATE TABLE IF NOT EXISTS orders (quantity INTEGER)
q = 7
result = once(db, "shop", "web-1")
  db sql
    INSERT INTO orders VALUES ({q})
print result
rows = db sql
  SELECT quantity FROM orders
ensure(len(rows) == 1, "duplicate")
ONCE
"$T" build "$D/once.titus" -o "$D/once"
"$T" "$D/once.titus" >"$D/first"
"$D/once" >"$D/second"
grep -qx applied "$D/first"
grep -qx replay "$D/second"
sed 's/q = 7/q = 9/' "$D/once.titus" > "$D/conflict.titus"
reject "$T" "$D/conflict.titus"
grep -q 'once conflict' "$D/stderr"
"$D/once" > "$D/third"
cmp "$D/second" "$D/third"

for expr in 'print 1 + "x"' 'print unknown' 'print zArgs()' 'print read_text("data")' \
    'print sum([1, "a"])' 'print [1, secret("a")]' 'x = [1]\nappend(x, "a")' 'print signing_keys().private + "x"' 'print 9223372036854775808' \
    'allow network "example.com"' 'print database(":memory:")' 'print (4 +' \
    'allow read "../data"\nprint read_text("../data")' 'if false\n  n = 1\nprint n' \
    'function bad(n)\n  return n + "x"\nprint bad(3)' \
    'allow database ":memory:"\ndb = database(":memory:")\ndb sql\n  CREATE TABLE x(id INTEGER); DROP TABLE x'; do
    printf '%b\n' "$expr" >"$D/bad.titus"
    reject "$T" check "$D/bad.titus"
    reject "$T" build "$D/bad.titus" -o "$D/missing"
    test ! -f "$D/missing"
done
for expr in 'print 9223372036854775807 + 1' 'print [1][3]' 'print 5000000000 * 5000000000' \
    'print sum(range(0, 5000000000))' 'ensure(false, "stop")'; do
    printf '%s\n' "$expr" >"$D/trap.titus"
    rm -f "$D/trap"
    "$T" build "$D/trap.titus" -o "$D/trap"
    reject "$T" "$D/trap.titus"
    cp "$D/stderr" "$D/reference"
    reject "$D/trap"
    cmp "$D/reference" "$D/stderr"
done
printf 'import os\nprint(os.name)\n' >"$D/foreign.py"
reject "$T" convert "$D/foreign.py" --to titus
printf 'fn main() {\n    panic!("unsupported");\n}\n' >"$D/foreign.rs"
reject "$T" convert "$D/foreign.rs" --to titus
echo 'Bound parameters, receipts, static errors, runtime traps and output protection passed'

cat > "$D/fold.titus" <<'FOLD'
total = 0
for each k in range(0, 1000000000)
  total = total + k
ensure(total == 499999999500000000, "large range")
back = 0
for each i in range(-8, 3)
  back = i + back
ensure(back == -33, "signed range")
empty = 0
for each j in range(5, 1)
  empty = empty + j
ensure(empty == 0, "empty")
prior = 11
acc = 0
for each prior in range(2, 6)
  acc = acc + prior
ensure(prior == 5 and acc == 14, "visible induction variable")
nonzero = 4
for each m in range(1, 4)
  nonzero = nonzero + m
ensure(nonzero == 10, "nonzero start")
total2 = 0
for each iter in range(1, 4)
  total2 = total2 + iter
  total2 = total2 + 1
ensure(total2 == 9, "extra work")
print "fold passed"
FOLD
"$T" emit "$D/fold.titus" > "$D/fold.c"
test "$(grep -c '=rt_series(' "$D/fold.c")" = 3
"$T" build "$D/fold.titus" -o "$D/fold"
"$D/fold" > "$D/out"
"$T" "$D/fold.titus" > "$D/vm"
grep -qx 'fold passed' "$D/vm"
cmp "$D/out" "$D/vm"
cat > "$D/wide.titus" <<'WIDE'
total = 0
for each k in range(-5000000000, 5000000001)
  total = total + k
print total
WIDE
"$T" build "$D/wide.titus" -o "$D/wide"
reject "$T" "$D/wide.titus"
grep -q 'line 3: number too large' "$D/stderr"
reject "$D/wide"
grep -q 'line 3: number too large' "$D/stderr"
echo 'Series reduction, side effects and intermediate overflow passed'

cat > "$D/column.titus" <<'COLUMN'
allow database ":memory:"
db = database(":memory:")
db sql
  CREATE TABLE shop (id INTEGER, name TEXT)
db sql
  INSERT INTO shop VALUES (1, 'Tokyo'), (2, 'Nice')
ids = db sql
  SELECT id FROM shop ORDER BY id
labels = db sql
  SELECT name FROM shop ORDER BY id
other = db sql
  SELECT name FROM shop ORDER BY id
alias = other
ensure(ids[0].id + ids[1].id == 3, "integer access")
ensure(labels[1].name == "Nice" and len(labels) == 2, "text access")
ensure(alias[0].name == "Tokyo", "row escape")
print "columns passed"
COLUMN
"$T" emit "$D/column.titus" > "$D/column.c"
test "$(grep -c 'rt_column(' "$D/column.c")" = 2
test "$(grep -c 'rt_rows(' "$D/column.c")" = 1
"$T" build "$D/column.titus" -o "$D/column"
"$D/column" >"$D/out"
"$T" "$D/column.titus" >"$D/vm"
cmp "$D/out" "$D/vm"
grep -qx 'columns passed' "$D/out"
printf 'a = []\nb = []\na = b\nappend(a, 1)\nappend(b, "x")\n' >"$D/items.titus"
reject "$T" check "$D/items.titus"
printf 'fn main() {\n    let x = 1&2;\n    println!("{}", x);\n}\n' >"$D/bad.rs"
reject "$T" convert "$D/bad.rs" --to titus
cat > "$D/failure.titus" <<'ABORT'
allow database "local.db"
db = database("local.db")
db sql
  CREATE TABLE IF NOT EXISTS jobs (id INTEGER PRIMARY KEY)
once(db, "worker", "key")
  db sql
    INSERT INTO jobs VALUES (1)
  db sql
    INSERT INTO jobs VALUES (1)
ABORT
head -n 8 "$D/failure.titus" >"$D/retry.titus"
printf '    INSERT INTO jobs VALUES (2)\nprint "committed"\n' >> "$D/retry.titus"
"$T" build "$D/failure.titus" -o "$D/failure"
reject "$D/failure"
grep -q 'UNIQUE' "$D/stderr"
"$T" run "$D/retry.titus" >"$D/res"
grep -qx committed "$D/res"
echo 'Column representation, input validation and transaction rollback passed'
