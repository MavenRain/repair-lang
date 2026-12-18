/* Every control first checks the original. Mutations are in memory only. */
#include "proof/protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  Buffer pin, statement, proof;
  Suite suite;
  unsigned controls;
} Trial;

static int accepted(Trial *t) {
  Verdict v = VERDICTS;
  return verify_execution((View){t->pin.p, t->pin.n},
                          (View){t->statement.p, t->statement.n},
                          (View){t->proof.p, t->proof.n}, &v) &&
         (unsigned)v == t->statement.p[CLAIM_SIZE - 1];
}

static int refused(Trial *t) {
  Verdict v = VERDICTS;
  return !verify_execution((View){t->pin.p, t->pin.n},
                           (View){t->statement.p, t->statement.n},
                           (View){t->proof.p, t->proof.n}, &v) && v == VERDICTS;
}

static int damage(Trial *t, Buffer *b, size_t at, int repin) {
  Hash other;
  Buffer keep = t->pin;
  int bad;
  if (at >= b->n || !accepted(t)) return 0;
  b->p[at] ^= 1;
  if (repin) {
    if (!pin_claim(t->suite, (View){b->p, b->n}, &other)) return 0;
    t->pin.p = other.b;
  }
  bad = !refused(t);
  b->p[at] ^= 1;
  t->pin = keep;
  if (bad) fprintf(stderr, "accepted mutation %u at %zu\n", t->controls, at);
  ++t->controls;
  return !bad;
}

static int different_size(Trial *t, Buffer *b, size_t n) {
  size_t keep = b->n;
  int bad;
  if (!accepted(t)) return 0;
  b->n = n;
  bad = !refused(t);
  b->n = keep;
  ++t->controls;
  return !bad;
}

static int noncanonical(Trial *t, size_t pos) {
  unsigned char keep[4];
  int ok;
  if (!accepted(t) || pos > t->proof.n-4) return 0;
  memcpy(keep, t->proof.p+pos, 4);
  put32(t->proof.p+pos, P);
  ok = refused(t);
  memcpy(t->proof.p+pos, keep, 4);
  ++t->controls;
  return ok;
}

static int controls(Trial *t) {
  unsigned i;
  size_t n = t->proof.n;
  Hash id;
  if (n != proof_bytes() || n > PROOF_CAP || n < 1024 ||
      t->statement.n != CLAIM_SIZE || t->pin.n != PIN_SIZE || !accepted(t)) return 0;
  for (i = 0; i < SUITES; ++i) {
    if (!proof_profile((Suite)i, &id)) return 0;
    if (!memcmp(id.b, t->statement.p, PIN_SIZE)) break;
  }
  if (i == SUITES) return 0;
  t->suite = (Suite)i;
  for (i = 0; i <= HASH_COUNT; ++i)
    if (!damage(t, &t->statement, 64u * i, 0) ||
        !damage(t, &t->statement, 64u * i, 1)) return 0;
  if (!damage(t, &t->pin, 17, 0) ||
      !different_size(t, &t->pin, PIN_SIZE - 1) ||
      !different_size(t, &t->pin, PIN_SIZE + 1) ||
      !different_size(t, &t->statement, CLAIM_SIZE - 1) ||
      !different_size(t, &t->statement, CLAIM_SIZE + 1) ||
      !different_size(t, &t->proof, 0) ||
      !different_size(t, &t->proof, n - 1) ||
      !different_size(t, &t->proof, n + 1) ||
      !different_size(t, &t->proof, PROOF_CAP + 1)) return 0;
  /* First commitments, last polynomial, opened rows, siblings and last fold. */
  if (!damage(t, &t->proof, 0, 0) || !damage(t, &t->proof, 64, 0) ||
      !damage(t, &t->proof, 128, 0) || !damage(t, &t->proof, 1024, 0) ||
      !damage(t, &t->proof, 2048, 0) || !damage(t, &t->proof, n / 2, 0) ||
      !damage(t, &t->proof, n - 1, 0) ||
      !noncanonical(t, (TREES-1)*PIN_SIZE) ||
      !noncanonical(t, (TREES-1)*PIN_SIZE + LAST*EXT*4)) return 0;
  return accepted(t);
}

int main(int argc, char **argv) {
  Trial t = {0};
  int ok = argc == 4 && read_bound(argv[1], PIN_SIZE, &t.pin) &&
           read_bound(argv[2], CLAIM_SIZE, &t.statement) &&
           read_bound(argv[3], PROOF_CAP, &t.proof) && controls(&t);
  free(t.pin.p);
  free(t.statement.p);
  free(t.proof.p);
  if (!ok) {
    fprintf(stderr, "proof control failed after %u checks\n", t.controls);
    return 1;
  }
  return printf("%u refusals after valid proofs. " BOUNDARY "\n", t.controls) < 0 ||
         fflush(stdout) != 0;
}
