/* The Ligero prover does not read the STARK key, pin, proof or marker. */
#include "ligero/private.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ligero_prove_files(const char *dir, const char *dst) {
  Buffer pin = {0}, claim = {0}, raw = {0}, key = {0}, proof = {0};
  Trace *t = calloc(1, sizeof *t);
  Hash seed, expected;
  int ok = t && dir && dst && bound_in(dir, "ligero.pin", PIN_SIZE, &pin) &&
           pin.n == PIN_SIZE && bound_in(dir, "claim", CLAIM_SIZE, &claim) &&
           claim.n == CLAIM_SIZE && bound_in(dir, "ligero.key", PIN_SIZE, &key) &&
           key.n == PIN_SIZE && bound_in(dir, "execution.rxt", TRACE_LIMIT, &raw) &&
           decode_trace((View){raw.p, raw.n}, t) && !memcmp(claim.p, raw.p+24, CLAIM_SIZE);
  if (ok) {
    memcpy(seed.b, key.p, PIN_SIZE);
    memcpy(expected.b, pin.p, PIN_SIZE);
    ok = lg_prove(LG_SUITE, t, (View){raw.p, raw.n}, seed, expected, dir, &proof) &&
         write_new(dst, (View){proof.p, proof.n});
  }
  discard_trace(t);
  free(pin.p);
  free(claim.p);
  free(raw.p);
  free(key.p);
  free(proof.p);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3 || !ligero_prove_files(argv[1], argv[2])) {
    fprintf(stderr, "No Ligero proof issued. " BOUNDARY "\n");
    return 1;
  }
  return puts("Ligero proof written, verification pending. " BOUNDARY) < 0 ||
         fflush(stdout) != 0 ? 2 : 0;
}
