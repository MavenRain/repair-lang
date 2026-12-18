# The admission laws share the existing search definitions.
GUEST_GOOD += build/located.lang
build/located.lang: examples/search.lang targets/locate.lang
	mkdir -p build
	cat $^ > $@

check-guests check-roundtrip check-sanitize: build/located.lang
M2_CORE = src/m2/index.c src/m2/graph.c src/m2/issue.c src/m2/embed.c src/m2/rank.c src/m2/report.c src/m2/wire.c
M2_CODE = $(M2_CORE) $(M1_SOURCE)
M2_TEST = test/s10/controls.c

.PHONY: m2-tools check-s10 check-s10-sanitize
m2-tools: m1-tools $(M2_CORE) src/m2/main.c src/m2/locate.h
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(M2_CORE) src/m2/main.c $(M2_TEST)
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m2 src/m2/main.c $(M2_CODE) build/m1-vendor.o -lm

check-s10: build/langc build/located.lang m2-tools
	build/langc check build/located.lang
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m2-controls $(M2_TEST) $(M2_CODE) build/m1-vendor.o -lm
	build/m2-controls

check-s10-sanitize: m1-config
	mkdir -p build
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -o build/m2-controls-san $(M2_TEST) $(M2_CODE) $(M1_LIB) -lm
	build/m2-controls-san

ifneq ($(strip $(M1_VENDOR)),)
check: check-s10
check-sanitize: check-s10-sanitize
endif

.PHONY: m2-driver check-m2-errand
m2-driver:
	$(if $(strip $(M1_GRAPH)),,$(error set M1_GRAPH to the pinned graph checkout))
	mkdir -p build
	cat "$(M1_GRAPH)/theory/graph.lang" m1/run.lang m2/run.lang > build/m2-driver.lang

check-m2-errand: m2-driver
	"$(ERRAND)" check --json build/m2-driver.lang
	"$(ERRAND)" fmt --check build/m2-driver.lang

.PHONY: check-m2-link m2-compare check-m2-compare
m2-compare: m2-driver
	cat build/m2-driver.lang test/s10/compare.lang > build/m2-compare.lang

check-m2-compare: m2-compare
	"$(ERRAND)" check --json build/m2-compare.lang
	"$(ERRAND)" fmt --check build/m2-compare.lang

check-m2-link: check-m2-compare
	$(if $(strip $(M2_OUT)),,$(error set M2_OUT to the completed M2 route))
	$(if $(strip $(S7_OUT)),,$(error set S7_OUT to a completed compiled run))
	$(if $(strip $(S6_OUT)),,$(error set S6_OUT to a completed reference run))
	"$(ERRAND)" run build/m2-compare.lang confirm "$(M2_OUT)" "$(S7_OUT)" "$(S6_OUT)"

.PHONY: m2-encode check-m2-encode
m2-encode: m2-driver
	cat build/m2-driver.lang m2/encode.lang > build/m2-encode.lang

check-m2-encode: m2-encode
	"$(ERRAND)" check --json build/m2-encode.lang
	"$(ERRAND)" fmt --check build/m2-encode.lang

.PHONY: m2-survey check-m2-survey
m2-survey: m2-driver
	cat build/m2-driver.lang test/s10/survey.lang > build/m2-survey.lang

check-m2-survey: m2-survey
	"$(ERRAND)" check --json build/m2-survey.lang
	"$(ERRAND)" fmt --check build/m2-survey.lang

build/m2-recall: test/s10/recall.c src/store/hash.c src/m2/locate.h src/m1/rust.h src/store/hash.h
	mkdir -p build
	$(CC) $(CLANG_FLAGS) test/s10/recall.c src/store/hash.c
	$(TCC) $(CFLAGS) -o $@ test/s10/recall.c src/store/hash.c

.PHONY: check-m2-live check-m2-recall
check-m2-live: check-s10 check-m2-errand check-m2-encode check-m2-survey
	$(if $(strip $(M2_OUT)),,$(error set M2_OUT to a fresh absolute path))
	"$(ERRAND)" run build/m2-survey.lang survey "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M2_OUT)" $(if $(M2_TABLES),"$(M2_TABLES)")

check-m2-recall: build/m2-recall
	$(if $(strip $(M2_OUT)),,$(error set M2_OUT to a completed survey))
	build/m2-recall "$(CURDIR)" "$(M2_OUT)"

# These checks need the sibling graph sources. They do not run Charon.
ifneq ($(strip $(M1_GRAPH)),)
check check-sanitize: check-m2-errand check-m2-survey check-m2-encode check-m2-compare
endif

check: build/m2-recall

.PHONY: check-m2-cases
check-m2-cases: check-s10 check-m2-errand check-m2-survey
	$(if $(strip $(M2_OUT)),,$(error set M2_OUT to a fresh absolute path))
	"$(ERRAND)" run build/m2-survey.lang exercise "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M2_OUT)"
