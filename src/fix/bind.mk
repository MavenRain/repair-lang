# The fix-bind tool and its tests.
#   make M1_VENDOR=DIR check-fix-bind
FIX_BIND = src/fix/bind.c src/store/hash.c
FIX_BIND_TEST = test/fix/bind.c src/store/hash.c
FIX_BIND_HEADERS = src/fix/secret.h src/m1/rust.h src/store/hash.h
FIX_BIND_SANITIZE ?= address,undefined

.PHONY: lint-fix-bind check-fix-bind check-fix-bind-sanitize
lint-fix-bind: m1-config
	$(CC) $(CLANG_FLAGS) $(M1_FLAGS) $(FIX_BIND) test/fix/bind.c

build/fix-bind: $(FIX_BIND) $(FIX_BIND_HEADERS) build/m1-vendor.o
	mkdir -p build
	$(TCC) $(CFLAGS) $(M1_FLAGS) -o $@ $(FIX_BIND) build/m1-vendor.o

build/fix-bind-test: $(FIX_BIND_TEST) src/store/hash.h
	mkdir -p build
	$(TCC) $(CFLAGS) -D_DARWIN_C_SOURCE -o $@ $(FIX_BIND_TEST)

# The first run uses a tool that does nothing. The tests must refuse it.
check-fix-bind: lint-fix-bind build/fix-bind build/fix-bind-test
	rm -rf build/fix-bind-work
	mkdir -p build/fix-bind-work/red build/fix-bind-work/green
	build/fix-bind-test /usr/bin/true build/fix-bind-work/red > build/fix-bind-work/red.log; test $$? -eq 1
	tail -n 1 build/fix-bind-work/red.log
	build/fix-bind-test build/fix-bind build/fix-bind-work/green

check-fix-bind-sanitize: m1-config build/fix-bind-test
	rm -rf build/fix-bind-san-work
	mkdir -p build/fix-bind-san-work
	$(CC) -std=c99 -O1 -Isrc $(M1_FLAGS) -fsanitize=$(FIX_BIND_SANITIZE) -fno-sanitize-recover=undefined -o build/fix-bind-san $(FIX_BIND) $(M1_LIB)
	build/fix-bind-test build/fix-bind-san build/fix-bind-san-work
