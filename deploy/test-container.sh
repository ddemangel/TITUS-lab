#!/bin/sh
set -eu
image=titus-lab:0.13.0-dev
docker build -q -t "$image" -f deploy/Dockerfile selfhost/build/packed
isolated(){
    docker run --rm -i --network none --read-only --cap-drop ALL --security-opt no-new-privileges \
      --pids-limit 32 --memory 256m --cpus 1 "$image" "$@"
}
test "$(isolated <examples/invoice.titus)" = 1480
isolated demo stock > /tmp/stock.actual
cmp /tmp/stock.actual selfhost/tests/expected/app-stock.txt
if printf 'allow write "test"\nwrite_text("test", "blocked")\n' | isolated;then exit 1;fi
echo 'Non-root, read-only, offline container and grant rejection passed'
