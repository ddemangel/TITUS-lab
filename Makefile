.PHONY: all verify test clean install packed sanitize isolated parity
all: verify
verify clean install packed sanitize isolated:
	$(MAKE) -C selfhost $@
test:
	$(MAKE) -C selfhost test
	sh selfhost/tests/reduction.sh
	sh selfhost/tests/performance.sh
parity: verify
	@set -e; for mode in run direct c11; do sh selfhost/tests/parity.sh "$$mode"; done
	sh selfhost/tests/corpus.sh > selfhost/build/actual.tsv
	cmp selfhost/build/actual.tsv selfhost/results/programmes.tsv

.PHONY: vector-test
vector-test:
	$(MAKE) -C selfhost LLVM=1 build/squares.o
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror selfhost/tests/vector.c selfhost/build/squares.o -o selfhost/build/vector-test
	selfhost/build/vector-test

.PHONY: docs-test
docs-test:
	sh selfhost/tests/readme.sh

.PHONY: frame-test
frame-test:
	mkdir -p selfhost/build
	$(CC) -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie -Ititus/native selfhost/tests/frames.c -l:libsqlite3.so.0 -lssl -lcrypto -lz -o selfhost/build/frames-test
	selfhost/build/frames-test
