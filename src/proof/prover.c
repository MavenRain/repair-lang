#include "proof/trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int make_proof(const char *dir, const char *output, View data, View key,
                      View seal, View claim, View pin) {
  Trace *t;
  Hash seed, want;
  Hasher h;
  Claim public;
  View input[2] = {key, data};
  Buffer proof = {0};
  Suite suite;
  int ok;
  if (!claim_type(pin, claim, &public, &suite) || key.n != PIN_SIZE ||
      seal.n != PIN_SIZE || !hash_init(&h, suite)) return 0;
  t = calloc(1, sizeof *t);
  memcpy(seed.b, key.p, PIN_SIZE);
  ok = t && digest(&h, "private replay", input, 2, &want) &&
       !memcmp(want.b, seal.p, PIN_SIZE) && decode_trace(data, t);
  if (ok) {
    input[1] = (View){t->tape.p, t->tape.n};
    ok = digest(&h, "private inputs and outputs", input, 2, &want) &&
         !memcmp(want.b, public.field[TOOLS].b, PIN_SIZE) &&
         write_in(dir, "spent", pin) && prove(t, &h, seed, claim, &proof) &&
         write_new(output, (View){proof.p, proof.n});
  }
  free(proof.p);
  discard_trace(t);
  hash_clear(&h);
  return ok;
}

int prove_files(const char *dir, const char *output) {
  Buffer raw = {0}, key = {0}, seal = {0}, claim = {0}, pin = {0};
  int ok = bound_in(dir, "pin", PIN_SIZE, &pin) &&
           bound_in(dir, "claim", CLAIM_SIZE, &claim) &&
           bound_in(dir, "private.seal", PIN_SIZE, &seal) &&
           bound_in(dir, "private.key", PIN_SIZE, &key) &&
           bound_in(dir, "execution.rxt", TRACE_LIMIT, &raw) &&
           make_proof(dir, output, (View){raw.p, raw.n}, (View){key.p, key.n},
                      (View){seal.p, seal.n}, (View){claim.p, claim.n}, (View){pin.p, pin.n});
  free(pin.p);
  free(claim.p);
  free(seal.p);
  free(key.p);
  free(raw.p);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3 || !prove_files(argv[1], argv[2])) {
    fprintf(stderr, "No proof issued. " BOUNDARY "\n");
    return 1;
  }
  if (puts("Proof written, verification pending. " BOUNDARY) < 0 ||
      fflush(stdout) != 0) return 2;
  return 0;
}
