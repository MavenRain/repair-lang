# Build the repair kernel and the bounded scalar Wasm target with TinyCC.
TCC ?= tcc
CC ?= cc
CFLAGS = -std=c99 -Wall -Werror -Isrc
CLANG_FLAGS = -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only -Isrc
FRONT = src/front/base.c src/front/lexer.c src/front/parser.c src/front/front.c src/front/eval.c src/front/check.c src/front/lower.c
TARGET = src/wasm.c src/notrap.c
STORE = src/store/hash.c src/store/terms.c src/store/check.c src/store/database.c src/store/snapshot.c src/store/query.c src/store.c
DRIVER = src/driver.c $(FRONT) $(TARGET) $(STORE)
SQLITE_LIBS ?= -lsqlite3
SRC = src/main.c $(DRIVER)
FRONT_TOOL = test/fronttool.c $(filter-out src/front/front.c src/front/lower.c,$(FRONT))
HEADERS = $(wildcard src/*.h src/front/*.h src/front/*.inc src/store/*.h)
GUEST_GOOD = examples/checked.lang examples/universes.lang examples/bounded.lang $(wildcard test/s2/*.lang test/s3/*.lang test/s5/*.lang)
STORE_GUESTS = $(GUEST_GOOD) $(wildcard test/s4/*.lang)
GUEST_FILES = $(GUEST_GOOD) \
              -- $(wildcard test/s2/refuse/*.lang) -- $(wildcard test/s3/refuse/*.lang)
SANITIZE = $(CFLAGS) -Wextra -Wswitch-enum -O1 -fsanitize=undefined -fno-sanitize-recover=undefined

.PHONY: build check check-guests check-wasm check-resources check-dashes check-clang check-sanitize clean

build: build/langc build/fronttool

build/domain.c: domain/domain.lang gen/embed.c
	mkdir -p build
	$(TCC) -run gen/embed.c domain/domain.lang build/domain.c

build/langc: $(SRC) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o build/langc $(SRC) build/domain.c $(SQLITE_LIBS)

build/fronttool: $(FRONT_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/fronttool $(FRONT_TOOL)

build/guesttool: test/guesttool.c $(DRIVER) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o $@ test/guesttool.c $(DRIVER) build/domain.c $(SQLITE_LIBS)

build/storetool: test/storetool.c $(DRIVER) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o $@ test/storetool.c $(DRIVER) build/domain.c $(SQLITE_LIBS)

build/storecases: test/storecases.c $(DRIVER) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o $@ test/storecases.c $(DRIVER) build/domain.c $(SQLITE_LIBS)

M0_SOURCE = test/s5/source.c $(FRONT) src/store/hash.c build/domain.c
build/m0tool: $(M0_SOURCE) $(HEADERS)
	$(TCC) $(CFLAGS) -o $@ $(M0_SOURCE)

.PHONY: check-m0 check-store check-roundtrip
check-m0: build/m0tool
	build/m0tool

check-store: build/storetool
	build/storetool

check-roundtrip: build/storecases
	@build/storecases $(STORE_GUESTS)

build/vectors: test/vectors.c $(FRONT) $(TARGET) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o $@ test/vectors.c $(FRONT) $(TARGET) build/domain.c

build/resourcetool: test/resourcetool.c $(FRONT) $(HEADERS) build/domain.c
	$(TCC) $(CFLAGS) -o $@ test/resourcetool.c $(FRONT) build/domain.c

check-resources: build/resourcetool
	build/resourcetool

build/notraptool: test/notraptool.c $(TARGET) src/notrap.h src/target.h src/ir.h
	mkdir -p build
	$(TCC) $(CFLAGS) -o $@ test/notraptool.c $(TARGET)

build/dashtool: test/dashtool.c
	mkdir -p build
	$(TCC) $(CFLAGS) -o $@ test/dashtool.c

check-dashes: build/dashtool
	build/dashtool

check-clang: build/domain.c
	$(CC) $(CLANG_FLAGS) $(SRC) build/domain.c
	$(CC) $(CLANG_FLAGS) $(FRONT_TOOL)
	$(CC) $(CLANG_FLAGS) test/guesttool.c test/notraptool.c test/vectors.c test/resourcetool.c test/dashtool.c test/storetool.c test/storecases.c test/s5/source.c

check-guests: build/guesttool
	@build/guesttool $(GUEST_FILES)

# Optional second implementation of the C checks for a host with UBSan.
check-sanitize: build/domain.c
	$(CC) $(SANITIZE) -o build/guest-sanitize test/guesttool.c $(DRIVER) build/domain.c $(SQLITE_LIBS)
	@build/guest-sanitize $(GUEST_FILES)
	$(CC) $(SANITIZE) -o build/store-sanitize test/storetool.c $(DRIVER) build/domain.c $(SQLITE_LIBS)
	build/store-sanitize
	$(CC) $(SANITIZE) -o build/cases-sanitize test/storecases.c $(DRIVER) build/domain.c $(SQLITE_LIBS)
	@build/cases-sanitize $(STORE_GUESTS)
	$(CC) $(SANITIZE) -o build/m0-sanitize $(M0_SOURCE)
	build/m0-sanitize
	$(CC) $(SANITIZE) -o build/front-sanitize $(FRONT_TOOL)
	build/front-sanitize
	$(CC) $(SANITIZE) -o build/scan-sanitize test/notraptool.c $(TARGET)
	build/scan-sanitize
	$(CC) $(SANITIZE) -o build/resource-sanitize test/resourcetool.c $(FRONT) build/domain.c
	build/resource-sanitize
	$(CC) $(SANITIZE) -o build/dash-sanitize test/dashtool.c
	build/dash-sanitize
	$(CC) $(SANITIZE) -o build/vector-sanitize test/vectors.c $(FRONT) $(TARGET) build/domain.c
	build/vector-sanitize
	cmp build/word.eval build/word.want
	cmp build/ops.eval build/ops.want
	cmp build/cells.eval build/cells.want

check-wasm: build/langc build/vectors
	build/vectors
	cmp build/word.eval build/word.want
	cmp build/ops.eval build/ops.want
	cmp build/cells.eval build/cells.want
	build/langc check examples/checked.lang > build/cli-check.got
	build/langc eval examples/checked.lang priceOr 19 23 0 > build/cli-eval.got
	build/langc ir examples/checked.lang > /dev/null
	build/langc abi examples/checked.lang > /dev/null
	build/langc build examples/checked.lang -o build/checked.wasm
	build/langc build examples/checked.lang -o build/checked-rt.wasm --runtime
	build/langc build test/s2/word.lang -o build/word.wasm
	build/langc build test/s2/checked-ops.lang -o build/ops.wasm
	build/langc build test/s3/scalar.lang -o build/cells.wasm
	build/langc build test/s2/residual-bounds.lang -o build/limits.wasm
	build/langc build test/s2/limits.lang -o build/s2-limits.wasm
	build/langc build test/s2/safety.lang -o build/safety.wasm
	build/langc build examples/universes.lang -o build/universes.wasm
	wasm-validate build/checked.wasm
	wasm-objdump -x build/checked.wasm > /dev/null
	wasm-validate build/checked-rt.wasm
	wasm-objdump -x build/checked-rt.wasm > /dev/null
	wasm-validate build/word.wasm
	wasm-objdump -x build/word.wasm > /dev/null
	wasm-validate build/ops.wasm
	wasm-objdump -x build/ops.wasm > /dev/null
	wasm-validate build/cells.wasm
	wasm-objdump -x build/cells.wasm > /dev/null
	wasm-validate build/limits.wasm
	wasm-objdump -x build/limits.wasm > /dev/null
	wasm-validate build/s2-limits.wasm
	wasm-objdump -x build/s2-limits.wasm > /dev/null
	wasm-validate build/safety.wasm
	wasm-objdump -x build/safety.wasm > /dev/null
	wasm-validate build/universes.wasm
	wasm-objdump -x build/universes.wasm > /dev/null
	node test/run-wasm.mjs build/word.wasm - < build/word.calls > build/word.got
	node test/run-wasm.mjs build/ops.wasm - < build/ops.calls > build/ops.got
	node test/run-wasm.mjs build/cells.wasm - < build/cells.calls > build/cells.got
	cmp build/word.got build/word.want
	cmp build/ops.got build/ops.want
	cmp build/cells.got build/cells.want
	node test/run-wasm.mjs build/word.wasm - < test/raw-flag.calls > build/raw-flag.got
	cmp build/raw-flag.got test/raw-flag.want
	node test/run-wasm.mjs build/limits.wasm - < test/limits.calls > build/limits.got
	cmp build/limits.got test/limits.want
	node test/runner-test.mjs

check: build/langc build/fronttool build/notraptool check-clang check-dashes check-guests check-wasm check-resources check-store check-roundtrip check-m0
	build/fronttool
	build/notraptool

clean:
	rm -rf build
