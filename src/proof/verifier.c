#include "proof/proof.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  static const char *const verdicts[VERDICTS] = {
    "scalar returned", "rule picked", "grammar exhausted", "no winner",
    "counterexample", "bounded observation", "stale input", "tool refusal",
    "extraction failed", "unsupported semantics", "budget exhausted",
    "malformed input", "ambiguous result", "whole search replayed"
  };
  Buffer pin = {0}, claim = {0}, proof = {0};
  Verdict v = VERDICTS;
  int ok = argc == 4 && read_bound(argv[1], PIN_SIZE, &pin) &&
           read_bound(argv[2], CLAIM_SIZE, &claim) &&
           read_bound(argv[3], proof_bytes(), &proof) &&
           verify_execution((View){pin.p, pin.n}, (View){claim.p, claim.n},
                            (View){proof.p, proof.n}, &v);
  free(pin.p);
  free(claim.p);
  free(proof.p);
  if (!ok || (unsigned)v >= VERDICTS) {
    fprintf(stderr, "No verified execution. " BOUNDARY "\n");
    return 1;
  }
  if (printf("Verified against supplied pin. %s. " BOUNDARY "\n", verdicts[v]) < 0 ||
      fflush(stdout) != 0) return 2;
  return 0;
}
