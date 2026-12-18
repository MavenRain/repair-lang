/* The comparison is against unsigned C arithmetic, even in a dead arm. */
#include "proof/word.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check(Trace *t, uint64_t a, uint64_t b) {
  static const IrOp ops[] = { IR_OP_ADD, IR_OP_SUB, IR_OP_MUL, IR_OP_EQ, IR_OP_LE,
                              IR_OP_ADD_CARRY, IR_OP_DIV, IR_OP_MOD };
  uint64_t want[] = {a+b, a < b ? 0 : a-b, a*b, a == b, a <= b,
                     a > UINT64_MAX-b, b ? a/b : a, b ? a%b : 0};
  size_t k;
  for (k = 0; k < sizeof ops / sizeof ops[0]; ++k) {
    Builder build;
    ScalarWord x, y, z;
    memset(t, 0, sizeof *t);
    if (!start(&build, t)) return 0;
    x = constant_word(&build, a);
    y = constant_word(&build, b);
    z = arithmetic(&build, ops[k], x, y);
    if (!finish(&build, build.zero) || reading(&build, z) != want[k]) {
      fprintf(stderr, "scalar mismatch at op %u\n", (unsigned)ops[k]);
      return 0;
    }
  }
  return 1;
}

int main(void) {
  const uint64_t values[] = {0,1,2,255,256,65537,UINT32_MAX,UINT64_C(1)<<63,UINT64_MAX-1,UINT64_MAX};
  unsigned i, j;
  Trace *t = calloc(1, sizeof *t);
  int ok = t != NULL;
  for (i = 0; ok && i < 10; ++i)
    for (j = 0; ok && j < 10; ++j) ok = check(t, values[i], values[j]);
  discard_trace(t);
  if (!ok) return 1;
  return puts("800 scalar arithmetic comparisons passed") < 0 ||
         fflush(stdout) != 0;
}
