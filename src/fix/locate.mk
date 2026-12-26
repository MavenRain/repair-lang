# Rank the definitions of a work tree for one issue.
#   make M1_VENDOR=DIR check-fix-locate
FIX_LOCATE = src/fix/locate.c
FIX_LOCATE_TEST = test/fix/locate.c
FIX_LOCATE_SAN ?= undefined

.PHONY: lint-fix-locate check-fix-locate check-fix-locate-sanitize run-fix-locate
lint-fix-locate: m1-config $(FIX_LOCATE) $(FIX_LOCATE_TEST)
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(FIX_LOCATE)
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(FIX_LOCATE_TEST)

build/fix-locate: $(FIX_LOCATE) src/fix/secret.h src/fix/locate.mk build/m1-vendor.o
	mkdir -p build
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o $@ $(FIX_LOCATE) build/m1-vendor.o -lm

build/fix-locate-test: $(FIX_LOCATE_TEST) src/fix/locate.mk
	mkdir -p build
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o $@ $(FIX_LOCATE_TEST) -lm

check-fix-locate: lint-fix-locate build/fix-locate build/fix-locate-test
	build/fix-locate-test build/fix-locate build/fix-locate-work

# Set FIX_LOCATE_SAN=address,undefined to add the address checks.
check-fix-locate-sanitize: m1-config build/fix-locate-test
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=$(FIX_LOCATE_SAN) -fno-sanitize-recover=undefined -o build/fix-locate-san $(FIX_LOCATE) $(M1_LIB) -lm
	build/fix-locate-test build/fix-locate-san build/fix-locate-san-work

# Rank one real tree. FIX_TREE is its absolute path, FIX_ISSUE a text file.
run-fix-locate: build/fix-locate
	$(if $(strip $(FIX_TREE)),,$(error set FIX_TREE to the absolute path of a git work tree))
	$(if $(strip $(FIX_ISSUE)),,$(error set FIX_ISSUE to the absolute path of an issue text))
	git -C "$(FIX_TREE)" -c core.quotePath=false ls-files > build/fix-locate.paths
	build/fix-locate "$(FIX_TREE)" build/fix-locate.paths "$(FIX_ISSUE)"
