/* One row enforces L*a + R*b + M*a*b + O*c + K = 0.
   Equal wire numbers must also agree across rows. */
#include "proof/trace.h"
#include <string.h>

static F relation(const Gate *g, F a, F b, F c) {
  F x = plus(times(a, g->q[QL]), times(b, g->q[QR]));
  F y = plus(times(times(a, b), g->q[QM]), times(c, g->q[QO]));
  return plus(plus(x, y), g->q[QC]);
}

F value(const Builder *b, Wire x) {
  return b->ok && x.id < b->t->used ? b->t->values[x.id] : 0;
}

static void gate(Builder *b, Wire a, Wire d, Wire c, F l, F r, F m, F o, F k) {
  Gate g = {{a.id, d.id, c.id}, {l, r, m, o, k}};
  if (!b->ok) return;
  if (b->t->count >= N || a.id >= b->t->used || d.id >= b->t->used ||
      c.id >= b->t->used || l >= P || r >= P || m >= P || o >= P || k >= P ||
      relation(&g, value(b, a), value(b, d), value(b, c))) {
    b->ok = 0;
    return;
  }
  b->t->rows[b->t->count++] = g;
}

Wire given(Builder *b, F x) {
  Wire w = {0};
  if (!b->ok || b->t->used >= MAX_VALUES || x >= P) {
    b->ok = 0;
    return w;
  }
  w.id = b->t->used++;
  b->t->values[w.id] = x;
  return w;
}

void assert_value(Builder *b, Wire w, F x) {
  if (x >= P) b->ok = 0;
  if (b->ok) gate(b, w, b->zero, b->zero, 1, 0, 0, 0, minus(0, x));
}

Wire fixed_wire(Builder *b, F x) {
  Wire w = given(b, x);
  assert_value(b, w, x);
  return w;
}

void assert_wire(Builder *b, Wire x, Wire y) {
  gate(b, x, y, b->zero, 1, P-1, 0, 0, 0);
}

Wire linear(Builder *b, Wire x, F l, Wire y, F r, F k) {
  Wire w;
  if (l >= P || r >= P || k >= P) b->ok = 0;
  w = given(b, plus(plus(times(l, value(b, x)), times(r, value(b, y))), k));
  gate(b, x, y, w, l, r, 0, P-1, k);
  return w;
}

Wire multiply(Builder *b, Wire x, Wire y) {
  Wire z = given(b, times(value(b, x), value(b, y)));
  gate(b, x, y, z, 0, 0, 1, P-1, 0);
  return z;
}

Wire bit_wire(Builder *b, F v) {
  Wire bit = given(b, v);
  gate(b, bit, bit, b->zero, P-1, 0, 1, 0, 0);
  return bit;
}

Wire is_value(Builder *b, Wire a, F v) {
  Wire inv, eq;
  F x;
  if (v >= P) {
    b->ok = 0;
    return b->zero;
  }
  x = minus(value(b, a), v);
  inv = given(b, power(x, P-2));
  eq = given(b, x == 0);
  gate(b, a, inv, eq, 0, minus(0, v), 1, 1, P-1);
  gate(b, a, eq, b->zero, 0, minus(0, v), 1, 0, 0);
  return eq;
}

Wire equal_wire(Builder *b, Wire a, Wire c) {
  Wire d = linear(b, a, 1, c, P-1, 0);
  return is_value(b, d, 0);
}

/* Callers supply a bit from equality, a checked decomposition or a guard. */
Wire choose(Builder *b, Wire bit, Wire yes, Wire no) {
  Wire d = linear(b, yes, 1, no, P-1, 0);
  Wire t = multiply(b, bit, d);
  return linear(b, t, 1, no, 1, 0);
}

int start(Builder *b, Trace *t) {
  if (!b || !t || t->count || t->used) return 0;
  memset(b, 0, sizeof *b);
  b->ok = 1;
  b->t = t;
  t->count = 1;
  b->zero = fixed_wire(b, 0);
  b->one = fixed_wire(b, 1);
  return b->ok;
}

int finish(Builder *b, Wire verdict) {
  if (!b || !b->ok || verdict.id >= b->t->used || value(b, verdict) >= VERDICTS) return 0;
  b->t->rows[0].id[0] = verdict.id;
  b->t->claim.verdict = (Verdict)value(b, verdict);
  return valid_trace(b->t);
}

int valid_trace(const Trace *t) {
  unsigned i, j;
  if (!t || t->count < 3 || t->count > N || !t->used || t->used > MAX_VALUES ||
      (unsigned)t->claim.verdict >= VERDICTS || t->values[0] ||
      t->tape.n > TAPE_LIMIT || (t->tape.n && !t->tape.p)) return 0;
  for (i = 0; i < t->used; ++i) if (t->values[i] >= P) return 0;
  for (i = 0; i < t->count; ++i) {
    const Gate *g = t->rows+i;
    for (j = 0; j < 3; ++j) if (g->id[j] >= t->used) return 0;
    for (j = 0; j < 5; ++j) if (g->q[j] >= P) return 0;
    if (relation(g, t->values[g->id[0]], t->values[g->id[1]], t->values[g->id[2]])) return 0;
  }
  return t->values[t->rows[0].id[0]] == (F)t->claim.verdict;
}
