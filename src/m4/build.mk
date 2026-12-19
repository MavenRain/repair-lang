# The checker and store see the same requirement definitions.
GUEST_GOOD += build/requirements.lang
build/requirements.lang: targets/requirements.lang test/s12/laws.lang
	mkdir -p build
	cat $^ > $@

check-guests check-roundtrip check-sanitize: build/requirements.lang

M4_CORE = src/m4/wire.c src/m4/extract.c src/m4/measure.c src/m4/terms.c
M4_CODE = $(M4_CORE) $(M2_CODE)
M4_TEST = test/s12/controls.c

.PHONY: m4-tools check-s12 check-s12-sanitize
m4-tools: m1-tools $(M4_CORE) src/m4/main.c src/m4/spec.h src/m4/internal.h
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(M4_CORE) src/m4/main.c $(M4_TEST)
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m4 src/m4/main.c $(M4_CODE) build/m1-vendor.o -lm

check-s12: build/langc build/requirements.lang m4-tools check-m4-tests
	build/langc check build/requirements.lang
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m4-controls $(M4_TEST) $(M4_CODE) build/m1-vendor.o -lm
	build/m4-controls
	build/m4-controls terms > build/m4-terms.lang
	build/m4-controls repaired > build/m4-input.lang
	build/m4-controls old > build/m4-base.lang
	cat targets/requirements.lang build/m4-terms.lang build/m4-input.lang m4/regression.lang > build/m4-repaired.lang
	cat targets/requirements.lang build/m4-terms.lang build/m4-base.lang m4/regression.lang > build/m4-regression.lang
	build/langc check build/m4-repaired.lang
	cat build/m4-repaired.lang test/s12/refuse.lang > build/m4-wrong-revision.lang
	"$(ERRAND)" run build/m4-tests.lang issueTests "$(CURDIR)"

check-s12-sanitize: m1-config
	mkdir -p build
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -o build/m4-controls-san $(M4_TEST) $(M4_CODE) $(M1_LIB) -lm
	build/m4-controls-san

ifneq ($(strip $(M1_VENDOR)),)
check: check-s12
check-sanitize: check-s12-sanitize
endif

.PHONY: m4-observer check-m4-observer
m4-observer:
	$(if $(strip $(M1_GRAPH)),,$(error set M1_GRAPH to the pinned graph checkout))
	mkdir -p build
	cat "$(M1_GRAPH)/theory/graph.lang" "$(M1_GRAPH)/theory/types.lang" "$(M1_GRAPH)/theory/decode.lang" "$(M1_GRAPH)/theory/frame.lang" "$(M1_GRAPH)/theory/semantics.lang" m1/observe.lang m1/bind.lang m4/observe.lang > build/m4-observer.lang

check-m4-observer: m4-observer
	"$(ERRAND)" check --json build/m4-observer.lang
	"$(ERRAND)" fmt --check build/m4-observer.lang

ifneq ($(strip $(M1_GRAPH)),)
check check-sanitize: check-m4-observer
endif

.PHONY: m4-review check-m4-review
m4-review:
	mkdir -p build
	cat m1/run.lang m4/review.lang > build/m4-review.lang

check-m4-review: m4-review
	"$(ERRAND)" check --json build/m4-review.lang
	"$(ERRAND)" fmt --check build/m4-review.lang

check check-sanitize: check-m4-review

.PHONY: m4-driver check-m4-errand check-m4-live
m4-driver:
	mkdir -p build
	cat m1/run.lang m4/review.lang m4/run.lang > build/m4-driver.lang

check-m4-errand: m4-driver
	"$(ERRAND)" check --json build/m4-driver.lang
	"$(ERRAND)" fmt --check build/m4-driver.lang

check check-sanitize: check-m4-errand

M4_CASE ?= $(CURDIR)/test/s12
check-m4-live: check-s12 check-m4-errand check-m4-observer
	$(if $(strip $(M4_OUT)),,$(error set M4_OUT to a fresh absolute path))
	"$(ERRAND)" run build/m4-driver.lang checkIssue "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M4_CASE)" "$(M4_OUT)"

.PHONY: m4-tests check-m4-tests check-m4-link
m4-tests: m4-driver
	cat build/m4-driver.lang test/s11/replay.lang test/s12/replay.lang > build/m4-tests.lang

check-m4-tests: m4-tests
	"$(ERRAND)" check --json build/m4-tests.lang
	"$(ERRAND)" fmt --check build/m4-tests.lang

check check-sanitize: check-m4-tests

check-m4-link: check-m4-tests
	$(if $(strip $(M4_OUT)),,$(error set M4_OUT to a completed M4 run))
	$(if $(strip $(S7_OUT)),,$(error set S7_OUT to a completed compiled run))
	$(if $(strip $(S6_OUT)),,$(error set S6_OUT to a completed reference run))
	"$(ERRAND)" run build/m4-tests.lang linkIssue "$(M4_OUT)" "$(S7_OUT)" "$(S6_OUT)"
