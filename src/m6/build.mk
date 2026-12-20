GUEST_GOOD += targets/range.lang

# M6 shares the frozen strict LLBC interpreter and M4 point reader.
.PHONY: m6-observer check-m6-observer
m6-observer: m6/observe.lang m4-observer
	cat build/m4-observer.lang m6/observe.lang > build/m6-observer.lang.tmp
	mv build/m6-observer.lang.tmp build/m6-observer.lang

check-m6-observer: m6-observer
	"$(ERRAND)" check --json build/m6-observer.lang
	"$(ERRAND)" fmt --check build/m6-observer.lang

build/range.wasm: build/langc targets/range.lang
	build/langc build targets/range.lang -o $@

.PHONY: check-m6-wasm
check-m6-wasm: build/langc build/range.wasm
	wasm-validate build/range.wasm
	wasm-objdump -x build/range.wasm > /dev/null
	printf '%s\n' \
	  'rangeGate 2 3 6 0' \
	  'rangeGate 0 1 2 2' \
	  'rangeGate 3 2 1 1' \
	  'rangeGate 3 2 4294967295 4294967295' \
	  'rangeGate 3 2 0 0' \
	  'rangeGate 6 0 0 0' \
	  'rangeGate 0 6 0 1' \
	  'rangeGate 2 3 4294967296 1' \
	  'rangeGate 2 3 1 4294967296' > build/range.calls
	printf '%s\n' 3 2 1 1 0 4 4 4 4 > build/range.want
	node test/run-wasm.mjs build/range.wasm - < build/range.calls > build/range.got
	cmp build/range.got build/range.want
	build/langc eval targets/range.lang rangeGate 0 1 2 2 > build/range-eval.got
	build/langc eval targets/range.lang rangeGate 6 0 0 0 >> build/range-eval.got
	printf '%s\n' 2 4 > build/range-eval.want
	cmp build/range-eval.got build/range-eval.want

M6_RUN = m1/run.lang m6/policy.lang m6/run.lang m6/session.lang m6/freeze.lang \
	m6/execute.lang m6/native.lang m6/abi.lang m6/screen.lang m6/rows.lang \
	m6/evidence.lang m6/search.lang m6/select.lang m6/driver.lang m6/replay.lang
build/m6-driver.lang: $(M6_RUN)
	mkdir -p build
	cat $^ > $@

.PHONY: check-m6-errand
check-m6-errand: build/m6-driver.lang
	"$(ERRAND)" check --json $<
	"$(ERRAND)" fmt --check $<

M6_ADAPTER = src/m6/rust.c src/m6/scope.c src/m6/schedule.c src/m6/plan.c \
	src/m6/guest.c src/m6/readings.c src/m6/kernel.c src/store/hash.c src/m5/wire.c
M6_HEADERS = src/m6/m6.h src/m6/readings.h src/m1/rust.h src/m5/wire.h src/store/hash.h
M6_FIXTURE = test/fixtures/m6
M6_TEST_ARGS = $(M6_FIXTURE)/range.rs $(M6_FIXTURE)/Range.lean test/s14/sites.tsv \
	$(M6_FIXTURE)/calls $(M6_FIXTURE)/required.tsv $(M6_FIXTURE)/windows.tsv

build/m6: build/m1-vendor.o $(M6_ADAPTER) $(M6_HEADERS) src/m6/main.c
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(M6_ADAPTER) src/m6/main.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) $(M6_ADAPTER) src/m6/main.c build/m1-vendor.o -o $@

build/m6-test: build/m1-vendor.o $(M6_ADAPTER) $(M6_HEADERS) test/s14/adapter.c
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(M6_ADAPTER) test/s14/adapter.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) $(M6_ADAPTER) test/s14/adapter.c build/m1-vendor.o -o $@

.PHONY: check-s14 check-s14-sanitize
check-s14: build/m6-test build/m6
	build/m6-test $(M6_TEST_ARGS)

check-s14-sanitize: m1-config $(M6_ADAPTER) $(M6_HEADERS) test/s14/adapter.c src/m6/main.c
	mkdir -p build
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -c $(M1_TS)/src/lib.c -o build/m6-ts-lib.o
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -c $(M1_RUST)/parser.c -o build/m6-ts-parser.o
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -c $(M1_RUST)/scanner.c -o build/m6-ts-scanner.o
	$(CC) $(SANITIZE) $(M1_FLAGS) -o build/m6-sanitize test/s14/adapter.c $(M6_ADAPTER) build/m6-ts-lib.o build/m6-ts-parser.o build/m6-ts-scanner.o
	build/m6-sanitize $(M6_TEST_ARGS)
	$(CC) $(SANITIZE) $(M1_FLAGS) -o build/m6-cli-sanitize src/m6/main.c $(M6_ADAPTER) build/m6-ts-lib.o build/m6-ts-parser.o build/m6-ts-scanner.o
	{ printf '%s:' "$$(wc -c < $(M6_FIXTURE)/calls | tr -d ' ')"; cat $(M6_FIXTURE)/calls; \
	  printf '%s:' "$$(wc -c < $(M6_FIXTURE)/required.tsv | tr -d ' ')"; cat $(M6_FIXTURE)/required.tsv; \
	  printf '%s:' "$$(wc -c < $(M6_FIXTURE)/windows.tsv | tr -d ' ')"; cat $(M6_FIXTURE)/windows.tsv; } \
	  | build/m6-cli-sanitize request > build/m6-cli-sanitize.out
	test -s build/m6-cli-sanitize.out

ifneq ($(strip $(M1_VENDOR)),)
check: check-s14
check-sanitize: check-s14-sanitize
endif

# Exercise the same private indices through the guest checker.
M6_REFUSALS = $(patsubst test/s14/refuse/%.lang,build/m6-refuse-%.lang,$(wildcard test/s14/refuse/*.lang))
build/m6-refuse-%.lang: targets/range.lang test/s14/refuse/%.lang
	mkdir -p build
	cat $^ > $@

.PHONY: m6-refusals
m6-refusals: $(M6_REFUSALS)

build/m6-controls.lang: m1/run.lang test/s14/controls.lang
	mkdir -p build
	cat $^ > $@

.PHONY: check-m6-refusals check-m6-refusals-sanitize
check-m6-refusals: build/langc m6-refusals build/m6-controls.lang
	build/langc check targets/range.lang
	"$(ERRAND)" check --json build/m6-controls.lang
	"$(ERRAND)" fmt --check build/m6-controls.lang
	"$(ERRAND)" run build/m6-controls.lang controls6 "$(CURDIR)/build/langc" "$(CURDIR)/build"

check-m6-refusals-sanitize: check-roles-sanitize m6-refusals build/m6-controls.lang
	$(ROLE_SAN)/langc check targets/range.lang
	"$(ERRAND)" check --json build/m6-controls.lang
	"$(ERRAND)" fmt --check build/m6-controls.lang
	"$(ERRAND)" run build/m6-controls.lang controls6 "$(CURDIR)/$(ROLE_SAN)/langc" "$(CURDIR)/build"

check: check-m6-errand check-m6-refusals check-m6-wasm
check-wasm: check-m6-wasm
check-sanitize: check-m6-errand check-m6-refusals-sanitize
ifneq ($(strip $(M1_GRAPH)),)
check check-sanitize: check-m6-observer
endif

.PHONY: m6-tools m6-config m6-review check-m6-live check-m6-replay
m6-tools: check-s14 check-m6-observer check-m6-errand check-m6-refusals check-m6-wasm

M6_ARGS = "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M6_LEAN)" \
	"$(M6_OLEAN)" "$(WASMTIME)" "$(M6_OUT)"
m6-config:
	$(if $(filter /%,$(M1_VENDOR)),,$(error set M1_VENDOR to an absolute pinned vendor directory))
	$(if $(filter /%,$(M1_GRAPH)),,$(error set M1_GRAPH to an absolute pinned Rust graph checkout))
	$(if $(filter /%,$(HOME)),,$(error set HOME to an absolute directory))
	$(if $(filter /%,$(M6_LEAN)),,$(error set M6_LEAN to an absolute Lean toolchain root))
	$(if $(filter /%,$(M6_OLEAN)),,$(error set M6_OLEAN to an absolute compiled graph executable))
	$(if $(filter /%,$(WASMTIME)),,$(error set WASMTIME to an absolute Wasmtime executable))
	$(if $(filter /%,$(M6_OUT)),,$(error set M6_OUT to a fresh absolute path))

m6-review: m6-config m6-tools
	"$(ERRAND)" run build/m6-driver.lang review6 $(M6_ARGS)

# Review is a separate decision. Do not rebuild the tools after approval.
check-m6-live: m6-config
	$(if $(filter /%,$(M6_APPROVAL)),,$(error set M6_APPROVAL to an absolute reviewed file path))
	"$(ERRAND)" run build/m6-driver.lang runM6 $(M6_ARGS) "$(M6_APPROVAL)"

check-m6-replay: m6-config
	$(if $(filter /%,$(M6_APPROVAL)),,$(error set M6_APPROVAL to an absolute reviewed file path))
	$(if $(filter /%,$(M6_PRIOR)),,$(error set M6_PRIOR to an absolute first completed run path))
	"$(ERRAND)" run build/m6-driver.lang replayM6 $(M6_ARGS) "$(M6_APPROVAL)" "$(M6_PRIOR)"
