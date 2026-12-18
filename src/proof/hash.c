/* Hash domains, prefixes and lengths are part of the wire protocol. */
#include "proof/protocol.h"
#include <openssl/evp.h>
#include <string.h>

void put32(unsigned char *p, uint32_t x) {
  unsigned i;
  for (i = 0; i < 4; ++i) p[i] = (unsigned char)(x >> (i*8));
}

uint32_t get32(const unsigned char *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
         (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void put_ext(unsigned char *p, E v) {
  unsigned i;
  for (i = 0; i < EXT; ++i) put32(p+4*i, v.v[i]);
}

int get_ext(const unsigned char *p, E *v) {
  unsigned i;
  for (i = 0; i < EXT; ++i)
    if ((v->v[i] = get32(p+4*i)) >= P) return 0;
  return 1;
}

int hash_init(Hasher *h, Suite s) {
#ifndef S8_CALIBRATION
  if (s != SHA2_512) return 0;
#endif
  if (!h || (unsigned)s >= SUITES ||
      !OPENSSL_init_crypto(OPENSSL_INIT_NO_LOAD_CONFIG, NULL)) return 0;
  h->suite = s;
  h->ctx = EVP_MD_CTX_new();
  return h->ctx != NULL;
}

void hash_clear(Hasher *h) {
  EVP_MD_CTX_free(h->ctx);
  h->ctx = NULL;
}

int digest(Hasher *h, const char *tag, const View *v, size_t n, Hash *out) {
  const EVP_MD *md;
  unsigned char prefix[8];
  unsigned len = 0;
  size_t i, k;
  if (!h || !h->ctx || !tag || !out || (n && !v) || n > 65536) return 0;
#ifdef S8_CALIBRATION
  md = h->suite == SHA2_512 ? EVP_sha512() : EVP_blake2b512();
#else
  md = EVP_sha512();
#endif
  k = strlen(tag);
  if (!md || k > 255 || !EVP_DigestInit_ex(h->ctx, md, NULL)) return 0;
  put32(prefix, (uint32_t)k);
  put32(prefix+4, (uint32_t)n);
#ifdef S8_CALIBRATION
  if (!EVP_DigestUpdate(h->ctx, "repair/cost/1", 13) ||
#else
  if (!EVP_DigestUpdate(h->ctx, "repair/exec/1", 13) ||
#endif
      !EVP_DigestUpdate(h->ctx, prefix, sizeof prefix) ||
      !EVP_DigestUpdate(h->ctx, tag, k)) return 0;
  for (i = 0; i < n; ++i) {
    if (v[i].n > UINT32_MAX || (v[i].n && !v[i].p)) return 0;
    put32(prefix, (uint32_t)v[i].n);
    if (!EVP_DigestUpdate(h->ctx, prefix, 4) ||
        (v[i].n && !EVP_DigestUpdate(h->ctx, v[i].p, v[i].n))) return 0;
  }
  return EVP_DigestFinal_ex(h->ctx, out->b, &len) == 1 && len == PIN_SIZE;
}

int stream_init(Stream *s, Hasher *h, Hash seed, unsigned domain) {
  if (!h || !h->ctx || !s) return 0;
  s->seed = seed;
  s->count = 0;
  s->h = h;
  s->domain = domain;
  s->pos = PIN_SIZE;
  return 1;
}

static int draw(Stream *s, uint32_t *out) {
  if (s->pos == PIN_SIZE) {
    unsigned char counter[8];
    View v[] = {{s->seed.b, PIN_SIZE}, {counter, sizeof counter}};
    if (s->count == UINT32_MAX) return 0;
    put32(counter, s->domain);
    put32(counter+4, s->count++);
    if (!digest(s->h, "expand", v, 2, &s->block)) return 0;
    s->pos = 0;
  }
  *out = get32(s->block.b + s->pos);
  s->pos += 4;
  return 1;
}

/* Bound even rejection sampling. Abort the entire protocol on exhaustion. */
int sample(Stream *s, F *x) {
  unsigned i;
  for (i = 0; i < 128; ++i) {
    uint32_t word;
    if (!draw(s, &word)) return 0;
    word &= UINT32_C(0x7fffffff);
    if (word < P) {
      *x = word;
      return 1;
    }
  }
  return 0;
}

int challenge(Stream *s, E *z) {
  unsigned i;
  for (i = 0; i < EXT; ++i)
    if (!sample(s, &z->v[i])) return 0;
  return 1;
}

int query(Stream *s, unsigned *i) {
  uint32_t word;
  if (!draw(s, &word)) return 0;
  *i = word & (M/2 - 1u);
  return 1;
}

int token_at(Hasher *h, Hash seed, unsigned tree, unsigned index, Hash *out) {
  unsigned char path[8];
  View v[] = {{seed.b, PIN_SIZE},{path, sizeof path}};
  put32(path, tree);
  put32(path+4, index);
  return digest(h, "leaf blind", v, 2, out);
}

int hash_pair(Hasher *h, unsigned tree, unsigned index, const Pair *p, Hash *out) {
  unsigned char buf[8 + 8 * MAX_ROW];
  unsigned i, j, w = width(tree);
  View v[] = {{buf, 8 + 8*w},{p->token.b, PIN_SIZE}};
  put32(buf, tree);
  put32(buf+4, index);
  for (i = 0; i < 2; ++i)
    for (j = 0; j < w; ++j) put32(buf+8+4*(w*i+j), p->v[i][j]);
  return digest(h, "leaf", v, tree < FIRST_FOLD ? 2 : 1, out);
}

int hash_node(Hasher *h, unsigned tree, unsigned index, Hash left, Hash right, Hash *out) {
  unsigned char path[8];
  View v[] = {{path, sizeof path},{left.b, PIN_SIZE},{right.b, PIN_SIZE}};
  put32(path, tree);
  put32(path+4, index);
  return digest(h, "node", v, 3, out);
}

int proof_profile(Suite suite, Hash *out) {
  unsigned char words[40];
  Hasher h;
  int ok;
  View v = {words, sizeof words};
  const unsigned spec[] = {suite, P, GENERATOR, EXT, N, M, D, MASK, QUERIES, LAST};
  unsigned i;
  if (!hash_init(&h, suite)) return 0;
  for (i = 0; i < 10; ++i) put32(words+4*i, spec[i]);
  ok = digest(&h, "STARK FRI v1", &v, 1, out);
  hash_clear(&h);
  return ok;
}

int pin_claim(Suite s, View v, Hash *out) {
  Hasher h;
  int ok;
  if (v.n != CLAIM_SIZE || !hash_init(&h, s)) return 0;
  ok = digest(&h, "expected claim", &v, 1, out);
  hash_clear(&h);
  return ok;
}

void pack_claim(const Claim *c, unsigned char *p) {
  unsigned i;
  for (i = 0; i < HASH_COUNT; ++i) memcpy(p+PIN_SIZE*i, c->field[i].b, PIN_SIZE);
  p[CLAIM_SIZE-1] = (unsigned char)c->verdict;
}

int claim_type(View pin, View v, Claim *out, Suite *suite) {
  Hash expected;
  unsigned i;
  if (pin.n != PIN_SIZE || !pin.p || v.n != CLAIM_SIZE || !v.p ||
      v.p[CLAIM_SIZE-1] >= VERDICTS || !out || !suite) return 0;
  for (i = 0; i < SUITES; ++i) {
    if (!proof_profile((Suite)i, &expected)) return 0;
    if (!memcmp(v.p, expected.b, PIN_SIZE)) break;
  }
  if (i == SUITES || !pin_claim((Suite)i, v, &expected) ||
      memcmp(pin.p, expected.b, PIN_SIZE)) return 0;
#ifndef S8_CALIBRATION
  if (i != SHA2_512) return 0;
#endif
  *suite = (Suite)i;
  out->verdict = (Verdict)v.p[CLAIM_SIZE-1];
  for (i = 0; i < HASH_COUNT; ++i) memcpy(out->field[i].b, v.p+PIN_SIZE*i, PIN_SIZE);
  return 1;
}
