/* Same fixed-size circuit for each suite. No fixture files or Rust answers. */
#include "proof/trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>

/* getrusage reports ru_maxrss in bytes on macOS and in KiB elsewhere. */
#ifdef __APPLE__
#define RSS_UNIT "bytes"
#else
#define RSS_UNIT "KiB"
#endif

static double seconds(clock_t a, clock_t b) {
  return ((double)b - (double)a) / CLOCKS_PER_SEC;
}

static int measure(Suite suite, const char *dir, Hasher *h, Trace *t, Buffer *proof) {
  unsigned char bytes[CLAIM_SIZE];
  View encoded = {bytes, sizeof bytes};
  Hash key, pin;
  Builder b;
  Wire x, y;
  unsigned i;
  clock_t start_at, indexed, proved, checked;
  struct rusage u;
  Verdict got = VERDICTS;
  if (!start(&b, t)) return 0;
  x = fixed_wire(&b, 123);
  y = fixed_wire(&b, 987);
  for (i = 0; i < N/4; ++i) {
    Wire tmp = multiply(&b, x, y);
    x = linear(&b, tmp, 1, x, 2, 17);
    y = linear(&b, y, 2, x, 1, 0);
  }
  assert_wire(&b, x, x);
  if (!finish(&b, is_value(&b, x, value(&b, x))) ||
      !proof_profile(suite, t->claim.field+PROFILE) || !seed_private(&key)) return 0;
  for (i = GUEST; i < INDEX; ++i) {
    unsigned char marker = (unsigned char)i;
    View v = {&marker, 1};
    if (!digest(h, "synthetic test", &v, 1, t->claim.field+i)) return 0;
  }
  start_at = clock();
  if (!index_root(t, h, key, &t->claim.field[INDEX])) return 0;
  pack_claim(&t->claim, bytes);
  if (!pin_claim(suite, encoded, &pin)) return 0;
  indexed = clock();
  if (!prove(t, h, key, encoded, proof)) {
    fputs("synthetic proof generation failed\n", stderr);
    return 0;
  }
  proved = clock();
  if (!verify_execution((View){pin.b, PIN_SIZE}, encoded, (View){proof->p, proof->n}, &got) ||
      got != t->claim.verdict) {
    fputs("synthetic proof verification failed\n", stderr);
    return 0;
  }
  checked = clock();
  if (start_at == (clock_t)-1 || indexed == (clock_t)-1 ||
      proved == (clock_t)-1 || checked == (clock_t)-1 || getrusage(RUSAGE_SELF, &u)) return 0;
  if (dir && (!write_in(dir, "pin", (View){pin.b, PIN_SIZE}) ||
              !write_in(dir, "claim", encoded) ||
              !write_in(dir, "proof", (View){proof->p, proof->n}))) return 0;
  return printf("synthetic %s rows=%u gates=%u bytes=%zu CPU seconds index=%.6f prove=%.6f verify=%.6f maxrss=%ld %s\n",
                suite == SHA2_512 ? "SHA-512" : "BLAKE2b-512", N, t->count, proof->n,
                seconds(start_at, indexed), seconds(indexed, proved), seconds(proved, checked),
                (long)u.ru_maxrss, RSS_UNIT) > 0 && fflush(stdout) == 0;
}

int main(int argc, char **argv) {
  Hasher h;
  Suite suite;
  Trace *t;
  Buffer proof = {0};
  int ok;
  if (argc < 2 || argc > 3) return 2;
  if (!strcmp(argv[1], "sha512")) suite = SHA2_512;
  else if (!strcmp(argv[1], "blake2b")) suite = BLAKE2_512;
  else return 2;
  if (!hash_init(&h, suite)) return 1;
  t = calloc(1, sizeof *t);
  ok = t && measure(suite, argc == 3 ? argv[2] : NULL, &h, t, &proof);
  hash_clear(&h);
  free(proof.p);
  discard_trace(t);
  return ok ? 0 : 1;
}
