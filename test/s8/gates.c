#include "proof/trace.h"
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "trace check failed at %d\n", __LINE__); return 0; } } while (0)

static int exercise(Trace *t, Trace *copy, Buffer *buf) {
  Builder b;
  Wire a, c, x, y, z;
  REQUIRE(start(&b, t));
  a = fixed_wire(&b, 100);
  c = fixed_wire(&b, P-2);
  x = multiply(&b, a, c);
  y = linear(&b, x, 1, a, 2, 0);
  z = choose(&b, equal_wire(&b, y, b.zero), a, c);
  assert_value(&b, z, 100);
  assert_value(&b, is_value(&b, c, P-1), 0);
  REQUIRE(finish(&b, fixed_wire(&b, RETURNED)));
  REQUIRE(valid_trace(t) && encode_trace(t, buf));
  REQUIRE(!decode_trace((View){buf->p, buf->n-1}, copy));
  REQUIRE(decode_trace((View){buf->p, buf->n}, copy) && valid_trace(copy));
  copy->values[x.id]++;
  REQUIRE(!valid_trace(copy));
  copy->values[x.id]--;
  copy->rows[1].id[0] = copy->used;
  REQUIRE(!valid_trace(copy));
  t->claim.verdict = AMBIGUOUS;
  REQUIRE(!valid_trace(t));
  return 1;
}

int main(void) {
  Trace *t = calloc(1, sizeof *t), *copy = calloc(1, sizeof *copy);
  Buffer data = {0};
  int ok = t && copy && exercise(t, copy, &data);
  discard_trace(t);
  discard_trace(copy);
  free(data.p);
  if (!ok) return 1;
  return puts("trace arithmetic, copy, verdict and encoding controls passed") < 0 ||
         fflush(stdout) != 0;
}
