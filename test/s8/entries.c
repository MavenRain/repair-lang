/* Exercise the real compiler and byte readers before trying to prove.
   The guest and module are fresh outputs of this checkout. */
#include "proof/record.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *mode, *guest, *wasm, *entry, *frame; Verdict want; } Case;

#define SUM "scalar", "test/s8/scalar.lang", "build/s8-scalar.wasm", "checkedSum"
#define OPS "scalar", "test/s2/checked-ops.lang", "build/s8-ops.wasm"
#define ROLE "role", "build/repair.lang", "build/roles"
#define FRAME(s) "test/s8/input/" s ".txt"

static int exercise(char *exe, Case c) {
  Trace *t = calloc(1, sizeof *t);
  char *args[] = {exe, c.mode, NULL, c.guest, c.wasm, c.entry, c.frame};
  int actual, ok;
  if (!t) return 0;
  actual = record_trace(t, 7, args);
  ok = c.want == VERDICTS ? !actual :
       actual && t->claim.verdict == c.want && valid_trace(t) && t->tape.n;
  if (!ok) fprintf(stderr, "entry check failed on %s (accepted=%d)\n", c.entry, actual);
  discard_trace(t);
  return ok;
}

int main(int argc, char **argv) {
  static const Case cases[] = {
    {SUM, FRAME("sum"), RETURNED},
    {SUM, FRAME("overflow"), RETURNED},
    {OPS, "mulOr", FRAME("mul"), RETURNED},
    {OPS, "mixed", FRAME("mixed"), RETURNED},
    {OPS, "chooseSafe", FRAME("flag"), RETURNED},
    {ROLE, "search", FRAME("high"), MALFORMED},
    {ROLE, "search", FRAME("budget"), OUT_OF_BUDGET},
    {ROLE, "apply_check", FRAME("extraction"), NO_EXTRACTION},
    {ROLE, "replay", FRAME("ambiguous"), AMBIGUOUS},
    {ROLE, "replay", FRAME("stale"), STALE},
    {SUM, FRAME("false"), VERDICTS},
    {SUM, FRAME("mixed"), VERDICTS},
    {OPS, "checkedSum", FRAME("sum"), VERDICTS},
    {ROLE, "replay", FRAME("budget"), VERDICTS},
    {ROLE, "unknown", FRAME("high"), VERDICTS},
    {"scalar", "test/s8/scalar.lang", "build/s8-ops.wasm", "checkedSum", FRAME("sum"), VERDICTS},
    {"scalar", "test/s2/refuse/carry.lang", "build/s8-ops.wasm", "checkedSum", FRAME("sum"), VERDICTS}
  };
  unsigned i;
  if (argc != 1) return 2;
  for (i = 0; i < sizeof cases/sizeof cases[0]; ++i)
    if (!exercise(argv[0], cases[i])) return 1;
  return puts("Scalar and role recording checks passed. No proof status.") < 0 ||
         fflush(stdout) != 0;
}
