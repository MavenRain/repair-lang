/* Masked low-degree extensions and a binary FRI proof. */
#include "proof/oracle.h"
#include <stdlib.h>
#include <string.h>

static int witness(Proving *p, const Trace *t, Hash seed) {
  Oracle *o = p->oracle + WIRE_TREE;
  Stream s;
  unsigned i, j;
  if (!oracle_new(o, WIRE_TREE)) return 0;
  for (i = 0; i < t->count; ++i)
    for (j = 0; j < WIRES; ++j)
      o->data[j*M+i] = t->values[t->rows[i].id[j]];
  if (!mask_columns(p->hash, o, seed, WIRES) ||
      !stream_init(&s, p->hash, seed, 20)) return 0;
  /* Independent uniform degree < D polynomial over the challenge field.
     Its commitment precedes all batching and folding challenges. */
  for (j = 0; j < EXT; ++j) {
    F *a = o->data + M*(WIRES+j);
    for (i = 0; i < D; ++i)
      if (!sample(&s, a+i)) return 0;
    if (!transform(a, M, 0)) return 0;
  }
  return commit(p->hash, o, seed, &p->commitments.roots[WIRE_TREE]);
}

/* A single inversion for the running product, including the closing edge. */
static int ratios(Proving *p, const Trace *t, F *q, E *den, E *prefix, E *num) {
  F x = 1, omega = root(N);
  E inv, z = embed(1);
  unsigned i, j;
  if (!fixed_rows(t, q, N)) return 0;
  prefix[0] = z;
  for (i = 0; i < N; ++i) {
    F w[3], tag[3], sigma[3];
    identities(x, tag);
    for (j = 0; j < WIRES; ++j) {
      w[j] = i < t->count ? t->values[t->rows[i].id[j]] : 0;
      sigma[j] = q[(SIG_A+j)*N+i];
    }
    num[i] = product(w, tag, &p->coins);
    den[i] = product(w, sigma, &p->coins);
    prefix[i+1] = mul(prefix[i], den[i]);
    x = times(x, omega);
  }
  if (!inverse(prefix[N], &inv)) return 0;
  for (i = N; i > 0; --i) {
    num[i-1] = mul(num[i-1], mul(inv, prefix[i-1]));
    inv = mul(inv, den[i-1]);
  }
  for (i = 0; i < N; ++i) {
    store_element(p->oracle+PERM_TREE, i, 0, z);
    z = mul(z, num[i]);
  }
  return same(z, embed(1));
}

static int permutation(Proving *p, const Trace *t, Hash seed) {
  Oracle *o = p->oracle + PERM_TREE;
  F *q = calloc(FIXED*N, sizeof *q);
  E *tmp = calloc(3*N+1, sizeof *tmp);
  int ok = q && tmp && oracle_new(o, PERM_TREE) &&
           ratios(p, t, q, tmp, tmp+N, tmp+2*N+1);
  free(tmp);
  free(q);
  return ok && mask_columns(p->hash, o, seed, EXT) &&
         commit(p->hash, o, seed, p->commitments.roots+PERM_TREE);
}

static E combined(const Proving *p, Verdict v, unsigned i, F x) {
  const Oracle *key = p->oracle+KEY_TREE, *w = p->oracle+WIRE_TREE;
  const Oracle *z = p->oracle+PERM_TREE;
  Point row;
  unsigned j;
  for (j = 0; j < FIXED; ++j) row.fixed[j] = key->data[M*j+i];
  for (j = 0; j < WIRES; ++j) row.wire[j] = w->data[M*j+i];
  row.pad = load_element(w, i, WIRES);
  row.z = load_element(z, i, 0);
  row.next = load_element(z, (i+EXPAND) % M, 0);
  return quotient_mix(&row, &p->coins, v, x);
}

enum { FINAL_DOMAIN = M >> FOLDS };

/* Do the final degree check here too. Never truncate a bad polynomial. */
static int terminal(const E *evaluations, F shift, E *last) {
  unsigned i, j;
  F a[FINAL_DOMAIN], inv = power(shift, P-2);
  for (j = 0; j < EXT; ++j) {
    F x = 1;
    for (i = 0; i < FINAL_DOMAIN; ++i) a[i] = evaluations[i].v[j];
    if (!transform(a, FINAL_DOMAIN, 1)) return 0;
    for (i = 0; i < LAST; ++i) {
      last[i].v[j] = times(a[i], x);
      x = times(x, inv);
    }
    for (; i < FINAL_DOMAIN; ++i) if (a[i]) return 0;
  }
  return 1;
}

static int fri(Proving *p, Verdict verdict) {
  unsigned r;
  F shift = GENERATOR;
  E tail[FINAL_DOMAIN];
  Hash empty = {{0}};
  for (r = 0; r < FOLDS; ++r) {
    unsigned i, n = M >> r;
    F x = shift, xi = power(x, P-2);
    F w = root(n), wi = power(w, P-2);
    E coin;
    Oracle *to = r+1 < FOLDS ? p->oracle+FIRST_FOLD+r : NULL;
    if (!fold_coin(p->hash, &p->state, r, p->commitments.roots[PERM_TREE+r], &coin) ||
        (to && !oracle_new(to, FIRST_FOLD+r))) return 0;
    for (i = 0; i < n/2; ++i) {
      E left, right, e;
      if (r == 0) {
        left = combined(p, verdict, i, x);
        right = combined(p, verdict, i+n/2, P-x);
      } else {
        const Oracle *from = p->oracle+FIRST_FOLD+r-1;
        left = load_element(from, i, 0);
        right = load_element(from, i+n/2, 0);
      }
      e = fold_pair(left, right, coin, xi);
      if (to) store_element(to, i, 0, e);
      else tail[i] = e;
      x = times(x, w);
      xi = times(xi, wi);
    }
    if (to && !commit(p->hash, to, empty, p->commitments.roots+FIRST_FOLD+r)) return 0;
    shift = times(shift, shift);
  }
  return terminal(tail, shift, p->commitments.last);
}

typedef struct { unsigned char *p; size_t n; } Space;

static int send_hash(Space *dst, const Hash *x) {
  if (dst->n < PIN_SIZE) return 0;
  memcpy(dst->p, x->b, PIN_SIZE);
  dst->p += PIN_SIZE;
  dst->n -= PIN_SIZE;
  return 1;
}

static int show(Proving *p, Space *dst, unsigned t, unsigned at) {
  Oracle *o = p->oracle+t;
  unsigned i, j, w = width(t);
  Pair pair;
  if (!pair_at(p->hash, o, at, &pair) || dst->n < 8*w) return 0;
  for (i = 0; i < 2; ++i)
    for (j = 0; j < w; ++j) put32(dst->p+4*(w*i+j), pair.v[i][j]);
  dst->n -= 8*w;
  dst->p += 8*w;
  if (t < FIRST_FOLD && !send_hash(dst, &pair.token)) return 0;
  for (i = o->n/2+at; i > 1; i >>= 1)
    if (!send_hash(dst, o->tree+(i ^ 1u))) return 0;
  return 1;
}

static int send_proof(Proving *p, Space dst) {
  Stream s;
  Commitments *m = &p->commitments;
  unsigned i;
  for (i = 1; i < TREES; ++i)
    if (!send_hash(&dst, m->roots+i)) return 0;
  for (i = 0; i < LAST; ++i) {
    if (dst.n < 4*EXT) return 0;
    put_ext(dst.p, m->last[i]);
    dst.p += 4*EXT;
    dst.n -= 4*EXT;
  }
  if (!positions(p->hash, p->state, m->last, &s)) return 0;
  for (i = 0; i < QUERIES; ++i) {
    unsigned at, t;
    if (!query(&s, &at) || !show(p, &dst, KEY_TREE, at) ||
        !show(p, &dst, WIRE_TREE, at) || !show(p, &dst, PERM_TREE, at) ||
        !show(p, &dst, PERM_TREE, (at+EXPAND) % (M/2))) return 0;
    for (t = FIRST_FOLD; t < TREES; ++t)
      if (!show(p, &dst, t, at % (p->oracle[t].n/2))) return 0;
  }
  return dst.n == 0;
}

int prove(const Trace *t, Hasher *h, Hash key_seed, View claim, Buffer *proof) {
  Proving p = {0};
  Hash seed;
  unsigned char encoded[CLAIM_SIZE];
  unsigned i;
  int ok;
  if (!proof || !h || !valid_trace(t) || !claim.p || claim.n != CLAIM_SIZE ||
      proof_bytes() > PROOF_CAP || !seed_private(&seed)) return 0;
  pack_claim(&t->claim, encoded);
  if (memcmp(encoded, claim.p, CLAIM_SIZE)) return 0;
  p.hash = h;
  ok = key_tree(h, t, key_seed, p.oracle, p.commitments.roots) &&
       !memcmp(p.commitments.roots[0].b, t->claim.field[INDEX].b, PIN_SIZE) &&
       witness(&p, t, seed) &&
       initial(h, claim, p.commitments.roots[WIRE_TREE], &p.state, &p.coins) &&
       permutation(&p, t, seed) &&
       mixing(h, &p.state, p.commitments.roots[PERM_TREE], &p.coins) &&
       fri(&p, t->claim.verdict);
  if (ok) {
    size_t len = proof_bytes();
    unsigned char *bytes = malloc(len);
    ok = bytes && send_proof(&p, (Space){bytes, len});
    if (ok) {
      proof->p = bytes;
      proof->n = len;
    } else free(bytes);
  }
  for (i = 0; i < TREES; ++i) oracle_free(p.oracle+i);
  return ok;
}
