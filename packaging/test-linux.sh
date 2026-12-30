#!/bin/sh
# A native runner inside Debian 13. Both architecture jobs build from source.
set -eu
apt-get update -qq
apt-get install -y --no-install-recommends build-essential libssl-dev openssl libsqlite3-dev zlib1g-dev libzstd-dev nodejs nginx vim ca-certificates curl unzip
case $(uname -m) in
  x86_64) name=linux-x86_64; llvm=1; apt-get install -y --no-install-recommends libllvm19 ;;
  aarch64) name=linux-arm64; llvm=0 ;;
  *) exit 1 ;;
esac
test "$name" = "$1"
sh vendor/get.sh
make -s -j3 LLVM="$llvm" -C selfhost test packed
mkdir -p platforms/"$name"
cp -R selfhost/build/packed/* platforms/"$name"/
cp -R selfhost/build/packed/* .
export TITUS_TEST_CLI="$PWD/platforms/$name/bin/titus"
sh selfhost/tests/desktop.sh
make -s docs-test
sh selfhost/tests/parallel-shop.sh
TITUS_SQLITE_JOURNAL=wal sh selfhost/tests/parallel-shop.sh
sh deploy/test-native-tls.sh
sh selfhost/tests/corpus.sh > /tmp/actual
diff -u selfhost/results/programmes.tsv /tmp/actual
for m in run direct c11; do sh selfhost/tests/parity.sh "$m" > /tmp/checked;tail -1 /tmp/checked;done
node selfhost/tests/shop.cjs "$TITUS_TEST_CLI"
if [ "$llvm" = 1 ]; then
  sh selfhost/tests/parity.sh llvm > /tmp/checked
  tail -1 /tmp/checked
  node selfhost/tests/applications.cjs "$TITUS_TEST_CLI" --llvm --full
  TITUS_SQLITE_JOURNAL=wal node selfhost/tests/shop.cjs "$TITUS_TEST_CLI" --llvm
  TITUS_SAMPLES=101 node selfhost/tests/lines.cjs "$TITUS_TEST_CLI" --llvm
  vim -Nu NONE -n -i NONE -es -S editors/vim/test.vim
  make -s vector-test frame-test
  sh selfhost/tests/reduction.sh
  sh selfhost/tests/performance.sh
  make -s LLVM=1 -C selfhost sanitize
  sh deploy/test-tls.sh
  sh packaging/debian.sh
  dpkg -i selfhost/build/titus_*.deb
  /usr/bin/titus demo stock
  mkdir -p platforms/"$name"/installers
  cp selfhost/build/titus_*.deb platforms/"$name"/installers/
  sha256sum bin/titus lib/titus/*kit lib/titus/rt.o lib/titus/llvm-aot
else
  node selfhost/tests/applications.cjs "$TITUS_TEST_CLI"
  node selfhost/tests/lines.cjs "$TITUS_TEST_CLI"
fi
tar -C platforms -cf "$name.tar" "$name"
