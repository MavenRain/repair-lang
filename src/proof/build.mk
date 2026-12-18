# The verifier links only the public protocol, file reader and hash library.
OPENSSL_PREFIX ?= $(firstword $(wildcard /opt/homebrew/opt/openssl@3 /usr/local/opt/openssl@3 /usr))
S8_INCLUDES = -Ibuild -I$(OPENSSL_PREFIX)/include
S8_LIBS = -L$(OPENSSL_PREFIX)/lib -lcrypto
S8_HEADERS = Makefile src/proof/build.mk $(wildcard src/proof/*.h)
S8_PUBLIC = src/proof/field.c src/proof/hash.c src/proof/protocol.c src/proof/read.c
S8_VERIFY = $(S8_PUBLIC) src/proof/verify.c
S8_TRACE = $(S8_PUBLIC) src/proof/io.c src/proof/gates.c src/proof/trace.c
S8_ORACLE = $(S8_TRACE) src/proof/oracle.c src/proof/random.c
S8_PROVE = $(S8_ORACLE) src/proof/prove.c
S8_RECORD = $(S8_ORACLE) src/proof/issue.c src/proof/record.c src/proof/word.c \
            src/proof/scalar.c src/proof/roles.c $(FRONT) $(TARGET) src/store/hash.c \
            $(filter-out src/roles/driver.c,$(ROLE_SOURCE)) build/domain.c
S8_INPUTS = $(S8_HEADERS) $(HEADERS) $(ROLE_INPUTS) build/roles-execution.inc
S8_SEARCH = $(S8_RECORD) src/proof/bundle.c src/proof/exchange.c src/proof/attempt.c \
            src/proof/search.c src/proof/tools.c src/m1/parse.c src/m1/rust.c
S8_TCC = $(TCC) $(CFLAGS) $(S8_INCLUDES)
S8_SAN = $(CC) $(SANITIZE) $(S8_INCLUDES)
S8_FINAL = test/s8/final.c $(S8_ORACLE) src/proof/verify.c

.PHONY: s8-tools check-s8 check-s8-sanitize check-s8-live
s8-tools: build/s8-record build/s8-prove build/s8-verify

build/s8-record: $(S8_INPUTS) $(S8_RECORD) src/proof/recorder.c
	$(S8_TCC) -o $@ $(S8_RECORD) src/proof/recorder.c $(S8_LIBS)

build/s8-prove: $(S8_HEADERS) $(S8_PROVE) src/proof/prover.c
	mkdir -p build
	$(S8_TCC) -o $@ $(S8_PROVE) src/proof/prover.c $(S8_LIBS)

build/s8-verify: $(S8_HEADERS) $(S8_VERIFY) src/proof/verifier.c
	mkdir -p build
	$(S8_TCC) -o $@ $(S8_VERIFY) src/proof/verifier.c $(S8_LIBS)

build/s8-controls: $(S8_HEADERS) $(S8_VERIFY) test/s8/controls.c
	mkdir -p build
	$(S8_TCC) -o $@ test/s8/controls.c $(S8_VERIFY) $(S8_LIBS)

S8_COMPARE = test/s8/independent.c $(S8_ORACLE) src/proof/issue.c src/proof/verify.c
build/s8-compare: $(S8_HEADERS) $(S8_COMPARE) test/s8/checked.h
	mkdir -p build
	$(S8_TCC) -o $@ $(S8_COMPARE) $(S8_LIBS)

.PHONY: check-s8-compare
check-s8-compare: build/s8-compare
	$(if $(filter /%,$(S8_OUT)),,$(error set S8_OUT to a completed private S8 run))
	$(if $(filter /%,$(ENGINE_OUT)),,$(error set ENGINE_OUT to an independent engine run))
	$(if $(filter /%,$(REFERENCE_OUT)),,$(error set REFERENCE_OUT to an independent reference run))
	build/s8-compare "$(S8_OUT)" "$(ENGINE_OUT)" "$(REFERENCE_OUT)"

# Test domains are separate. Calibration never selects the production suite.
build/s8-cost: $(S8_HEADERS) $(S8_PROVE) src/proof/verify.c test/s8/cost.c
	mkdir -p build
	$(S8_TCC) -DS8_CALIBRATION -o $@ test/s8/cost.c $(S8_PROVE) src/proof/verify.c $(S8_LIBS)

build/s8-final: $(S8_HEADERS) $(S8_FINAL) src/proof/prove.c
	mkdir -p build
	$(S8_TCC) -o $@ $(S8_FINAL) $(S8_LIBS)

build/s8-scalar.wasm: build/langc test/s8/scalar.lang
	build/langc build test/s8/scalar.lang -o $@

build/s8-ops.wasm: build/langc test/s2/checked-ops.lang
	build/langc build test/s2/checked-ops.lang -o $@

S8_TEST_INPUTS = roles build/s8-scalar.wasm build/s8-ops.wasm
check-s8: s8-tools $(S8_TEST_INPUTS) build/s8-controls build/s8-final build/s8-cost build/s8-compare
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) $(S8_RECORD) src/proof/recorder.c src/proof/prove.c src/proof/prover.c src/proof/verify.c src/proof/verifier.c test/s8/controls.c
	$(S8_TCC) -o build/s8-field test/s8/field.c src/proof/field.c
	$(S8_TCC) -DS8_CALIBRATION -o build/s8-protocol test/s8/protocol.c $(S8_PUBLIC) $(S8_LIBS)
	$(S8_TCC) -o build/s8-gates test/s8/gates.c $(S8_TRACE) $(S8_LIBS)
	$(S8_TCC) -o build/s8-words test/s8/words.c src/proof/word.c $(S8_TRACE) $(S8_LIBS)
	$(S8_TCC) -o build/s8-entries test/s8/entries.c $(S8_RECORD) $(S8_LIBS)
	build/s8-field
	build/s8-protocol
	build/s8-gates
	build/s8-words
	build/s8-entries
	build/s8-final

check-s8-sanitize: $(S8_TEST_INPUTS) $(S8_INPUTS)
	$(S8_SAN) -o build/s8-compare-san $(S8_COMPARE) $(S8_LIBS)
	$(S8_SAN) -o build/s8-field-san test/s8/field.c src/proof/field.c
	$(S8_SAN) -DS8_CALIBRATION -o build/s8-protocol-san test/s8/protocol.c $(S8_PUBLIC) $(S8_LIBS)
	$(S8_SAN) -o build/s8-gates-san test/s8/gates.c $(S8_TRACE) $(S8_LIBS)
	$(S8_SAN) -o build/s8-words-san test/s8/words.c src/proof/word.c $(S8_TRACE) $(S8_LIBS)
	$(S8_SAN) -o build/s8-entries-san test/s8/entries.c $(S8_RECORD) $(S8_LIBS)
	$(S8_SAN) -o build/s8-final-san $(S8_FINAL) $(S8_LIBS)
	build/s8-field-san
	build/s8-protocol-san
	build/s8-gates-san
	build/s8-words-san
	build/s8-entries-san
	build/s8-final-san

# Read a completed bundle after the independent search. Never start search
# with a recording, a proof, a selected operation or expected observations.
S8_REFUSALS = test/s8/records.c $(filter-out src/proof/exchange.c,$(S8_SEARCH)) src/proof/verify.c
build/s8-record-live: m1-config $(S8_INPUTS) $(M1_HEADERS) $(S8_SEARCH) src/proof/recorder.c
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) $(M1_FLAGS) -DS8_M1 $(S8_SEARCH) src/proof/recorder.c test/s8/records.c
	$(TCC) -std=c99 $(M1_FLAGS) -r -o build/s8-vendor.o $(M1_LIB)
	$(S8_TCC) $(M1_FLAGS) -DS8_M1 -o $@ $(S8_SEARCH) src/proof/recorder.c build/s8-vendor.o $(S8_LIBS)

build/s8-refusals: build/s8-record-live $(S8_REFUSALS) test/s8/checked.h
	$(S8_TCC) $(M1_FLAGS) -DS8_M1 -o $@ $(S8_REFUSALS) build/s8-vendor.o $(S8_LIBS)

# Match check-m1-sanitize for vendor code. Keep all warnings on project code.
S8_VENDOR_SAN = $(CC) -std=c99 -O1 $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined
S8_VENDOR_OBJ = build/s8-ts.o build/s8-rust.o build/s8-scan.o
build/s8-record-live-san: m1-config $(S8_INPUTS) $(M1_HEADERS) $(S8_SEARCH) src/proof/recorder.c
	$(S8_VENDOR_SAN) -c $(M1_TS)/src/lib.c -o build/s8-ts.o
	$(S8_VENDOR_SAN) -c $(M1_RUST)/parser.c -o build/s8-rust.o
	$(S8_VENDOR_SAN) -c $(M1_RUST)/scanner.c -o build/s8-scan.o
	$(S8_SAN) $(M1_FLAGS) -DS8_M1 -o $@ $(S8_SEARCH) src/proof/recorder.c $(S8_VENDOR_OBJ) $(S8_LIBS)
	$(S8_SAN) $(M1_FLAGS) -DS8_M1 -o build/s8-refusals-san $(S8_REFUSALS) $(S8_VENDOR_OBJ) $(S8_LIBS)

S8_LIVE_ARGS = search "$(S8_OUT)" build/repair.lang build/roles "$(M1_OUT)"
S8_CHECK_ARGS = "$(S8_OUT)/pin" "$(S8_OUT)/claim" "$(S8_OUT)/proof"
check-s8-live: build/s8-refusals build/s8-prove build/s8-verify build/s8-controls
	$(if $(filter /%,$(M1_OUT)),,$(error set M1_OUT to a completed absolute S7 run))
	$(if $(filter /%,$(S8_OUT)),,$(error set S8_OUT to a fresh absolute directory))
	build/s8-record-live $(S8_LIVE_ARGS)
	build/s8-record-live --replay $(S8_LIVE_ARGS)
	build/s8-prove "$(S8_OUT)" "$(S8_OUT)/proof"
	build/s8-verify $(S8_CHECK_ARGS)
	build/s8-controls $(S8_CHECK_ARGS)
	build/s8-refusals "$(S8_OUT)" "$(M1_OUT)" build/repair.lang build/roles

check: check-s8
check-sanitize: check-s8-sanitize
ifneq ($(strip $(M1_VENDOR)),)
check: build/s8-refusals
check-sanitize: build/s8-record-live-san
endif
