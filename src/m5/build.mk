GUEST_GOOD += build/evaluate.lang
build/evaluate.lang: targets/mine.lang targets/requirements.lang targets/evaluate.lang m5/observe.lang m5/endpoints.lang test/s13/laws.lang m5/scoring.lang test/s13/scoring.lang
	mkdir -p build
	cat $^ > $@

check-guests check-roundtrip check-sanitize: build/evaluate.lang

build/m5-driver.lang: m1/run.lang m3/run.lang m5/run.lang m5/trial.lang
	mkdir -p build
	cat $^ > $@

M5_WIRE = src/m5/wire.c src/store/hash.c
M5_AUDIT = src/m5/census.c src/m5/issues.c src/m5/history.c src/m5/audit.c $(M5_WIRE)
M5_HEADERS = $(wildcard src/m5/*.h) src/store/hash.h
build/m5-intake: src/m5/intake.c $(M5_AUDIT) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) src/m5/intake.c $(M5_AUDIT)
	$(TCC) $(CFLAGS) -o $@ src/m5/intake.c $(M5_AUDIT) $(SQLITE_LIBS)

build/m5-snapshot: src/m5/snap.c src/m5/history.c $(M5_WIRE) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) src/m5/snap.c src/m5/history.c $(M5_WIRE)
	$(TCC) $(CFLAGS) -o $@ src/m5/snap.c src/m5/history.c $(M5_WIRE)

build/m5-select: src/m5/select.c $(M5_WIRE) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) src/m5/select.c $(M5_WIRE)
	$(TCC) $(CFLAGS) -o $@ src/m5/select.c $(M5_WIRE)

build/m5-forecast: src/m5/predict.c src/m5/forecast.c $(M5_WIRE) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) src/m5/predict.c src/m5/forecast.c $(M5_WIRE)
	$(TCC) $(CFLAGS) -o $@ src/m5/predict.c src/m5/forecast.c $(M5_WIRE)

M5_RANKS = src/m5/files.c src/m5/shapes.c src/m5/summary.c src/m5/strata.c src/m5/overlap.c src/m5/census.c $(M5_WIRE)
M5_GRADE = src/m5/grade.c $(M5_RANKS)
M5_GRADE_TEST = test/s13/grade.c src/m5/issues.c $(M5_RANKS)
build/m5-grade-controls: $(M5_GRADE_TEST) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) $(M5_GRADE_TEST)
	$(TCC) $(CFLAGS) -o $@ $(M5_GRADE_TEST) $(SQLITE_LIBS)

build/m5-grade: $(M5_GRADE) $(M5_HEADERS)
	mkdir -p build
	$(CC) $(CLANG_FLAGS) $(M5_GRADE)
	$(TCC) $(CFLAGS) -o $@ $(M5_GRADE) $(SQLITE_LIBS)

.PHONY: m5-tools
m5-tools: m3-tools build/m5-intake build/m5-snapshot build/m5-select build/m5-forecast build/m5-grade
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) src/m5/derive.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m5-derive src/m5/derive.c src/m5/wire.c $(M3_CODE) build/m1-vendor.o -lm
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) src/m5/walk.c src/m5/freeze.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m5-freeze src/m5/freeze.c src/m5/walk.c src/m5/wire.c $(M3_CODE) build/m1-vendor.o -lm
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) src/m5/evaluate.c src/m5/experiment.c test/s13/controls.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m5-evaluate src/m5/evaluate.c $(M5_SEARCH) build/m1-vendor.o -lm
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) src/m5/sites.c src/m5/coverage.c
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m5-coverage src/m5/coverage.c src/m5/sites.c src/m5/walk.c src/m5/wire.c $(M3_CODE) build/m1-vendor.o -lm

M5_SEARCH = src/m5/experiment.c src/m5/walk.c src/m5/wire.c $(M3_CODE)
M5_TEST = test/s13/controls.c src/m5/history.c src/m5/sites.c src/m5/forecast.c $(M5_SEARCH)

build/m5-laws.lang: targets/mine.lang targets/requirements.lang targets/evaluate.lang m5/observe.lang m5/endpoints.lang
	mkdir -p build
	cat $^ > $@

.PHONY: check-s13 check-s13-sanitize check-m5-errand
check-s13: build/langc build/evaluate.lang build/m5-laws.lang m5-tools check-m5-grade-controls
	build/langc check build/evaluate.lang
	build/langc check build/m5-laws.lang
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m5-controls $(M5_TEST) build/m1-vendor.o -lm
	build/m5-controls

check-s13-sanitize: m1-config build/mine.inc build/shared.c build/search.inc check-m5-grade-sanitize
	mkdir -p build
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -o build/m5-controls-san $(M5_TEST) $(M1_LIB) -lm
	build/m5-controls-san

.PHONY: check-m5-grade-controls check-m5-grade-sanitize
check-m5-grade-controls: build/m5-grade-controls
	build/m5-grade-controls

check-m5-grade-sanitize:
	mkdir -p build
	$(CC) $(SANITIZE) -o build/m5-grade-controls-san $(M5_GRADE_TEST) $(SQLITE_LIBS)
	build/m5-grade-controls-san

M5_ENTRIES = driver native replay coverage grade results
.PHONY: $(addprefix check-m5-,$(M5_ENTRIES))
check-m5-errand: $(addprefix check-m5-,$(M5_ENTRIES))
$(addprefix check-m5-,$(M5_ENTRIES)): check-m5-%: build/m5-%.lang
	"$(ERRAND)" check --json $<
	"$(ERRAND)" fmt --check $<

ifneq ($(strip $(M1_VENDOR)),)
check: check-s13
check-sanitize: check-s13-sanitize
endif

check check-sanitize: check-m5-errand
check: check-m5-grade-controls
check-sanitize: check-m5-grade-sanitize

build/m5-native.lang: build/m5-driver.lang test/s13/native.lang
	cat $^ > $@

build/m5-replay.lang: build/m5-driver.lang test/s13/replay.lang
	cat $^ > $@

build/m5-coverage.lang: build/m5-driver.lang m5/coverage.lang
	cat $^ > $@

build/m5-grade.lang: build/m5-driver.lang m5/grade.lang m5/panels.lang
	cat $^ > $@

build/m5-results.lang: build/m5-native.lang test/s13/replay.lang test/s13/results.lang
	cat $^ > $@
