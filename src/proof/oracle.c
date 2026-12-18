#include "proof/oracle.h"
#include <stdlib.h>
#include <string.h>

int oracle_new(Oracle *o, unsigned t) {
  if (t >= TREES) return 0;
  o->which = t;
  o->n = M >> layer(t);
  o->data = calloc((size_t)width(t) * o->n, sizeof(F));
  o->tree = calloc(o->n, sizeof(Hash));
  return o->data && o->tree;
}

void oracle_free(Oracle *o) {
  free(o->data);
  free(o->tree);
  memset(o, 0, sizeof *o);
}

void store_element(Oracle *o, unsigned i, unsigned start, E e) {
  unsigned j;
  for (j = 0; j < EXT; ++j) o->data[(start+j)*o->n+i] = e.v[j];
}

E load_element(const Oracle *o, unsigned i, unsigned start) {
  E r;
  unsigned j;
  for (j = 0; j < EXT; ++j) r.v[j] = o->data[(start+j)*o->n+i];
  return r;
}

int pair_at(Hasher *h, const Oracle *o, unsigned at, Pair *p) {
  unsigned i, j;
  if (at >= o->n/2) return 0;
  for (i = 0; i < 2; ++i)
    for (j = 0; j < width(o->which); ++j)
      p->v[i][j] = o->data[j*o->n + at + i*(o->n/2)];
  return o->which >= FIRST_FOLD || token_at(h, o->blind, o->which, at, &p->token);
}

int commit(Hasher *h, Oracle *o, Hash blind, Hash *out) {
  unsigned i, half = o->n/2;
  Pair p;
  o->blind = blind;
  for (i = 0; i < half; ++i)
    if (!pair_at(h, o, i, &p) || !hash_pair(h, o->which, i, &p, o->tree+half+i)) return 0;
  for (i = half-1; i > 0; --i)
    if (!hash_node(h, o->which, i, o->tree[2*i], o->tree[2*i+1], o->tree+i)) return 0;
  *out = o->tree[1];
  return 1;
}

/* Link all occurrences of each wire in one cycle. Each tag is a
   distinct point in one of three disjoint cosets of the trace group. */
int fixed_rows(const Trace *t, F *data, unsigned stride) {
  unsigned *last, i, j;
  F x = 1, omega = root(N);
  if (stride < N || stride > M || !t->used || t->used > MAX_VALUES) return 0;
  last = calloc(t->used, sizeof *last);
  if (!last) return 0;
  for (i = 0; i < N; ++i) {
    F tags[3];
    identities(x, tags);
    if (i < t->count)
      for (j = 0; j < 5; ++j) data[j*stride+i] = t->rows[i].q[j];
    for (j = 0; j < WIRES; ++j) {
      unsigned id = i < t->count ? t->rows[i].id[j] : 0;
      unsigned pos = (SIG_A+j)*stride+i;
      unsigned prev = last[id];
      data[pos] = prev ? data[prev] : tags[j];
      if (prev) data[prev] = tags[j];
      last[id] = pos;
    }
    x = times(x, omega);
  }
  free(last);
  return 1;
}

int mask_columns(Hasher *h, Oracle *o, Hash seed, unsigned cols) {
  Stream s;
  unsigned i, j;
  if (o->n != M || cols > width(o->which) ||
      !stream_init(&s, h, seed, 10+o->which)) return 0;
  for (j = 0; j < cols; ++j) {
    F *a = o->data + M*j;
    for (i = 0; i < MASK; ++i)
      if (!sample(&s, a+N+i)) return 0;
    if (!extend(a, N, MASK, M, GENERATOR)) return 0;
  }
  return 1;
}

int key_tree(Hasher *h, const Trace *t, Hash seed, Oracle *o, Hash *root_hash) {
  return oracle_new(o, KEY_TREE) && fixed_rows(t, o->data, M) &&
         mask_columns(h, o, seed, FIXED) && commit(h, o, seed, root_hash);
}

int index_root(const Trace *t, Hasher *h, Hash seed, Hash *root_hash) {
  Oracle o = {0};
  int ok = valid_trace(t) && key_tree(h, t, seed, &o, root_hash);
  oracle_free(&o);
  return ok;
}
