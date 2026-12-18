/* Encode the witness, the rational copy check and three independent
   blinding rows. No index key is available to this step. */
#include "ligero/private.h"
#include <stdlib.h>

static int ratios(F *data, const LgMessage *m, E pole) {
  LgRatio *f = malloc(N*sizeof *f);
  E *prefix = malloc((N+1u)*sizeof *prefix);
  E inv;
  unsigned i, j;
  F tag = 1, omega = root(N);
  int ok = f && prefix;
  if (ok) {
    prefix[0] = embed(1);
    for (i = 0; i < N; ++i) {
      f[i] = lg_ratio(m+i, tag, pole);
      prefix[i+1] = mul(prefix[i], f[i].den);
      tag = times(tag, omega);
    }
    ok = inverse(prefix[N], &inv);
  }
  if (ok) {
    for (i = N; i > 0; --i) {
      unsigned k = i-1;
      E value = mul(f[k].num, mul(inv, prefix[k]));
      inv = mul(inv, f[k].den);
      for (j = 0; j < EXT; ++j)
        data[((k%LG_ROWS)*EXT+j)*LG_COLS+k/LG_ROWS] = value.v[j];
    }
  }
  free(f);
  free(prefix);
  return ok;
}

/* Uniform in the degree-bounded space accepted by each test.
   The last two pads belong to the sum-zero and vanishing subspaces. */
static int pads(F *data, LgStream *s) {
  unsigned i, j, test;
  for (test = 0; test < 3; ++test) {
    unsigned n = test == 2 ? LG_BOUND : LG_K;
    unsigned omit = test == 0 ? 0 : test == 1 ? 1 : LG_PACK;
    for (j = 0; j < EXT; ++j) {
      F *a = data+((LG_ROWS+test)*EXT+j)*LG_COLS;
      F factor = 1;
      for (i = omit; i < n; ++i) {
        if (!lg_sample(s, a+i)) return 0;
        if (i%LG_PACK < omit) a[i%LG_PACK] = minus(a[i%LG_PACK], a[i]);
      }
      for (i = 0; i < n; ++i) {
        a[i] = times(a[i], factor);
        factor = times(factor, GENERATOR);
      }
      if (!transform(a, LG_COLS, 0)) return 0;
    }
  }
  return 1;
}

int lg_commit_witness(LgProving *p, const LgMessage *m, View claim, Hash seed) {
  LgTable *w = p->table+LG_WIRES, *a = p->table+LG_AUX;
  LgStream stream;
  unsigned i, j;
  if (!lg_allocate(w, LG_WIRES, seed)) return 0;
  for (i = 0; i < N; ++i)
    for (j = 0; j < WIRES; ++j)
      w->data[((i%LG_ROWS)*WIRES+j)*LG_COLS+i/LG_ROWS] = m[i].wire[j];
  lg_stream(&stream, &p->h, seed, 11);
  if (!lg_encode_rows(&stream, w->data, lg_width(LG_WIRES)) ||
      !lg_commit(&p->h, w, p->header.root+LG_WIRES) ||
      !lg_first(&p->h, claim, &p->header, &p->state, &p->coins) ||
      !lg_allocate(a, LG_AUX, seed) || !ratios(a->data, m, p->coins.pole)) return 0;
  lg_stream(&stream, &p->h, seed, 12);
  if (!lg_encode_rows(&stream, a->data, LG_ROWS*EXT)) return 0;
  lg_stream(&stream, &p->h, seed, 13);
  return pads(a->data, &stream) &&
         lg_commit(&p->h, a, p->header.root+LG_AUX) &&
         lg_mix(&p->h, &p->state, &p->header, &p->coins);
}
