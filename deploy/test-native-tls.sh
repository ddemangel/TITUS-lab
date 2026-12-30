#!/bin/sh
# Disposable certificates only. Run from the extracted kit root.
set -eu
umask 077
root=$(pwd -P)
cli=${TITUS_TEST_CLI:-"$root/bin/titus"}
ossl=openssl
if test "$(uname -s)" = Darwin && command -v brew >/dev/null 2>&1; then
    ossl="$(brew --prefix openssl@3)/bin/openssl"
fi
"$ossl" version
d=$(mktemp -d)
pid=
cleanup() {
    if test -n "$pid";then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true;fi
    rm -rf "$d"
}
trap cleanup EXIT
trap 'exit 1' INT TERM
cd "$d"
d=$(pwd -P)
cat >ca.cnf <<'END'
[req]
distinguished_name=dn
prompt=no
[dn]
CN=TITUS temporary issuer
[ca_ext]
basicConstraints=critical,CA:TRUE
keyUsage=critical,keyCertSign,cRLSign
subjectKeyIdentifier=hash
END
"$ossl" req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes \
  -config ca.cnf -extensions ca_ext -days 1 -keyout ca.key -out ca.pem
serial=1
for name in server buyer reader;do
    serial=$((serial+1))
    "$ossl" req -new -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 \
      -nodes -subj "/CN=$name" -keyout "$name.key" -out "$name.csr"
    {
        echo 'basicConstraints=critical,CA:FALSE'
        echo 'keyUsage=critical,digitalSignature'
        if test "$name" = server; then
            echo 'extendedKeyUsage=serverAuth'
            echo 'subjectAltName=IP:127.0.0.1'
        else
            echo 'extendedKeyUsage=clientAuth'
        fi
    } >leaf.cnf
    "$ossl" x509 -req -in "$name.csr" -CA ca.pem -CAkey ca.key -set_serial "$serial" \
      -extfile leaf.cnf -days 1 -out "$name.pem"
done
fingerprint() {
    "$ossl" x509 -in "$1.pem" -noout -fingerprint -sha256 | cut -d= -f2 | tr -d ':' | tr A-F a-f
}
buyer=$(fingerprint buyer)
reader=$(fingerprint reader)
TITUS_TLS_SERVER_ORIGIN=https://127.0.0.1:0 \
TITUS_TLS_SERVER_CERT="$d/server.pem" TITUS_TLS_SERVER_KEY="$d/server.key" \
TITUS_TLS_CLIENT_CA="$d/ca.pem" TITUS_TLS_ROLES="$buyer=buyer,$reader=reader" \
    "$cli" run "$root/selfhost/tests/identity.titus" >listener.log &
pid=$!
i=0
while test ! -s listener.log;do
    kill -0 "$pid"
    i=$((i+1))
    test "$i" -lt 100
    sleep 0.1
done
origin=$(awk '/^TITUS API https:\/\/127\.0\.0\.1:[0-9]+$/ {print $3;exit}' listener.log)
test -n "$origin"
cat >client.titus <<END
allow network "$origin"
print get_json("$origin/who")
try
  print post_json("$origin/orders", "order")
catch issue
  print issue
END
for name in buyer reader; do
    TITUS_TLS_CLIENT_ORIGIN="$origin" TITUS_TLS_SERVER_CA="$d/ca.pem" \
    TITUS_TLS_CLIENT_CERT="$d/$name.pem" TITUS_TLS_CLIENT_KEY="$d/$name.key" \
        "$cli" run client.titus > "$name.out"
done
printf 'buyer\n%s\n' "$buyer" | cmp - buyer.out
test "$(head -1 reader.out)" = reader
grep -q 'HTTP 403' reader.out
echo 'TLS 1.3 OK | buyer 200 | reader 403'
