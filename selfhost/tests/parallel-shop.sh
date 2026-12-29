#!/bin/sh
# Four independent writers submit copies of the same 200 requests.
# OLD_CLI optionally checks both directions of receipt compatibility.
set -eu
T=${TITUS_TEST_CLI:-"$PWD/selfhost/build/bin/titus"}
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
cd "$D"
cat > write.titus <<'END'
allow database "state.db"
db = database("state.db")
db sql
  CREATE TABLE IF NOT EXISTS orders (id TEXT PRIMARY KEY, cents INTEGER)
for each n in range(0, 200)
  key = text(n)
  status = once(db, "web", key)
    db sql
      INSERT INTO orders VALUES ({key}, 650)
  print status
END
cat > check.titus <<'END'
allow database "state.db"
db = database("state.db")
db sql
  CREATE TABLE IF NOT EXISTS orders (id TEXT PRIMARY KEY, cents INTEGER)
sales = db sql
  SELECT cents FROM orders
print len(sales)
total = 0
for each row in sales
  total = total + row.cents
print total
END
PATH=/no-tools "$T" build write.titus -o write
PATH=/no-tools "$T" build check.titus -o check
./check >initial
printf '0\n0\n' | cmp - initial
pids=""
for i in 1 2 3 4; do ./write >"$i.out" & pids="$pids $!";done
for pid in $pids; do wait "$pid";done
cat ./*.out >all
test "$(grep -c '^applied$' all)" -eq 200
test "$(grep -c '^replay$' all)" -eq 600
test "$(wc -l <all)" -eq 800
./check >final
printf '200\n130000\n'|cmp - final
echo "4 concurrent processes, 800 deliveries, 200 sales, 600 replays, 130000 cents"
if [ -n "${OLD_CLI:-}" ]; then
    "$OLD_CLI" build write.titus -o old
    ./old >replayed
    test "$(grep -c '^replay$' replayed)" -eq 200
    mv state.db new.db
    ./old >first
    test "$(grep -c '^applied$' first)" -eq 200
    ./write >replayed
    test "$(grep -c '^replay$' replayed)" -eq 200
    ./check >current
    cmp current final
    echo "Old and new receipts agree in both directions"
fi
