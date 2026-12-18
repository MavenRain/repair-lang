/* A public reader for the fixed-size proof. No prover or trace code. */
#include "ligero/internal.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const unsigned char *p; size_t n; } Reader;

static int take(Reader *r, size_t n, const unsigned char **data) {
  if (n > r->n) return 0;
  *data = r->p;
  r->p += n;
  r->n -= n;
  return 1;
}

static int hash_read(Reader *r, Hash *value) {
  const unsigned char *p;
  if (!take(r, PIN_SIZE, &p)) return 0;
  memcpy(value->b, p, PIN_SIZE);
  return 1;
}

static int authenticate(LgHash *h, Reader *r, const LgHeader *head,
                        LgTree t, unsigned at, const unsigned char **data) {
  size_t n = 4u*lg_width(t)+PIN_SIZE;
  unsigned node = LG_COLS + at;
  Hash a, b;
  if (!take(r, n, data) || !lg_leaf(h, t, at, (View){*data, n}, &a)) return 0;
  while (node > 1) {
    if (!hash_read(r, &b)) return 0;
    if (node & 1u) {
      if (!lg_node(h, t, node/2, b, a, &a)) return 0;
    } else if (!lg_node(h, t, node/2, a, b, &a)) return 0;
    node >>= 1;
  }
  return !memcmp(a.b, head->root[t].b, PIN_SIZE);
}

static int read_column(LgHash *h, Reader *r, const LgHeader *head,
                       unsigned at, LgColumn *col) {
  const unsigned char *fixed, *wire, *aux;
  unsigned i, j;
  if (!authenticate(h, r, head, LG_INDEX, at, &fixed) ||
      !authenticate(h, r, head, LG_WIRES, at, &wire) ||
      !authenticate(h, r, head, LG_AUX, at, &aux)) return 0;
  for (i = 0; i < LG_ROWS; ++i) {
    for (j = 0; j < FIXED; ++j) {
      F f = get32(fixed);
      if (f >= P) return 0;
      col->line[i].fixed[j] = f;
      fixed += 4;
    }
    for (j = 0; j < WIRES; ++j) {
      F f = get32(wire);
      if (f >= P) return 0;
      col->line[i].wire[j] = f;
      wire += 4;
    }
    if (!get_ext(aux, col->ratio+i)) return 0;
    aux += LG_E_BYTES;
  }
  return get_ext(aux, &col->pad_code) &&
         get_ext(aux+LG_E_BYTES, &col->pad_sum) &&
         get_ext(aux+2*LG_E_BYTES, &col->pad_zero);
}

/* Evaluate exactly the coefficients read. Never truncate a longer word. */
static int evaluate(const E *a, unsigned n, E *values, F *temp) {
  unsigned j, i;
  for (j = 0; j < EXT; ++j) {
    F factor = 1;
    for (i = 0; i < n; ++i) {
      temp[i] = times(a[i].v[j], factor);
      factor = times(factor, GENERATOR);
    }
    memset(temp+n, 0, (LG_COLS-n)*sizeof *temp);
    if (!transform(temp, LG_COLS, 0)) return 0;
    for (i = 0; i < LG_COLS; ++i) values[i].v[j] = temp[i];
  }
  return 1;
}

static int columns(LgHash *h, Reader *r, const LgHeader *head, const LgCoins *coins,
                   Verdict v, LgStream *positions, const E *a) {
  E *eval = malloc(3u*LG_COLS*sizeof *eval);
  F *temp = malloc(LG_COLS*sizeof *temp);
  unsigned i;
  int ok = eval && temp && evaluate(a, LG_K, eval, temp) &&
           evaluate(a+LG_K, LG_K, eval+LG_COLS, temp) &&
           evaluate(a+2*LG_K, LG_BOUND, eval+2*LG_COLS, temp);
  free(temp);
  for (i = 0; ok && i < LG_QUERIES; ++i) {
    unsigned at;
    LgColumn col;
    LgCheck check;
    F x;
    if (!lg_position(positions, &at) || !read_column(h, r, head, at, &col)) {
      ok = 0;
      break;
    }
    x = times(GENERATOR, power(root(LG_COLS), at));
    check = lg_column(&col, coins, v, x);
    ok = same(check.code, eval[at]) && same(check.sum, eval[LG_COLS+at]) &&
         same(check.zero, eval[2*LG_COLS+at]);
  }
  free(eval);
  return ok && !r->n;
}

static int verify_reader(LgHash *h, Reader *r, View pin, View claim, E *answer) {
  LgHeader head;
  LgStream positions;
  LgCoins coins;
  Hash expected, state;
  const unsigned char *encoded;
  unsigned i;
  if (!hash_read(r, &head.seal)) return 0;
  for (i = 0; i < LG_TREES; ++i)
    if (!hash_read(r, head.root+i)) return 0;
  if (!lg_pin(h, claim, &head, &expected) || memcmp(expected.b, pin.p, PIN_SIZE) ||
      !lg_first(h, claim, &head, &state, &coins) || !lg_mix(h, &state, &head, &coins) ||
      !take(r, LG_RESPONSE_BYTES, &encoded)) return 0;
  for (i = 0; i < LG_COEFS; ++i)
    if (!get_ext(encoded+i*LG_E_BYTES, answer+i)) return 0;
  return lg_terminal(answer) &&
         lg_queries(h, state, (View){encoded, LG_RESPONSE_BYTES}, &positions) &&
         columns(h, r, &head, &coins, (Verdict)claim.p[CLAIM_SIZE-1], &positions, answer);
}

int lg_verify_with(Suite suite, View pin, View claim, View proof, Verdict *result) {
  Reader r = {proof.p, proof.n};
  LgHash h = {0};
  E *answer;
  int ok;
  if (!result || !pin.p || pin.n != PIN_SIZE || !claim.p || claim.n != CLAIM_SIZE ||
      !proof.p || proof.n != LG_BYTES || !lg_hash_init(&h, suite)) return 0;
  answer = malloc(LG_COEFS*sizeof *answer);
  ok = answer && verify_reader(&h, &r, pin, claim, answer);
  free(answer);
  lg_hash_clear(&h);
  if (ok) *result = (Verdict)claim.p[CLAIM_SIZE-1];
  return ok;
}

#ifndef LG_CALIBRATION
int ligero_verify(View pin, View claim, View proof, Verdict *result) {
  return lg_verify_with(LG_SUITE, pin, claim, proof, result);
}
#endif
