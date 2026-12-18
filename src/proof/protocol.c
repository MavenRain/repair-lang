/* Shared statement, oracle layout and algebra. The verifier never calls
   the compiler, the trace evaluator or the prover. */
#include "proof/protocol.h"
#include <string.h>

unsigned width(unsigned tree) {
  return tree == KEY_TREE ? FIXED : tree == WIRE_TREE ? WIDTH : EXT;
}

unsigned layer(unsigned tree) {
  return tree < FIRST_FOLD ? 0 : tree - FIRST_FOLD + 1;
}

unsigned height(unsigned tree) {
  return LOG_LEAVES - layer(tree);
}

size_t proof_bytes(void) {
  size_t query_size = 0;
  unsigned t;
  for (t = 0; t < TREES; ++t) {
    size_t bytes = 8*width(t) + PIN_SIZE * (height(t) + (t < FIRST_FOLD));
    query_size += t == PERM_TREE ? 2*bytes : bytes;
  }
  return (TREES-1)*PIN_SIZE + 4*EXT*LAST + QUERIES*query_size;
}

int initial(Hasher *h, View claim, Hash wires, Hash *state, Coins *c) {
  View v[] = {claim, {wires.b, PIN_SIZE}};
  Stream s;
  return digest(h, "wires", v, 2, state) && stream_init(&s, h, *state, 1) &&
         challenge(&s, &c->beta) && challenge(&s, &c->gamma);
}

int mixing(Hasher *h, Hash *state, Hash perm, Coins *c) {
  View v[] = {{state->b, PIN_SIZE}, {perm.b, PIN_SIZE}};
  Stream s;
  unsigned i;
  if (!digest(h, "permutation", v, 2, state) || !stream_init(&s, h, *state, 2)) return 0;
  for (i = 0; i < MIXES; ++i)
    if (!challenge(&s, c->mix+i)) return 0;
  return 1;
}

int fold_coin(Hasher *h, Hash *state, unsigned round, Hash root_hash, E *coin) {
  unsigned char r[4];
  View v[] = {{state->b, PIN_SIZE}, {r, sizeof r}, {root_hash.b, PIN_SIZE}};
  Stream s;
  put32(r, round);
  return digest(h, "FRI fold", v, 3, state) && stream_init(&s, h, *state, 3) &&
         challenge(&s, coin);
}

int positions(Hasher *h, Hash state, const E *last, Stream *s) {
  Hash seed;
  unsigned char raw[LAST*EXT*4];
  View v[] = {{state.b, PIN_SIZE}, {raw, sizeof raw}};
  unsigned i;
  for (i = 0; i < LAST; ++i) put_ext(raw+4*EXT*i, last[i]);
  return digest(h, "queries", v, 2, &seed) && stream_init(s, h, seed, 4);
}

void identities(F x, F *ids) {
  ids[0] = x;
  ids[1] = times(x, GENERATOR);
  ids[2] = times(ids[1], GENERATOR);
}

E product(const F *w, const F *tags, const Coins *c) {
  E a = add(add(scale(c->beta, tags[0]), c->gamma), embed(w[0]));
  E b = add(add(scale(c->beta, tags[1]), c->gamma), embed(w[1]));
  E d = add(add(scale(c->beta, tags[2]), c->gamma), embed(w[2]));
  return mul(mul(a, b), d);
}

/* The uncommitted first FRI oracle is a function of earlier oracles.
   Independent low and shifted coefficients enforce the smaller bounds.
   The last four coefficients check gate, copy, initial and public values. */
E quotient_mix(const Point *p, const Coins *c, Verdict verdict, F x) {
  const F *q = p->fixed, *w = p->wire;
  const E *a = c->mix + 2*COLS;
  F ids[3], inv, start, shift = power(x, D-DEG);
  F gate = plus(plus(times(w[0], q[QL]), times(w[1], q[QR])),
                plus(times(times(w[0], w[1]), q[QM]), plus(times(w[2], q[QO]), q[QC])));
  E z = p->pad, perm, anchor;
  unsigned j;
  identities(x, ids);
  perm = sub(mul(p->z, product(w, ids, c)), mul(p->next, product(w, q+SIG_A, c)));
  inv = power(minus(power(x, N), 1), P-2);
  start = power(minus(x, 1), P-2);
  for (j = 0; j < FIXED+WIRES; ++j) {
    E k = add(c->mix[2*j], scale(c->mix[2*j+1], shift));
    z = add(z, scale(k, j < FIXED ? q[j] : w[j-FIXED]));
  }
  z = add(z, mul(p->z, add(c->mix[2*j], scale(c->mix[2*j+1], shift))));
  z = add(z, scale(add(scale(a[0], gate), mul(a[1], perm)), inv));
  anchor = add(mul(a[2], sub(p->z, embed(1))), scale(a[3], minus(w[0], (F)verdict)));
  return add(z, scale(anchor, start));
}

E fold_pair(E a, E b, E coin, F inv_x) {
  E even = add(a, b);
  E odd = scale(sub(a, b), inv_x);
  return scale(add(even, mul(coin, odd)), (P+1u)/2u);
}
