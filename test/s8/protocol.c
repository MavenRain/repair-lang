/* Check transcript separation, refusal of alternate representatives,
   and the even/odd decomposition with a direct polynomial evaluation. */
#include "proof/protocol.h"
#include <stdio.h>
#include <string.h>

#define VERIFY(x) do { if (!(x)) { fprintf(stderr, "protocol check failed at %d\n", __LINE__); return 0; } } while (0)

static int exercise(Suite suite) {
  Hash a, b, seed = {{0}};
  E z, v = {{1,2,3,4,5,6,7,8,9,10}}, f, g;
  unsigned char raw[4*EXT], encoded[CLAIM_SIZE];
  View parts[2] = {{(const unsigned char *)"a",1},{(const unsigned char *)"bc",2}};
  View msg = {(const unsigned char *)"abc",3};
  Claim claim = {0}, copy;
  Hasher h;
  Suite check;
  unsigned i;
  Stream left, right;
  VERIFY(hash_init(&h, suite));
  VERIFY(digest(&h, "labels", parts, 2, &a) && digest(&h, "labels", &msg, 1, &b));
  VERIFY(memcmp(a.b, b.b, PIN_SIZE));
  VERIFY(digest(&h, "other", parts, 2, &b) && memcmp(a.b, b.b, PIN_SIZE));
  VERIFY(stream_init(&left, &h, seed, 1) && stream_init(&right, &h, seed, 2));
  VERIFY(challenge(&left, &z) && challenge(&right, &f) && !same(z, f));
  put_ext(raw, v);
  VERIFY(get_ext(raw, &z) && same(z, v));
  put32(raw + 4 * (EXT-1), P);
  VERIFY(!get_ext(raw, &z));
  for (i = 1; i <= 20; ++i) {
    F x = times(GENERATOR, power(root(M), i));
    E even = add(v, embed(times(19, times(x, x))));
    E odd = add(embed(8), scale(v, times(x, x)));
    f = add(even, scale(odd, x));
    g = sub(even, scale(odd, x));
    VERIFY(same(fold_pair(f, g, v, power(x, P-2)), add(even, mul(v, odd))));
  }
  VERIFY(proof_profile(suite, &claim.field[PROFILE]));
  for (i = GUEST; i < HASH_COUNT; ++i) claim.field[i] = a;
  claim.verdict = NO_EXTRACTION;
  pack_claim(&claim, encoded);
  msg.p = encoded;
  msg.n = sizeof encoded;
  VERIFY(pin_claim(suite, msg, &b) && claim_type((View){b.b, PIN_SIZE}, msg, &copy, &check));
  VERIFY(check == suite && copy.verdict == NO_EXTRACTION);
  encoded[sizeof encoded - 1] = VERDICTS;
  VERIFY(pin_claim(suite, msg, &b) && !claim_type((View){b.b, PIN_SIZE}, msg, &copy, &check));
  hash_clear(&h);
  return 1;
}

int main(void) {
  if (!exercise(SHA2_512) || !exercise(BLAKE2_512)) return 1;
  return puts("both transcript candidates, encoding and direct fold checks passed") < 0 ||
         fflush(stdout) != 0;
}
