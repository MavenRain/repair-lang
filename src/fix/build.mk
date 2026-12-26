# The fix command: rank definitions, write a request, bind the answer.
# The three tools are C programs. The driver fix/run.lang joins them.
#   make M1_VENDOR=DIR check-fix
include src/fix/locate.mk
include src/fix/request.mk
include src/fix/bind.mk

FIX_TOOLS = build/fix-locate build/fix-request build/fix-bind
FIX_LANGC ?= langc
FIX_E2E_WORK ?= $(CURDIR)/build/fix-e2e-work
# A gate runs in a different directory. Resolve a relative path before changing it.
FIX_E2E_LANGC = $(if $(findstring /,$(FIX_LANGC)),$(abspath $(FIX_LANGC)),$(FIX_LANGC))

.PHONY: fix-tools check-fix-lang check-fix-e2e check-fix
fix-tools: $(FIX_TOOLS)

check-fix-lang:
	"$(FIX_LANGC)" check fix/run.lang
	"$(FIX_LANGC)" check test/fix/e2e.lang

# The test makes FIX_E2E_WORK and refuses a directory that exists.
# Only the default directory is removed before the run.
check-fix-e2e: fix-tools
ifeq ($(FIX_E2E_WORK),$(CURDIR)/build/fix-e2e-work)
	rm -rf build/fix-e2e-work
endif
	"$(FIX_LANGC)" run test/fix/e2e.lang main "$(CURDIR)/build" "$(FIX_E2E_WORK)" "$(FIX_E2E_LANGC)"

check-fix: lint-fix-locate lint-fix-request lint-fix-bind check-fix-lang check-fix-locate check-fix-request check-fix-bind check-fix-e2e
	@echo "check-fix: lint, unit tests, langc check and end-to-end test passed"
