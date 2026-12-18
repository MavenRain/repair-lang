/* Interpolate the three responses, bind the coefficients, then open
   the same challenged columns in every tree. */
#include "ligero/private.h"
#include <stdlib.h>
#include <string.h>

static int interpolate(const LgCheck *points, F *work, E *out) {
  F inverse_shift = power(GENERATOR, P-2);
  unsigned i, j, test;
  for (test = 0; test < 3; ++test) {
    unsigned n = test == 2 ? LG_BOUND : LG_K;
    for (j = 0; j < EXT; ++j) {
      F factor = 1;
      for (i = 0; i < LG_BOUND; ++i) {
        const LgCheck *p = points+i;
        work[i] = test == 0 ? p->code.v[j] : test == 1 ? p->sum.v[j] : p->zero.v[j];
      }
      if (!transform(work, LG_BOUND, 1)) return 0;
      for (i = n; i < LG_BOUND; ++i) if (work[i]) return 0;
      for (i = 0; i < n; ++i) {
        out[i].v[j] = times(work[i], factor);
        factor = times(factor, inverse_shift);
      }
    }
    out += n;
  }
  return 1;
}

static int lg_respond(LgProving *p, Verdict v) {
  LgCheck *points = malloc(LG_BOUND*sizeof *points);
  F *work = malloc(LG_BOUND*sizeof *work);
  F x = GENERATOR, w = root(LG_BOUND);
  unsigned i;
  int ok;
  p->answer = malloc(LG_COEFS*sizeof *p->answer);
  ok = p->answer && points && work && (unsigned)v < VERDICTS;
  if (ok) {
    for (i = 0; i < LG_BOUND; ++i) {
      LgColumn col;
      lg_load_column(p->table, i*(LG_COLS/LG_BOUND), &col);
      points[i] = lg_column(&col, &p->coins, v, x);
      x = times(x, w);
    }
    ok = interpolate(points, work, p->answer);
  }
  free(points);
  free(work);
  return ok;
}

static int write_proof(LgProving *p, unsigned char *bytes) {
  LgStream positions;
  unsigned i, j, at;
  size_t pos = LG_HEAD_BYTES+LG_RESPONSE_BYTES;
  unsigned char *encoded = bytes+LG_HEAD_BYTES;
  memcpy(bytes, p->header.seal.b, PIN_SIZE);
  for (i = 0; i < LG_TREES; ++i)
    memcpy(bytes+(i+1)*PIN_SIZE, p->header.root[i].b, PIN_SIZE);
  for (i = 0; i < LG_COEFS; ++i) put_ext(encoded+i*LG_E_BYTES, p->answer[i]);
  if (!lg_queries(&p->h, p->state, (View){encoded, LG_RESPONSE_BYTES}, &positions)) return 0;
  for (i = 0; i < LG_QUERIES; ++i) {
    if (!lg_position(&positions, &at)) return 0;
    for (j = 0; j < LG_TREES; ++j) {
      size_t n = 4u*lg_width((LgTree)j)+(LG_DEPTH+1u)*PIN_SIZE;
      if (n > LG_BYTES-pos || !lg_open(&p->h, p->table+j, at, bytes+pos)) return 0;
      pos += n;
    }
  }
  return pos == LG_BYTES;
}

static int lg_send(LgProving *p, Buffer *out) {
  unsigned char *bytes = malloc(LG_BYTES);
  if (!bytes || !write_proof(p, bytes)) {
    free(bytes);
    return 0;
  }
  *out = (Buffer){bytes, LG_BYTES};
  return 1;
}

static int consume(const char *dir, Hash pin) {
#ifdef LG_CALIBRATION
  (void)pin;
  return dir == NULL;
#else
  return dir && write_in(dir, "ligero.spent", (View){pin.b, PIN_SIZE});
#endif
}

int lg_prove(Suite suite, const Trace *t, View raw, Hash key, Hash pin,
             const char *dir, Buffer *out) {
  LgMessage *m = calloc(N, sizeof *m);
  LgProving p = {0};
  Hash check, seed;
  int ok = m && out && !out->p && lg_bind(&p, suite, t, m, raw, key, &check) &&
           !memcmp(check.b, pin.b, PIN_SIZE) && consume(dir, pin) && seed_private(&seed) &&
           lg_commit_witness(&p, m, (View){raw.p+24, CLAIM_SIZE}, seed) &&
           lg_respond(&p, t->claim.verdict) && lg_terminal(p.answer) && lg_send(&p, out);
  lg_release(&p);
  free(m);
  return ok;
}
