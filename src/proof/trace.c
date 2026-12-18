/* RXT1 is a private, versioned input for both proof backends.
   No random coins, fold messages or Merkle paths occur here. */
#include "proof/trace.h"
#include <stdlib.h>
#include <string.h>

enum { HEAD = 24 + CLAIM_SIZE };

int note(Trace *t, const char *tag, View v) {
  size_t n = strlen(tag);
  unsigned char *p;
  if (!n || n > 255 || (v.n && !v.p) || v.n > TAPE_LIMIT - 5 - n ||
      t->tape.n > TAPE_LIMIT - 5 - n - v.n) return 0;
  if (!t->tape.p) {
    t->tape.p = malloc(TAPE_LIMIT);
    if (!t->tape.p) return 0;
  }
  p = t->tape.p + t->tape.n;
  p[0] = (unsigned char)n;
  memcpy(p+1, tag, n);
  put32(p+1+n, (uint32_t)v.n);
  if (v.n) memcpy(p+5+n, v.p, v.n);
  t->tape.n += n+5+v.n;
  return 1;
}

/* Advance only after checking both lengths. Empty streams are valid
   record bodies. A zero-length label is never valid. */
int next_note(View *tape, View *tag, View *body) {
  size_t n, len;
  if (!tape || !tag || !body || !tape->p || !tape->n) return 0;
  n = tape->p[0];
  if (!n || tape->n < n+5 || memchr(tape->p+1, 0, n)) return 0;
  len = get32(tape->p+1+n);
  if (len > tape->n-n-5) return 0;
  *tag = (View){tape->p+1, n};
  *body = (View){tape->p+5+n, len};
  tape->n -= len+n+5;
  tape->p += len+n+5;
  return 1;
}

static int tape_ok(View tape) {
  View tag, body;
  while (tape.n) if (!next_note(&tape, &tag, &body)) return 0;
  return 1;
}

int encode_trace(const Trace *t, Buffer *out) {
  unsigned i, j;
  size_t len;
  unsigned char *p;
  if (!valid_trace(t) || !out || !tape_ok((View){t->tape.p, t->tape.n})) return 0;
  len = HEAD + t->count*32u + t->used*4u + t->tape.n;
  if (len > TRACE_LIMIT || !(p = malloc(len))) return 0;
  out->p = p;
  out->n = len;
  memcpy(p, "RXT1", 4);
  put32(p+4, P);
  put32(p+8, N);
  put32(p+12, t->count);
  put32(p+16, t->used);
  put32(p+20, (uint32_t)t->tape.n);
  pack_claim(&t->claim, p+24);
  p += HEAD;
  for (i = 0; i < t->count; ++i) {
    for (j = 0; j < 3; ++j) put32(p+4*j, t->rows[i].id[j]);
    for (j = 0; j < 5; ++j) put32(p+12+4*j, t->rows[i].q[j]);
    p += 32;
  }
  for (i = 0; i < t->used; ++i) put32(p+4*i, t->values[i]);
  if (t->tape.n) memcpy(p+4*t->used, t->tape.p, t->tape.n);
  return 1;
}

int decode_trace(View v, Trace *t) {
  const unsigned char *p = v.p;
  unsigned i, j, count, used, n;
  if (!p || !t || t->tape.p || v.n < HEAD || v.n > TRACE_LIMIT ||
      memcmp(p, "RXT1", 4) || get32(p+4) != P || get32(p+8) != N) return 0;
  count = get32(p+12);
  used = get32(p+16);
  n = get32(p+20);
  if (count > N || used > MAX_VALUES || n > TAPE_LIMIT ||
      v.n != HEAD + count*32u + used*4u + n) return 0;
  memset(t, 0, sizeof *t);
  t->count = count;
  t->used = used;
  for (i = 0; i < HASH_COUNT; ++i)
    memcpy(t->claim.field[i].b, p+24+i*PIN_SIZE, PIN_SIZE);
  t->claim.verdict = (Verdict)p[HEAD-1];
  p += HEAD;
  for (i = 0; i < count; ++i) {
    for (j = 0; j < 3; ++j) t->rows[i].id[j] = get32(p+4*j);
    for (j = 0; j < 5; ++j) t->rows[i].q[j] = get32(p+12+4*j);
    p += 32;
  }
  for (i = 0; i < used; ++i) t->values[i] = get32(p+4*i);
  p += 4*used;
  if (!tape_ok((View){p,n}) || !valid_trace(t)) return 0;
  if (n) {
    t->tape.p = malloc(TAPE_LIMIT);
    if (!t->tape.p) return 0;
    memcpy(t->tape.p, p, n);
    t->tape.n = n;
  }
  return 1;
}

void discard_trace(Trace *t) {
  if (t) free(t->tape.p);
  free(t);
}
