#!/bin/sh
# Generate a throwaway CA for this process only. Neither endpoint leaves loopback.
set -eu
umask 077
dir=$(mktemp -d)
app= proxy=
cleanup(){
    if [ -n "$proxy" ];then kill "$proxy" 2>/dev/null || true; wait "$proxy" || true;fi
    if [ -n "$app" ];then kill "$app" 2>/dev/null || true; wait "$app" || true;fi
    rm -rf "$dir"
}
trap cleanup EXIT
cp deploy/nginx.conf "$dir"
bin/titus build titus/apps/api/server.titus -o "$dir/api"
cd "$dir"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc -subj /CN=Local-Test-CA -keyout ca.key -out ca.pem -days 1 -addext basicConstraints=critical,CA:TRUE
for role in server client; do
    openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc -subj "/CN=$role" -keyout "$role.key" -out "$role.csr"
    echo "extendedKeyUsage=${role}Auth" > extensions
    if [ "$role" = server ];then echo 'subjectAltName=IP:127.0.0.1' >> extensions;fi
    openssl x509 -req -in "$role.csr" -CA ca.pem -CAkey ca.key -CAcreateserial -out "$role.pem" -days 1 -extfile extensions
done
./api >api.log &
app=$!
nginx -t -p "$dir/" -c "$dir/nginx.conf"
nginx -p "$dir/" -c "$dir/nginx.conf" -g 'daemon off;' &
proxy=$!
url=https://127.0.0.1:9443
request(){ curl --noproxy '*' -fsS --max-time 8 --cacert ca.pem --cert client.pem --key client.key "$@"; }
request --retry 4 --retry-connrefused "$url/health" | grep -q 'ready'
if curl --noproxy '*' -fs --max-time 5 --cacert ca.pem "$url/health" >no-cert.out;then exit 1;fi
request -H 'Content-Type: application/json' --data '{"id":7,"name":"carnet"}' "$url/orders" | grep -q 'created'
request "$url/orders" | grep -q 'carnet'
echo 'Loopback mTLS tested, no client certificate refused, authenticated write and read passed'
