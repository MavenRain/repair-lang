# Invoke separately after synthesis. The caller selects the exact source pair.
unexport LEAN_PATH
GOALS := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),independent-files)

ifeq ($(strip $(FRESH)),)
$(error set FRESH to a fresh absolute path)
endif
ifneq ($(words $(FRESH)),1)
$(error FRESH must be a single absolute path without whitespace)
endif
ifeq ($(filter /%,$(FRESH)),)
$(error set FRESH to an absolute path starting with /)
endif
ifneq ($(filter independent-files independent-rust independent-lean,$(GOALS)),)
ifeq ($(strip $(PAIR)),)
$(error set PAIR to the source directory)
endif
endif
ifneq ($(filter independent-rust independent-harness,$(GOALS)),)
ifeq ($(strip $(RUSTC)),)
$(error set RUSTC to the pinned rustc executable)
endif
endif
ifneq ($(filter independent-lean independent-locate independent-harness,$(GOALS)),)
ifeq ($(strip $(LEAN)),)
$(error set LEAN to the pinned lean executable)
endif
endif
ifneq ($(filter independent-locate,$(GOALS)),)
ifeq ($(strip $(M6_LEAN)),)
$(error set M6_LEAN to the Lean toolchain root)
endif
ifeq ($(strip $(M6_OLEAN)),)
$(error set M6_OLEAN to the compiled graph executable)
endif
endif

.PHONY: independent-files independent-rust independent-lean
independent-files:
	mkdir -m 700 "$(FRESH)"
	cp "$(PAIR)/range.rs" "$(FRESH)/range.rs"
	cp test/s14/Independent.rs "$(FRESH)/Independent.rs"
	cat "$(PAIR)/Range.lean" test/s14/Independent.lean > "$(FRESH)/Check.lean"

independent-rust: independent-files
	"$(RUSTC)" --edition=2021 --crate-name independent -C overflow-checks=on -D warnings --test "$(FRESH)/Independent.rs" -o "$(FRESH)/independent"
	"$(FRESH)/independent" --test-threads=1

independent-lean: independent-files
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true -R "$(FRESH)" "$(FRESH)/Check.lean" > "$(FRESH)/lean.stdout" 2> "$(FRESH)/lean.stderr"
	printf "%s\n" "'Independent.byCount' depends on axioms: [propext, Classical.choice, Quot.sound]" > "$(FRESH)/lean.want"
	cmp "$(FRESH)/lean.stdout" "$(FRESH)/lean.want"
	test ! -s "$(FRESH)/lean.stderr"

.PHONY: independent-locate
independent-locate:
	mkdir -m 700 "$(FRESH)"
	cp test/fixtures/m6/Range.lean "$(FRESH)/Range.lean"
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true -R "$(FRESH)" -o "$(FRESH)/Range.olean" "$(FRESH)/Range.lean"
	"$(M6_OLEAN)" --root "$(FRESH)" --symbols-tsv --internal-refs-only "$(FRESH)/Range.olean" > "$(FRESH)/graph.tsv"
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true --run test/s14/Bindings.lean "$(LEAN)" "$(M6_LEAN)" "$(CURDIR)/m6/Locate.lean" "$(FRESH)"

# Original-source harness unit tests. Keep the imports local to this target.
.PHONY: independent-harness
independent-harness: export LEAN_PATH := $(FRESH)
independent-harness:
	mkdir -m 700 "$(FRESH)"
	cp test/fixtures/m6/range.rs "$(FRESH)/counter.rs"
	cp test/fixtures/m6/calls test/fixtures/m6/Harness.rs "$(FRESH)"
	"$(RUSTC)" --edition=2021 --crate-name harness -C overflow-checks=on -D warnings --test "$(FRESH)/Harness.rs" -o "$(FRESH)/harness"
	"$(FRESH)/harness" --test-threads=1
	cp test/fixtures/m6/Range.lean test/fixtures/m6/Harness.lean test/s14/Visit.lean "$(FRESH)"
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true -R "$(FRESH)" -o "$(FRESH)/Range.olean" "$(FRESH)/Range.lean"
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true -R "$(FRESH)" -o "$(FRESH)/Harness.olean" "$(FRESH)/Harness.lean"
	"$(LEAN)" -j1 -M 2048 -t 0 -DwarningAsError=true -R "$(FRESH)" "$(FRESH)/Visit.lean"
