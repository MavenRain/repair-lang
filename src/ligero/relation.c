/* One column of the three affine Ligero tests. */
#include "ligero/internal.h"

size_t ligero_bytes(void) { return LG_BYTES; }

/* The tags for block i at X are w^i X times 1, g, g^2. The
   coefficient at each pole is the incoming value minus the outgoing
   value. Combine fractions without dividing at an opened column. */
LgRatio lg_ratio(const LgMessage *line, F tag, E pole) {
  LgRatio r;
  unsigned j;
  r.num = embed(0);
  r.den = embed(1);
  for (j = 0; j < WIRES; ++j) {
    F sigma = line->fixed[SIG_A+j];
    F a = times(line->wire[j], minus(sigma, tag));
    E d = mul(sub(pole, embed(tag)), sub(pole, embed(sigma)));
    r.num = add(mul(r.num, d), scale(r.den, a));
    r.den = mul(r.den, d);
    tag = times(tag, GENERATOR);
  }
  return r;
}

static F gate_value(const LgMessage *r) {
  const F *q = r->fixed;
  F a = r->wire[0], b = r->wire[1], c = r->wire[2];
  F l = plus(times(a, q[QL]), times(b, q[QR]));
  F m = plus(times(times(a, b), q[QM]), times(c, q[QO]));
  return plus(plus(l, m), q[QC]);
}

/* Sum of X^i for i in [0,LG_PACK). On message points this is
   LG_PACK at one and zero at every other point. */
static F first_slot(F x) {
  unsigned i;
  F y = 1;
  for (i = 1; i < LG_PACK; i <<= 1) {
    y = times(y, plus(1, x));
    x = times(x, x);
  }
  return y;
}

LgCheck lg_column(const LgColumn *p, const LgCoins *coins, Verdict verdict, F x) {
  LgCheck result;
  unsigned i, j, k = 0;
  F tag = x, omega = root(N);
  F edge = times(first_slot(x), minus(p->line[0].wire[0], (F)verdict));
  E total = embed(0);
  result.code = p->pad_code;
  result.zero = add(p->pad_zero, scale(coins->verdict, edge));
  for (i = 0; i < LG_ROWS; ++i) {
    const LgMessage *r = p->line+i;
    LgRatio fraction = lg_ratio(r, tag, coins->pole);
    E error = sub(mul(p->ratio[i], fraction.den), fraction.num);
    for (j = 0; j < FIXED; ++j)
      result.code = add(result.code, scale(coins->code[k++], r->fixed[j]));
    for (j = 0; j < WIRES; ++j)
      result.code = add(result.code, scale(coins->code[k++], r->wire[j]));
    result.code = add(result.code, mul(coins->code[k++], p->ratio[i]));
    result.zero = add(result.zero, scale(coins->gate[i], gate_value(r)));
    result.zero = add(result.zero, mul(coins->copy[i], error));
    total = add(total, p->ratio[i]);
    tag = times(tag, omega);
  }
  result.sum = add(p->pad_sum, mul(coins->sum, total));
  return result;
}

/* Three coefficient vectors, in ascending order. The sum on the
   message subgroup is its size times the constant of the remainder. */
int lg_terminal(const E *answer) {
  unsigned i, j;
  E s = embed(0);
  if (!answer) return 0;
  for (i = 0; i < LG_K; i += LG_PACK) s = add(s, answer[LG_K+i]);
  if (!same(s, embed(0))) return 0;
  for (i = 0; i < LG_PACK; ++i) {
    s = embed(0);
    for (j = i; j < LG_BOUND; j += LG_PACK)
      s = add(s, answer[2*LG_K+j]);
    if (!same(s, embed(0))) return 0;
  }
  return 1;
}
