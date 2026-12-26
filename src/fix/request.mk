# fix-request writes the text that asks a model for a patch.
# It needs no parser and no database.
FIX_REQUEST = src/fix/request.c
FIX_REQUEST_TEST = test/fix/request.c
FIX_REQUEST_LINT = $(CC) $(CLANG_FLAGS) -Wall -Wextra -Wswitch-enum -Werror

.PHONY: lint-fix-request check-fix-request

build/fix-request: $(FIX_REQUEST) src/fix/secret.h
	mkdir -p build
	$(TCC) $(CFLAGS) -Wall -Werror -o $@ $(FIX_REQUEST)

build/fix-request-san: $(FIX_REQUEST) src/fix/secret.h
	mkdir -p build
	$(CC) $(SANITIZE) -o $@ $(FIX_REQUEST)

build/fix-request-test: $(FIX_REQUEST_TEST)
	mkdir -p build
	$(TCC) $(CFLAGS) -Wall -Werror -o $@ $(FIX_REQUEST_TEST)

lint-fix-request: $(FIX_REQUEST) $(FIX_REQUEST_TEST)
	$(FIX_REQUEST_LINT) $(FIX_REQUEST)
	$(FIX_REQUEST_LINT) $(FIX_REQUEST_TEST)

# The same test runs on the normal program and on the sanitizer build.
check-fix-request: build/fix-request-test build/fix-request build/fix-request-san lint-fix-request
	build/fix-request-test build/fix-request build/fix-request-work
	build/fix-request-test build/fix-request-san build/fix-request-work
