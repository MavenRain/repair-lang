# Typed pattern laws share the guest definitions used by the loader.
GUEST_GOOD += build/mined.lang
build/mined.lang: targets/mine.lang test/s11/laws.lang
	mkdir -p build
	cat $^ > $@

check-guests check-roundtrip check-sanitize: build/mined.lang

build/mine-run.lang: m1/run.lang m3/run.lang
	mkdir -p build
	cat $^ > $@

build/mine-test.lang: build/mine-run.lang test/s11/replay.lang
	cat $^ > $@

M3_CORE = src/m3/data.c src/m3/syntax.c src/m3/hunks.c src/m3/align.c src/m3/scope.c \
	src/m3/pattern.c src/m3/history.c src/m3/baseline.c src/m3/site.c \
	src/m3/apply.c src/m3/record.c src/m3/terms.c src/m3/check.c src/m3/wire.c
M3_CODE = $(M3_CORE) $(M1_SOURCE) $(FRONT) $(TARGET) build/shared.c
M3_TEST = test/s11/controls.c test/s11/packet.c

build/mine.inc: targets/mine.lang gen/embed.c
	mkdir -p build
	$(TCC) -run gen/embed.c $< $@

.PHONY: m3-tools check-s11 check-s11-sanitize
m3-tools: m1-tools build/mine.inc $(wildcard src/m3/*.h)
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(M3_CODE) src/m3/main.c $(M3_TEST)
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m3 src/m3/main.c $(M3_CODE) build/m1-vendor.o

check-s11: m3-tools build/mined.lang build/langc
	build/langc check build/mined.lang
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o build/m3-controls $(M3_TEST) $(M3_CODE) build/m1-vendor.o
	build/m3-controls

check-s11-sanitize: m1-config build/mine.inc build/shared.c
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -o build/m3-sanitize $(M3_TEST) $(M3_CODE) $(M1_LIB)
	build/m3-sanitize

ifneq ($(strip $(M1_VENDOR)),)
check: check-s11
check-sanitize: check-s11-sanitize
endif

.PHONY: check-m3-errand check-m3-live check-m3-link
check-m3-errand: build/mine-run.lang build/mine-test.lang
	"$(ERRAND)" check --json build/mine-run.lang
	"$(ERRAND)" fmt --check build/mine-run.lang
	"$(ERRAND)" check --json build/mine-test.lang
	"$(ERRAND)" fmt --check build/mine-test.lang

check check-sanitize: check-m3-errand

# Freeze both independent training runs before exposing either target.
check-m3-live: check-s11 check-m3-errand
	$(if $(strip $(M1_GRAPH)),,$(error set M1_GRAPH to the proof driver checkout))
	$(if $(strip $(M3_GIT)),,$(error set M3_GIT to a local history checkout))
	$(if $(filter /%,$(M3_OUT)),,$(error set M3_OUT to a fresh absolute path))
	mkdir -m 700 "$(M3_OUT)"
	"$(ERRAND)" run build/mine-run.lang mineHistory "$(CURDIR)" "$(M3_GIT)" "$(CURDIR)/m3/history.txt" "$(M3_OUT)/training"
	"$(ERRAND)" run build/mine-run.lang mineHistory "$(CURDIR)" "$(M3_GIT)" "$(CURDIR)/m3/history.txt" "$(M3_OUT)/remined"
	"$(ERRAND)" run build/mine-run.lang transferHistory "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M3_OUT)/training" "$(CURDIR)/test/s11/history.freeze" "$(M3_OUT)/first"
	"$(ERRAND)" run build/mine-run.lang transferHistory "$(CURDIR)" "$(M1_GRAPH)" "$(HOME)" "$(M1_VENDOR)" "$(M3_OUT)/remined" "$(CURDIR)/test/s11/history.freeze" "$(M3_OUT)/replay"
	"$(ERRAND)" run build/mine-test.lang repeatHistory "$(M3_OUT)"

check-m3-link: check-m3-errand
	$(if $(strip $(M3_OUT)),,$(error set M3_OUT to a completed M3 run))
	$(if $(strip $(S7_OUT)),,$(error set S7_OUT to a completed compiled run))
	$(if $(strip $(S6_OUT)),,$(error set S6_OUT to a completed reference run))
	"$(ERRAND)" run build/mine-test.lang linkHistory "$(M3_OUT)" "$(S7_OUT)" "$(S6_OUT)"
