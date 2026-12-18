/* Time complete proofs of the same 12,296-gate synthetic circuit.
   Each invocation gets its own process, key, masks and maximum RSS. */
#include "ligero/private.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#ifndef LG_CALIBRATION
#error "Only the distinct calibration domain may compare suites"
#endif

static int fixture(Trace *t, Buffer *raw) {
  Builder b;
  Wire x, y;
  unsigned i;
  if (!start(&b, t)) return 0;
  x = fixed_wire(&b, 123);
  y = fixed_wire(&b, 987);
  for (i = 0; i < N/4; ++i) {
    Wire tmp = multiply(&b, x, y);
    x = linear(&b, tmp, 1, x, 2, 17);
    y = linear(&b, y, 2, x, 1, 0);
  }
  assert_wire(&b, x, x);
  return finish(&b, is_value(&b, x, value(&b, x))) && t->count == 12296 &&
         proof_profile(SHA2_512, t->claim.field+PROFILE) &&
         note(t, "synthetic", (View){(const unsigned char *)"timing", 6}) &&
         encode_trace(t, raw);
}

static double seconds(clock_t a, clock_t b) {
  return ((double)b - (double)a)/CLOCKS_PER_SEC;
}

static int measure(Suite suite, Trace *t, View raw, Buffer *proof, const char *dir) {
  struct rusage usage;
  Hash key, pin;
  Verdict v = VERDICTS;
  clock_t begin, indexed, proved, verified;
  View claim = {raw.p+24, CLAIM_SIZE};
  if (!seed_private(&key)) return 0;
  begin = clock();
  if (!lg_index(suite, t, raw, key, &pin)) return 0;
  indexed = clock();
  if (!lg_prove(suite, t, raw, key, pin, NULL, proof)) return 0;
  proved = clock();
  if (!lg_verify_with(suite, (View){pin.b, PIN_SIZE}, claim,
                      (View){proof->p, proof->n}, &v) || v != PICKED) return 0;
  verified = clock();
  if (begin == (clock_t)-1 || indexed < begin || proved < indexed || verified < proved ||
      getrusage(RUSAGE_SELF, &usage)) return 0;
  if (dir && (!write_in(dir, "pin", (View){pin.b, PIN_SIZE}) ||
              !write_in(dir, "claim", claim) ||
              !write_in(dir, "proof", (View){proof->p, proof->n}))) return 0;
  return printf("synthetic %s gates=%u bytes=%zu CPU seconds index=%.6f prove=%.6f "
                "verify=%.6f maxrss=%ld %s\n",
                suite == SHA2_512 ? "SHA-512" : "BLAKE2b-512", t->count, proof->n,
                seconds(begin, indexed), seconds(indexed, proved), seconds(proved, verified),
                (long)usage.ru_maxrss,
#ifdef __APPLE__
                "bytes"
#else
                "KiB"
#endif
               ) > 0 && fflush(stdout) == 0;
}

int main(int argc, char **argv) {
  Trace *t = calloc(1, sizeof *t);
  Buffer raw = {0}, proof = {0};
  Suite suite = SUITES;
  int ok;
  if (argc == 2 || argc == 3) {
    if (!strcmp(argv[1], "sha512")) suite = SHA2_512;
    if (!strcmp(argv[1], "blake2b")) suite = BLAKE2_512;
  }
  ok = t && suite != SUITES && fixture(t, &raw) &&
       measure(suite, t, (View){raw.p, raw.n}, &proof, argc == 3 ? argv[2] : NULL);
  free(raw.p);
  free(proof.p);
  discard_trace(t);
  return ok ? 0 : 1;
}
