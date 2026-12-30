CC ?= cc
CFLAGS ?= -O2
PREFIX ?= $(HOME)/.local/opt/titus-0.15.0
BUILD := build
KIT := build/lib/titus
CLI := build/bin/titus
PARTS := scan types library expr sql flow check emit llvm vm convert import machine demo main
SOURCES := ../titus/core/parse.titus $(addprefix src/,$(addsuffix .titus,$(PARTS)))
NATIVE := runtime sql once range pack transport crypto keys
LIBC := $(addprefix ../titus/native/,$(addsuffix .c,$(NATIVE)))
SQLITE := -l:libsqlite3.so.0
HOST_SYSTEM := linux
HOST_CPU := $(shell uname -m)
ifneq ($(filter arm64 aarch64,$(HOST_CPU)),)
HOST_CPU := arm64
endif
ifeq ($(shell uname -s),Darwin)
HOST_SYSTEM := macos
SQLITE := -lsqlite3
endif
LIBS := $(SQLITE) -lssl -lcrypto -lz
TARGET := $(HOST_SYSTEM)-$(HOST_CPU)
BOOTSTRAP ?= ../platforms/$(TARGET)/bin/titus
HOST_KIT := $(KIT)/$(TARGET).kit
RUNTIME_HEADERS := $(wildcard runtime/*.h runtime/*.inc runtime/*.def)
# Override only for a distribution linked to a different set of libraries.
IMAGE_LIBS ?= $(LIBS)
CC_STAGE = $(CC) $(CPPFLAGS) -std=c11 $(CFLAGS) -I$(KIT) -x c - -x none $(KIT)/rt.o $(LDFLAGS) $(LIBS)
.PHONY: all bootstrap verify test install clean isolated sanitize
.DELETE_ON_ERROR:
all: verify

$(KIT)/rt.h: runtime/rt.h
	mkdir -p $(KIT)
	cp $< $@

# Only the optional build helper links LLVM. No JIT or CPU requirement for users.
LLVM ?= 0
LLVM_LIB ?= -l:libLLVM.so.19.1
build/.mode-$(LLVM):
	mkdir -p build
	rm -f build/.mode-*
	touch $@

ifeq ($(LLVM),1)
ifneq ($(TARGET),linux-x86_64)
$(error The LLVM development kernel targets Linux x86-64)
endif
build/llvm-aot: runtime/llvm_aot.c
	mkdir -p build
	$(CC) -std=c11 -O2 $< $(LLVM_LIB) -o $@

build/squares.o: runtime/squares.ll build/llvm-aot
	build/llvm-aot $< $@ --avx2

$(KIT)/rt.o: runtime/rt.c $(KIT)/rt.h $(LIBC) $(RUNTIME_HEADERS) Makefile build/squares.o build/.mode-$(LLVM)
	$(CC) $(CPPFLAGS) -std=c11 $(CFLAGS) -ffunction-sections -fdata-sections -DTITUS_LLVM_AVX2 -I../titus/native -c $< -o build/rt-core.o
	$(CC) -r build/rt-core.o build/squares.o -o $@
else
$(KIT)/rt.o: runtime/rt.c $(KIT)/rt.h $(LIBC) $(RUNTIME_HEADERS) Makefile build/.mode-$(LLVM)
	$(CC) $(CPPFLAGS) -std=c11 $(CFLAGS) -ffunction-sections -fdata-sections -I../titus/native -c $< -o $@

endif

$(KIT)/demo.titus: ../examples/quickstart/04_orders_with_signature.titus
	mkdir -p $(KIT)
	cp $< $@

build/compiler.titus: $(SOURCES) Makefile
	mkdir -p build
	cat $(SOURCES) > $@

# The portable source archive carries seed.c for a cold C-only bootstrap.
# A checkout regenerates it from TITUS using a trusted compiler instead.
build/seed.c: build/compiler.titus seed.sha256 $(wildcard seed.c)
	mkdir -p build
	rm -f $@.new
	if test -f seed.c; then cp seed.c $@.new; else "$(BOOTSTRAP)" self $< -o $@.new; fi
	mv $@.new $@
	$(CHECK_SEED)

CHECK_SEED = cd build && if command -v sha256sum >/dev/null; then sha256sum -c ../seed.sha256; else shasum -a 256 -c ../seed.sha256; fi

# Input via stdin prevents the intermediate filename from affecting the binary.
build/stage0: build/seed.c $(KIT)/rt.o
	$(CHECK_SEED)
	$(CC_STAGE) -o $@ < $<
build/stage1.c: build/stage0 build/compiler.titus
	rm -f $@.new
	$< self build/compiler.titus -o $@.new
	mv $@.new $@
build/stage1: build/stage1.c $(KIT)/rt.o
	$(CC_STAGE) -o $@ < $<
build/stage2.c: build/stage1 build/compiler.titus
	rm -f $@.new
	$< self build/compiler.titus -o $@.new
	mv $@.new $@
build/stage2: build/stage2.c $(KIT)/rt.o
	$(CC_STAGE) -o $@ < $<
build/mkkit: runtime/mkkit.c runtime/image.h
	mkdir -p build
	$(CC) $(CPPFLAGS) -std=c11 $(CFLAGS) $< -o $@

$(HOST_KIT): runtime/image.c $(KIT)/rt.o build/mkkit $(RUNTIME_HEADERS)
	$(CC) $(CPPFLAGS) -std=c11 $(CFLAGS) -Iruntime runtime/image.c $(KIT)/rt.o $(LDFLAGS) $(IMAGE_LIBS) -o build/host
	build/mkkit build/host $@.new
	mv $@.new $@

ifeq ($(LLVM),1)
$(KIT)/llvm-aot: build/llvm-aot
	mkdir -p $(KIT)
	cp $< $@
bootstrap: $(KIT)/llvm-aot
endif
bootstrap: build/stage2 $(KIT)/demo.titus $(HOST_KIT)
	rm -f build/stage3.c
	build/stage2 self build/compiler.titus -o build/stage3.c
	cmp build/stage2.c build/stage3.c
	mkdir -p build/bin
	cp build/stage2 build/bin/seed
	rm -f build/bin/direct1 build/bin/direct2 build/bin/direct3
	PATH=/no-tools build/bin/seed self build/compiler.titus --target $(TARGET) -o build/bin/direct1
	PATH=/no-tools build/bin/direct1 self build/compiler.titus --target $(TARGET) -o build/bin/direct2
	PATH=/no-tools build/bin/direct2 self build/compiler.titus --target $(TARGET) -o build/bin/direct3
	cmp build/bin/direct2 build/bin/direct3
	cp build/bin/direct3 $(CLI).new
	mv $(CLI).new $(CLI)

verify: bootstrap
	sh tests/assets.sh $(KIT)
	cmp build/seed.c build/stage1.c
	cmp build/stage1.c build/stage2.c
	cmp build/stage1 build/stage2
	cmp build/bin/direct1 build/bin/direct2
	$(CLI) --version

test: verify
	sh tests/check.sh
	sh tests/native.sh

isolated: build/seed.c
	sh tests/isolated.sh

sanitize: verify
	CC="$(CC)" sh tests/sanitize.sh

install: verify
	mkdir -p "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(PREFIX)/lib/titus"
	install -m 755 $(CLI) "$(DESTDIR)$(PREFIX)/bin/titus"
	install -m 644 $(KIT)/rt.o $(KIT)/rt.h $(KIT)/demo.titus $(HOST_KIT) "$(DESTDIR)$(PREFIX)/lib/titus/"
	sh tests/assets.sh "$(DESTDIR)$(PREFIX)/lib/titus"
	if test "$(LLVM)" = 1; then install -m 755 $(KIT)/llvm-aot "$(DESTDIR)$(PREFIX)/lib/titus/"; fi

clean:
	rm -rf build

# Linux x86-64 edition with the same SQLite configuration as TITUS 0.10.1.
# Use "verify" or "test" for a portable rebuild with system libraries.
SQLITE_SHA3 := 0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156
build/sqlite355.o: ../vendor/sqlite3.c Makefile
	mkdir -p build
	test "$$(openssl dgst -sha3-256 -r $< | cut -d' ' -f1)" = "$(SQLITE_SHA3)"
	$(CC) -O3 -fPIC -ffunction-sections -fdata-sections -DSQLITE_CORE \
	    -DSQLITE_DEFAULT_FOREIGN_KEYS=1 -DSQLITE_ENABLE_API_ARMOR \
	    -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_ENABLE_DBSTAT_VTAB \
	    -DSQLITE_ENABLE_FTS3 -DSQLITE_ENABLE_FTS3_PARENTHESIS \
	    -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_LOAD_EXTENSION -DSQLITE_ENABLE_RTREE \
	    -DSQLITE_ENABLE_STAT4 -DSQLITE_SOUNDEX -DSQLITE_THREADSAFE=1 -DSQLITE_USE_URI \
	    -DHAVE_USLEEP=1 -DHAVE_ISNAN -D_POSIX_THREAD_SAFE_FUNCTIONS -c $< -o $@

PACK := build/packed
PACK_KIT := $(PACK)/lib/titus
PACK_LINK := -Wl,-z,pack-relative-relocs -Wl,-Bstatic
PACK_END := -Wl,-Bdynamic -ldl -lm -pthread
.PHONY: packed
packed: verify build/sqlite355.o
	test "$(TARGET)" = linux-x86_64 || test "$(TARGET)" = linux-arm64
	mkdir -p $(PACK)/bin $(PACK_KIT)
	cp $(KIT)/rt.o $(KIT)/rt.h $(KIT)/demo.titus $(PACK_KIT)/
	sh tests/assets.sh $(PACK_KIT)
	if test "$(LLVM)" = 1; then cp $(KIT)/llvm-aot $(PACK_KIT)/; else rm -f $(PACK_KIT)/llvm-aot; fi
	$(CC) -std=c11 -O2 -s -Iruntime runtime/image.c $(KIT)/rt.o build/sqlite355.o \
	    $(PACK_LINK) -lssl -lcrypto -lz -lzstd $(PACK_END) -o build/full
	$(CC) -std=c11 -O2 -s -Iruntime -DTITUS_SMALL runtime/image.c $(KIT)/rt.o build/sqlite355.o \
	    -Wl,--gc-sections $(PACK_LINK) -lz $(PACK_END) -o build/small
	build/mkkit build/full $(PACK_KIT)/$(TARGET).kit
	$(CC) -std=c11 -O2 -DTITUS_SMALL runtime/mkkit.c -o build/mkkit-small
	build/mkkit-small build/small $(PACK_KIT)/$(TARGET)-small.kit
	rm -f $(PACK)/bin/titus build/recheck
	cp $(CLI) $(PACK)/bin/bridge
	PATH=/no-tools $(PACK)/bin/bridge self build/compiler.titus --target $(TARGET) -o $(PACK)/bin/titus
	rm $(PACK)/bin/bridge
	chmod 755 $(PACK)/bin/titus
	PATH=/no-tools $(PACK)/bin/titus self build/compiler.titus --target $(TARGET) -o build/recheck
	cmp $(PACK)/bin/titus build/recheck
	PATH=/no-tools $(PACK)/bin/titus --version
