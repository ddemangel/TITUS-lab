#!/bin/sh
set -eu
umask 077
T=${TITUS_TEST_CLI:-"$PWD/build/bin/titus"}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cd "$d"
deny(){
    if "$@" >log 2>err;then echo "unexpected success $*";exit 1;fi
    grep -q 'TITUS error' err
}
cat > data.titus <<'END'
allow write "items.json"
allow read "items.json"
allow write "items.csv"
allow read "items.csv"
type Item
  title: text
  count: decimal
write_json("items.json", [Item("a, 東京", 2.50)])
items = read_json("items.json")
ensure(len(items) == 1, "wrong JSON size")
write_csv("items.csv", items)
print read_csv("items.csv")[0].title
print items[0]["count"]
print json_parse("{{""nested"":{{""active"":true}}}}").nested.active
print json_text(json_parse("{{""n"":123456789012345678901234.567890123456789}}"))
print 1350 / 1000
print 1350 / 1000 > 1.20
END
cat > expected <<'END'
a, 東京
2.50
True
{"n":123456789012345678901234.567890123456789}
1.35
True
END
cat >late.titus <<'END'
allow database ":memory:"
db = database(":memory:")
db sql
  CREATE TABLE events(value INTEGER)
db sql
  INSERT INTO events VALUES (1), ('bad')
records = db sql
  SELECT value FROM events
print records[0].value
END
for mode in vm direct c11; do
    rm -f items.csv items.json
    case "$mode" in
      vm) "$T" data.titus >out; deny "$T" late.titus ;;
      direct) PATH=/no-tools "$T" build data.titus -o values
              PATH=/no-tools ./values >out
              "$T" build late.titus -o delayed
              deny ./delayed ;;
      c11) "$T" build data.titus --target c11 -o csv; ./csv >out
           "$T" build late.titus --target c11 -o invalid; deny ./invalid ;;
    esac
    cmp out expected
    grep -q 'whole number' err
done
echo 'JSON, CSV, exact finite division and late SQL errors passed with three paths'
for bad in 'print json_parse("{{""a"":1,""a"":2}}")' 'print csv_parse("a,a")' 'print 1 / 0' 'print json_text(signing_keys())';do
    echo "$bad" > rejected.titus
    deny "$T" rejected.titus
done
printf 'name = 1\nprint name + "private-constant"\n' >bad.titus
if "$T" check bad.titus --json >out 2>err;then exit 1;fi
grep -q '"line":2' err
grep -q '"code":"T200"' err
if grep -q 'private-constant' err;then exit 1;fi
"$T" check data.titus --json >out
grep -q '"ok":true' out
mkdir modules
printf 'function triple(n)\n  return n * 3\n' >modules/price.titus
hash=$(openssl dgst -sha256 -r modules/price.titus | cut -d' ' -f1)
printf '{"price":"%s"}\n' "$hash" >titus.lock
printf 'use price\nprint triple(7)\n' >user.titus
"$T" user.titus >out
grep -qx '21' out
printf '\n' >>modules/price.titus
deny "$T" user.titus
grep -q 'changed' err
echo 'Check JSON, no execution, locked modules and malformed data passed'
printf 'print "alpha"\n' >a.titus
printf 'print "beta"\n' >b.titus
printf 'alpha\nbeta\nalpha\n' >expected
PATH=/no-tools "$T" parallel -j 2 a.titus b.titus a.titus >out
cmp expected out
deny "$T" parallel -j 2 a.titus data.titus
test ! -s log
deny "$T" parallel -j 2 a.titus late.titus
grep -q 'job 2 failed' err
echo 'Ordered parallel output, failed worker and private database checks passed'
