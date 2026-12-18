/* Run the unmodified public checker again before each refusal. */
#include "ligero/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  View pin, claim, proof;
  unsigned count;
} Trial;

static int check(Trial *t, View pin, View claim, View proof, int expected) {
  Verdict got = VERDICTS;
  int accepted = ligero_verify(pin, claim, proof, &got);
  if (accepted != expected ||
      got != (expected ? (Verdict)t->claim.p[CLAIM_SIZE-1] : VERDICTS)) return 0;
  if (!expected) ++t->count;
  return 1;
}

static int good(Trial *t) {
  return check(t, t->pin, t->claim, t->proof, 1);
}

/* A different claim and its corresponding new pin must still fail.
   This checks transcript binding even if the outer pin matches. */
static int repin(Trial *t, Buffer claim, unsigned field) {
  LgHeader head = {0};
  LgHash h = {0};
  Hash other;
  size_t at = field*PIN_SIZE;
  int ok;
  if (!good(t) || at >= claim.n || !lg_hash_init(&h, LG_SUITE)) return 0;
  memcpy(head.seal.b, t->proof.p, PIN_SIZE);
  memcpy(head.root[LG_INDEX].b, t->proof.p+PIN_SIZE, PIN_SIZE);
  claim.p[at] ^= 1u;
  ok = lg_pin(&h, t->claim, &head, &other) &&
       memcmp(other.b, t->pin.p, PIN_SIZE) &&
       check(t, (View){other.b, PIN_SIZE}, t->claim, t->proof, 0);
  claim.p[at] ^= 1u;
  lg_hash_clear(&h);
  return ok;
}

static int change(Trial *t, Buffer data, size_t where, int noncanonical) {
  unsigned char saved[4];
  size_t n = noncanonical ? 4 : 1;
  int ok;
  if (!good(t) || n > data.n || where > data.n-n) return 0;
  memcpy(saved, data.p+where, n);
  if (noncanonical) put32(data.p+where, P);
  else data.p[where] ^= 1u;
  ok = check(t, t->pin, t->claim, t->proof, 0);
  memcpy(data.p+where, saved, n);
  return ok;
}

static int bad_sizes(Trial *t, View *field) {
  View keep = *field;
  size_t sizes[] = {0, keep.n-1, keep.n+1};
  unsigned i;
  /* read_bound allocates a trailing byte. */
  for (i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
    int ok;
    if (!good(t)) return 0;
    field->n = sizes[i];
    ok = check(t, t->pin, t->claim, t->proof, 0);
    *field = keep;
    if (!ok) return 0;
  }
  if (!good(t)) return 0;
  field->p = NULL;
  i = check(t, t->pin, t->claim, t->proof, 0);
  *field = keep;
  return i != 0;
}

static int controls(Buffer pin, Buffer claim, Buffer proof) {
  Trial t = {{pin.p, pin.n}, {claim.p, claim.n}, {proof.p, proof.n}, 0};
  size_t offset = LG_HEAD_BYTES + LG_RESPONSE_BYTES;
  unsigned i;
  if (!good(&t) || !change(&t, pin, 0, 0)) return 0;
  for (i = 0; i < HASH_COUNT; ++i)
    if (!change(&t, claim, i*PIN_SIZE, 0)) return 0;
  if (!change(&t, claim, CLAIM_SIZE-1, 0)) return 0;
  for (i = GUEST; i <= HASH_COUNT; ++i)
    if (!repin(&t, claim, i)) return 0;
  for (i = 0; i < LG_HEAD_BYTES; i += PIN_SIZE)
    if (!change(&t, proof, i, 0)) return 0;
  for (i = 0; i < 3; ++i) {
    size_t at = LG_HEAD_BYTES + (size_t)i * LG_K * LG_E_BYTES;
    if (!change(&t, proof, at, 0) || !change(&t, proof, at, 1)) return 0;
  }
  for (i = 0; i < LG_TREES; ++i) {
    size_t bytes = lg_width((LgTree)i)*4u;
    if (!change(&t, proof, offset, 1) || !change(&t, proof, offset+bytes-1, 0) ||
        !change(&t, proof, offset+bytes, 0) ||
        !change(&t, proof, offset+bytes+PIN_SIZE, 0)) return 0;
    offset += bytes+(LG_DEPTH+1u)*PIN_SIZE;
  }
  return offset == LG_HEAD_BYTES + LG_RESPONSE_BYTES + LG_OPEN_BYTES &&
         change(&t, proof, proof.n-1, 0) &&
         bad_sizes(&t, &t.pin) && bad_sizes(&t, &t.claim) && bad_sizes(&t, &t.proof) &&
         good(&t) && printf("%u Ligero refusals after valid checks. " BOUNDARY "\n", t.count) > 0 &&
         fflush(stdout) == 0;
}

int main(int argc, char **argv) {
  Buffer pin = {0}, claim = {0}, proof = {0};
  int ok = argc == 4 && read_bound(argv[1], PIN_SIZE, &pin) &&
           read_bound(argv[2], CLAIM_SIZE, &claim) &&
           read_bound(argv[3], LG_BYTES, &proof) && controls(pin, claim, proof);
  free(pin.p);
  free(claim.p);
  free(proof.p);
  return ok ? 0 : 1;
}
