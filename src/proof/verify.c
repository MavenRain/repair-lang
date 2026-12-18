/* Public verification uses only three bounded byte strings. */
#include "proof/protocol.h"
#include <string.h>

typedef struct {
  Hasher hash;
  Commitments commitments;
  Coins coins;
  E fold[FOLDS];
  Verdict verdict;
} Check;

static int take(View *v, size_t n, const unsigned char **p) {
  if (v->n < n) return 0;
  *p = v->p;
  v->p += n;
  v->n -= n;
  return 1;
}

static int get_hash(View *v, Hash *b) {
  const unsigned char *src;
  if (!take(v, PIN_SIZE, &src)) return 0;
  memcpy(b->b, src, PIN_SIZE);
  return 1;
}

static int opening(Check *c, View *v, unsigned t, unsigned at, Pair *p) {
  unsigned w, n, i, j;
  const unsigned char *raw;
  Hash cur;
  if (t >= TREES) return 0;
  w = width(t);
  n = 1u << height(t);
  if (at >= n || !take(v, 8*w, &raw)) return 0;
  for (i = 0; i < 2; ++i)
    for (j = 0; j < w; ++j)
      if ((p->v[i][j] = get32(raw+4*(w*i+j))) >= P) return 0;
  if (t < FIRST_FOLD && !get_hash(v, &p->token)) return 0;
  if (!hash_pair(&c->hash, t, at, p, &cur)) return 0;
  for (i = at+n; i > 1; i >>= 1) {
    Hash sibling;
    if (!get_hash(v, &sibling)) return 0;
    if (!hash_node(&c->hash, t, i >> 1, (i&1) ? sibling : cur,
                   (i&1) ? cur : sibling, &cur)) return 0;
  }
  return !memcmp(cur.b, c->commitments.roots[t].b, PIN_SIZE);
}

static E element(const F *words) {
  E e;
  memcpy(e.v, words, sizeof e.v);
  return e;
}

static int initial_pair(Check *c, View *v, unsigned at, F x, E *both) {
  Pair fixed, wires, z, next;
  unsigned rotate = at + EXPAND, i;
  if (!opening(c, v, KEY_TREE, at, &fixed) ||
      !opening(c, v, WIRE_TREE, at, &wires) ||
      !opening(c, v, PERM_TREE, at, &z) ||
      !opening(c, v, PERM_TREE, rotate % (M/2), &next)) return 0;
  for (i = 0; i < 2; ++i) {
    Point p;
    memcpy(p.fixed, fixed.v[i], sizeof p.fixed);
    memcpy(p.wire, wires.v[i], sizeof p.wire);
    p.pad = element(wires.v[i]+WIRES);
    p.z = element(z.v[i]);
    p.next = element(next.v[i ^ (rotate >= M/2)]);
    both[i] = quotient_mix(&p, &c->coins, c->verdict, i ? P-x : x);
  }
  return 1;
}

static int consistency(Check *c, View *v, unsigned at) {
  E f[2], expected, last = embed(0);
  F x = times(GENERATOR, power(root(M), at)), inv = power(x, P-2);
  unsigned r;
  if (!initial_pair(c, v, at, x, f)) return 0;
  expected = fold_pair(f[0], f[1], c->fold[0], inv);
  for (r = 1; r < FOLDS; ++r) {
    Pair p;
    unsigned half = M >> (r+1);
    unsigned bit = at >= half;
    at %= half;
    x = times(x, x);
    inv = times(inv, inv);
    if (!opening(c, v, FIRST_FOLD+r-1, at, &p) ||
        !same(expected, element(p.v[bit]))) return 0;
    expected = fold_pair(expected, element(p.v[bit ^ 1u]), c->fold[r], inv);
  }
  x = times(x, x);
  for (r = LAST; r; --r) last = add(scale(last, x), c->commitments.last[r-1]);
  return same(expected, last);
}

static int inspect(Check *c, View claim, View v) {
  Commitments *m = &c->commitments;
  Hash state;
  Stream s;
  unsigned i;
  for (i = 1; i < TREES; ++i)
    if (!get_hash(&v, m->roots+i)) return 0;
  for (i = 0; i < LAST; ++i) {
    const unsigned char *p;
    if (!take(&v, 4*EXT, &p) || !get_ext(p, m->last+i)) return 0;
  }
  if (!initial(&c->hash, claim, m->roots[WIRE_TREE], &state, &c->coins) ||
      !mixing(&c->hash, &state, m->roots[PERM_TREE], &c->coins)) return 0;
  for (i = 0; i < FOLDS; ++i)
    if (!fold_coin(&c->hash, &state, i, m->roots[PERM_TREE+i], c->fold+i)) return 0;
  if (!positions(&c->hash, state, m->last, &s)) return 0;
  for (i = 0; i < QUERIES; ++i) {
    unsigned at;
    if (!query(&s, &at) || !consistency(c, &v, at)) return 0;
  }
  return v.n == 0;
}

int verify_execution(View pin, View claim, View proof, Verdict *result) {
  Check c;
  Claim statement;
  Suite suite;
  int ok;
  if (!proof.p || proof.n != proof_bytes() || proof.n > PROOF_CAP || !result ||
      !claim_type(pin, claim, &statement, &suite) || !hash_init(&c.hash, suite)) return 0;
  c.commitments.roots[0] = statement.field[INDEX];
  c.verdict = statement.verdict;
  ok = inspect(&c, claim, proof);
  hash_clear(&c.hash);
  if (ok) *result = c.verdict;
  return ok;
}
