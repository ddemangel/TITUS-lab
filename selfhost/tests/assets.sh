#!/bin/sh
set -eu
dest=$1
mkdir -p "$dest/examples"
cp spec.json "$dest/"
p=$dest/examples
cp ../examples/quickstart/04_orders_with_signature.titus "$p/orders.titus"
cp tests/batch.titus "$p/batch.titus"
cp ../titus/apps/stock/main.titus "$p/stock.titus"
for f in api/client api/server shop/setup shop/client shop/server database/import database/list;do
    cp "../titus/apps/$f.titus" "$p/$(echo "$f" | tr '/' '-').titus"
done
cp ../titus/apps/database/items.csv "$p/"
cp ../titus/apps/stream/main.titus "$p/stream-client.titus"
cp tests/sensor.titus "$p/stream-server.titus"
