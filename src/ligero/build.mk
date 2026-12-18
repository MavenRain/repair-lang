# The calibration binary cannot emit a production transcript.
LG_HEADERS = $(S8_HEADERS) $(ROLE_HEADERS) $(HEADERS) src/ligero/build.mk $(wildcard src/ligero/*.h)
LG_PUBLIC = src/ligero/hash.c src/ligero/relation.c
LG_VERIFY = $(LG_PUBLIC) src/ligero/verify.c $(S8_PUBLIC)
LG_SCAN = src/roles/scan.c src/notrap.c
LG_INDEXER = $(LG_PUBLIC) src/ligero/table.c src/ligero/index.c src/ligero/tape.c src/ligero/search.c
LG_PRIVATE = $(LG_INDEXER) $(LG_SCAN) src/ligero/witness.c $(S8_ORACLE)
LG_PROVE = $(LG_PRIVATE) src/ligero/prove.c
LG_COST = test/s9/cost.c $(LG_PROVE) src/ligero/verify.c

build/s9-cost: $(LG_HEADERS) $(LG_COST)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) -DLG_CALIBRATION $(LG_COST)
	$(S8_TCC) -DLG_CALIBRATION -o $@ $(LG_COST) $(S8_LIBS)

LG_RECORD = $(LG_INDEXER) src/ligero/record.c src/proof/recorder.c
LG_ARGUMENTS = test/s9/arguments.c $(LG_PRIVATE) src/ligero/verify.c
LG_CHECK = $(LG_INDEXER) src/ligero/record.c src/ligero/verify.c
LG_AUDIT = $(LG_CHECK) $(LG_SCAN) $(S8_ORACLE) src/proof/issue.c
LG_PAIR = test/s9/paired.c $(LG_AUDIT) src/proof/verify.c
LG_COMPARE = test/s8/independent.c $(LG_AUDIT)
LG_READ = test/s9/reads.c $(filter-out src/proof/read.c,$(S8_PUBLIC))
LG_CHECK_HEADERS = $(LG_HEADERS) test/s8/checked.h
LG_FILES = $(LG_PROVE) src/ligero/prover.c src/ligero/record.c src/ligero/verify.c \
           src/ligero/verifier.c test/s9/controls.c

.PHONY: s9-tools check-s9 check-s9-sanitize
s9-tools: s8-tools build/s9-record build/s9-prove build/s9-verify build/s9-controls
s9-tools: build/s9-paired build/s9-compare build/s9-reads build/s8-reads

build/s9-paired: $(LG_CHECK_HEADERS) $(LG_PAIR)
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_PAIR) $(S8_LIBS)

build/s9-compare: $(LG_CHECK_HEADERS) $(LG_COMPARE)
	mkdir -p build
	$(S8_TCC) -DS9_LIGERO -o $@ $(LG_COMPARE) $(S8_LIBS)

build/s8-reads: $(LG_HEADERS) $(LG_READ) src/proof/read.c src/proof/verifier.c src/proof/verify.c
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_READ) src/proof/verify.c $(S8_LIBS)

build/s9-reads: $(LG_HEADERS) $(LG_READ) src/proof/read.c src/ligero/verifier.c $(LG_VERIFY)
	mkdir -p build
	$(S8_TCC) -DS9_LIGERO -o $@ $(LG_READ) $(LG_PUBLIC) src/ligero/verify.c $(S8_LIBS)

build/s9-record: $(LG_HEADERS) $(S8_INPUTS) $(LG_RECORD) $(S8_RECORD)
	$(S8_TCC) -DS9_LIGERO -o $@ $(LG_RECORD) $(S8_RECORD) $(S8_LIBS)

build/s9-prove: $(LG_HEADERS) $(LG_PROVE) src/ligero/prover.c
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_PROVE) src/ligero/prover.c $(S8_LIBS)

build/s9-verify: $(LG_HEADERS) $(LG_VERIFY) src/ligero/verifier.c
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_VERIFY) src/ligero/verifier.c $(S8_LIBS)

build/s9-controls: $(LG_HEADERS) $(LG_VERIFY) test/s9/controls.c
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_VERIFY) test/s9/controls.c $(S8_LIBS)

build/s9-arguments: $(LG_HEADERS) $(LG_ARGUMENTS) src/ligero/prove.c
	mkdir -p build
	$(S8_TCC) -o $@ $(LG_ARGUMENTS) $(S8_LIBS)

check-s9: s9-tools build/s9-arguments build/s9-cost
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) -DS9_LIGERO $(LG_FILES) src/proof/recorder.c test/s9/arguments.c
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) -DS9_LIGERO test/s9/paired.c test/s9/reads.c test/s8/independent.c
	build/s9-arguments

check-s9-sanitize: $(S8_INPUTS)
	$(S8_SAN) -o build/s9-paired-san $(LG_PAIR) $(S8_LIBS)
	$(S8_SAN) -DS9_LIGERO -o build/s9-compare-san $(LG_COMPARE) $(S8_LIBS)
	$(S8_SAN) -o build/s8-reads-san $(LG_READ) src/proof/verify.c $(S8_LIBS)
	$(S8_SAN) -DS9_LIGERO -o build/s9-reads-san $(LG_READ) $(LG_PUBLIC) src/ligero/verify.c $(S8_LIBS)
	$(S8_SAN) -DS9_LIGERO -o build/s9-record-san $(LG_RECORD) $(S8_RECORD) $(S8_LIBS)
	$(S8_SAN) -o build/s9-prove-san $(LG_PROVE) src/ligero/prover.c $(S8_LIBS)
	$(S8_SAN) -o build/s9-verify-san $(LG_VERIFY) src/ligero/verifier.c $(S8_LIBS)
	$(S8_SAN) -o build/s9-controls-san $(LG_VERIFY) test/s9/controls.c $(S8_LIBS)
	$(S8_SAN) -o build/s9-arguments-san $(LG_ARGUMENTS) $(S8_LIBS)
	build/s9-arguments-san

check: check-s9
check-sanitize: check-s9-sanitize

# Compile against the same checked recorder and vendor objects. The
# independent comparisons never start a search or write the input set.
LG_LIVE = $(S8_SEARCH) $(LG_RECORD)
LG_REFUSALS = test/s8/records.c $(filter-out src/proof/exchange.c,$(S8_SEARCH)) $(LG_CHECK)
LG_FLAGS = $(M1_FLAGS) -DS8_M1 -DS9_LIGERO

build/s9-record-live: build/s8-record-live $(LG_CHECK_HEADERS) $(LG_LIVE)
	$(CC) $(CLANG_FLAGS) $(S8_INCLUDES) $(LG_FLAGS) $(LG_LIVE) test/s8/records.c
	$(S8_TCC) $(LG_FLAGS) -o $@ $(LG_LIVE) build/s8-vendor.o $(S8_LIBS)

build/s9-refusals: build/s9-record-live $(LG_REFUSALS)
	$(S8_TCC) $(LG_FLAGS) -o $@ $(LG_REFUSALS) build/s8-vendor.o $(S8_LIBS)

build/s9-record-live-san: build/s8-record-live-san $(LG_CHECK_HEADERS) $(LG_LIVE) $(LG_REFUSALS)
	$(S8_SAN) $(LG_FLAGS) -o $@ $(LG_LIVE) $(S8_VENDOR_OBJ) $(S8_LIBS)
	$(S8_SAN) $(LG_FLAGS) -o build/s9-refusals-san $(LG_REFUSALS) $(S8_VENDOR_OBJ) $(S8_LIBS)

ifneq ($(strip $(M1_VENDOR)),)
check: build/s9-refusals
check-sanitize: build/s9-record-live-san
endif
