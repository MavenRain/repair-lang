/* The two suites are compared only in the calibration binary. */
#include "ligero/internal.h"
#include <openssl/evp.h>
#include <string.h>

int lg_hash_init(LgHash *h, Suite s) {
#ifndef LG_CALIBRATION
  if (s != LG_SUITE) return 0;
#endif
  if (!h || (unsigned)s >= SUITES ||
      !OPENSSL_init_crypto(OPENSSL_INIT_NO_LOAD_CONFIG, NULL)) return 0;
  h->suite = s;
  h->ctx = EVP_MD_CTX_new();
  return h->ctx != NULL;
}

void lg_hash_clear(LgHash *h) {
  EVP_MD_CTX_free(h->ctx);
  h->ctx = NULL;
}

int lg_digest(LgHash *h, const char *tag, const View *part, unsigned count, Hash *out) {
#ifdef LG_CALIBRATION
  static const char domain[] = "repair/ligero-cost/1";
#else
  static const char domain[] = "repair/ligero/1";
#endif
  const EVP_MD *md;
  unsigned char prefix[12];
  size_t n;
  unsigned i, len = 0;
  if (!h || !h->ctx || !tag || !part || !count || count > 8 || !out) return 0;
  md = h->suite == SHA2_512 ? EVP_sha512() : EVP_blake2b512();
  n = strlen(tag);
  if (!md || n > 255) return 0;
  put32(prefix, h->suite);
  put32(prefix+4, (uint32_t)n);
  put32(prefix+8, count);
  if (!EVP_DigestInit_ex(h->ctx, md, NULL) ||
      !EVP_DigestUpdate(h->ctx, domain, sizeof domain-1) ||
      !EVP_DigestUpdate(h->ctx, prefix, sizeof prefix) ||
      !EVP_DigestUpdate(h->ctx, tag, n)) return 0;
  for (i = 0; i < count; ++i) {
    if (!part[i].p || part[i].n > UINT32_MAX) return 0;
    put32(prefix, (uint32_t)part[i].n);
    if (!EVP_DigestUpdate(h->ctx, prefix, 4) ||
        !EVP_DigestUpdate(h->ctx, part[i].p, part[i].n)) return 0;
  }
  return EVP_DigestFinal_ex(h->ctx, out->b, &len) == 1 && len == PIN_SIZE;
}

void lg_stream(LgStream *s, LgHash *h, Hash seed, unsigned domain) {
  s->h = h;
  s->seed = seed;
  s->domain = domain;
  s->next = 0;
  s->at = PIN_SIZE;
}

static int draw_word(LgStream *s, uint32_t *word) {
  if (s->at == PIN_SIZE) {
    unsigned char b[8];
    View input[] = {{s->seed.b, PIN_SIZE}, {b, sizeof b}};
    if (s->next == UINT32_MAX) return 0;
    put32(b, s->domain);
    put32(b+4, s->next++);
    if (!lg_digest(s->h, "stream", input, 2, &s->block)) return 0;
    s->at = 0;
  }
  *word = get32(s->block.b+s->at);
  s->at += 4;
  return 1;
}

int lg_sample(LgStream *s, F *x) {
  unsigned i;
  for (i = 0; i < 128; ++i) {
    uint32_t f;
    if (!draw_word(s, &f)) return 0;
    f &= UINT32_C(0x7fffffff);
    if (f < P) {
      *x = f;
      return 1;
    }
  }
  return 0;
}

int lg_challenge(LgStream *s, E *x) {
  unsigned i;
  for (i = 0; i < EXT; ++i)
    if (!lg_sample(s, x->v+i)) return 0;
  return 1;
}

int lg_position(LgStream *s, unsigned *at) {
  uint32_t f;
  if (!draw_word(s, &f)) return 0;
  *at = f & (LG_COLS-1u);
  return 1;
}

unsigned lg_width(LgTree t) {
  switch (t) {
    case LG_INDEX: return LG_ROWS*FIXED;
    case LG_WIRES: return LG_ROWS*WIRES;
    case LG_AUX: return LG_AUX_WIDTH;
    case LG_TREES: return 0;
  }
  return 0;
}

int lg_token(LgHash *h, Hash key, LgTree t, unsigned at, Hash *out) {
  unsigned char b[8];
  View v[] = {{key.b, PIN_SIZE}, {b, sizeof b}};
  put32(b, t);
  put32(b+4, at);
  return lg_digest(h, "blind column", v, 2, out);
}

int lg_leaf(LgHash *h, LgTree t, unsigned at, View opening, Hash *out) {
  unsigned char b[8];
  View v[] = {{b, sizeof b}, opening};
  if ((unsigned)t >= LG_TREES || at >= LG_COLS ||
      opening.n != 4u*lg_width(t)+PIN_SIZE) return 0;
  put32(b, t);
  put32(b+4, at);
  return lg_digest(h, "column", v, 2, out);
}

int lg_node(LgHash *h, LgTree t, unsigned at, Hash l, Hash r, Hash *out) {
  unsigned char b[8];
  View v[] = {{b, sizeof b}, {l.b, PIN_SIZE}, {r.b, PIN_SIZE}};
  put32(b, t);
  put32(b+4, at);
  return lg_digest(h, "parent", v, 3, out);
}

int lg_pin(LgHash *h, View claim, const LgHeader *head, Hash *out) {
  const uint32_t spec[] = {P, GENERATOR, EXT, N, LG_ROWS, LG_PACK, LG_K, LG_BOUND,
                           LG_COLS, LG_QUERIES, LG_BYTES};
  unsigned char bytes[sizeof spec];
  View v[] = {{bytes, sizeof bytes}, claim, {head->seal.b, PIN_SIZE},
              {head->root[LG_INDEX].b, PIN_SIZE}};
  Hash profile;
  unsigned i;
  if (!claim.p || claim.n != CLAIM_SIZE || claim.p[CLAIM_SIZE-1] >= VERDICTS ||
      !proof_profile(SHA2_512, &profile) || memcmp(profile.b, claim.p, PIN_SIZE)) return 0;
  for (i = 0; i < sizeof spec/sizeof spec[0]; ++i) put32(bytes+4*i, spec[i]);
  return lg_digest(h, "expected RXT1 index", v, 4, out);
}

int lg_first(LgHash *h, View claim, const LgHeader *head, Hash *state, LgCoins *coins) {
  Hash pin;
  LgStream s;
  View v[] = {{pin.b, PIN_SIZE}, {head->root[LG_WIRES].b, PIN_SIZE}};
  if (!lg_pin(h, claim, head, &pin) || !lg_digest(h, "witness", v, 2, state)) return 0;
  lg_stream(&s, h, *state, 1);
  return lg_challenge(&s, &coins->pole) &&
         !same(coins->pole, embed(coins->pole.v[0]));
}

int lg_mix(LgHash *h, Hash *state, const LgHeader *head, LgCoins *c) {
  View v[] = {{state->b, PIN_SIZE}, {head->root[LG_AUX].b, PIN_SIZE}};
  LgStream s;
  unsigned i;
  if (!lg_digest(h, "fractions and masks", v, 2, state)) return 0;
  lg_stream(&s, h, *state, 2);
  for (i = 0; i < LG_ROWS_TOTAL; ++i)
    if (!lg_challenge(&s, c->code+i)) return 0;
  for (i = 0; i < LG_ROWS; ++i)
    if (!lg_challenge(&s, c->gate+i) || !lg_challenge(&s, c->copy+i)) return 0;
  return lg_challenge(&s, &c->verdict) && lg_challenge(&s, &c->sum);
}

int lg_queries(LgHash *h, Hash state, View answer, LgStream *s) {
  View v[] = {{state.b, PIN_SIZE}, answer};
  Hash seed;
  if (answer.n != LG_RESPONSE_BYTES || !lg_digest(h, "answers", v, 2, &seed)) return 0;
  lg_stream(s, h, seed, 3);
  return 1;
}
