#include "proof/field.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "field check failed at %d\n", __LINE__); return 1; } } while (0)

/* Construct two different traces with exactly the same eight openings,
   including opposite points and a wrap. Interpolate the second mask
   independently of the implementation's transform. */
static int mask_openings(void) {
  static const unsigned at[] = {0,64,3,67,63,127,2,66};
  F first[128] = {0}, second[128] = {0}, other[128] = {0};
  F x[8], target[8], w = root(128);
  unsigned i, j, k;
  for (i = 0; i < 16; ++i) {
    first[i] = 31+i*i;
    second[i] = other[i] = 41+2*i;
    if (i < 8) first[16+i] = P-1-i;
  }
  if (!extend(first, 16, 8, 128, GENERATOR) ||
      !extend(second, 16, 0, 128, GENERATOR)) return 0;
  for (i = 0; i < 8; ++i) {
    F diff, vanishes;
    x[i] = times(GENERATOR, power(w, at[i]));
    vanishes = minus(power(x[i], 16), 1);
    if (!vanishes) return 0;
    diff = minus(first[at[i]], second[at[i]]);
    target[i] = times(diff, power(vanishes, P-2));
  }
  for (i = 0; i < 8; ++i) {
    F basis[8] = {1}, den = 1, coeff;
    unsigned degree = 0;
    for (j = 0; j < 8; ++j) if (i != j) {
      den = times(den, minus(x[i], x[j]));
      for (k = ++degree; k; --k) basis[k] = minus(basis[k-1], times(x[j], basis[k]));
      basis[0] = minus(0, times(x[j], basis[0]));
    }
    if (!den) return 0;
    coeff = times(target[i], power(den, P-2));
    for (k = 0; k < 8; ++k) other[16+k] = plus(other[16+k], times(basis[k], coeff));
  }
  if (!extend(other, 16, 8, 128, GENERATOR)) return 0;
  for (i = 0; i < 8; ++i) if (first[at[i]] != other[at[i]]) return 0;
  return 1;
}

int main(void) {
  F a[128] = {0}, b[128], z = GENERATOR, w;
  E x = {{0,1}}, y = {{0}}, v = {{0}}, t = {{0}}, inv;
  unsigned i, j;
  CHECK(power(GENERATOR, P - 1) == 1);
  CHECK(power(GENERATOR, (P - 1) / 2) != 1 && power(GENERATOR, (P - 1) / 3) != 1 &&
        power(GENERATOR, (P - 1) / 5) != 1);
  CHECK(root(0) == 0 && root(7) == 0);
  CHECK(plus(P - 1, P - 1) == P - 2 && minus(0, 1) == P - 1 && times(P - 1, P - 1) == 1);
  CHECK(!inverse(y, &inv));
  t = embed(1);
  for (i = 0; i < EXT; ++i) {
    t = mul(t, x);
    y.v[i] = P - 1 - i;
    v.v[i] = (12345678u * i + 12345u) % P;
  }
  CHECK(same(t, embed(GENERATOR)));
  CHECK(inverse(y, &inv) && same(mul(inv, y), embed(1)));
  CHECK(same(mul(v, add(x, y)), add(mul(v, x), mul(v, y))));
  CHECK(same(mul(mul(x, v), y), mul(x, mul(v, y))));
  CHECK(!transform(a, 3, 0) && !extend(a, 8, 8, 16, 0));
  for (i = 0; i < 32; ++i) a[i] = b[i] = P - 1 - i;
  CHECK(transform(a, 32, 0) && transform(a, 32, 1));
  for (i = 0; i < 32; ++i) CHECK(a[i] == b[i]);
  CHECK(extend(a, 32, 0, 128, GENERATOR));
  w = root(128);
  CHECK(transform(b, 32, 1));
  for (i = 0; i < 128; ++i) {
    F want = 0;
    for (j = 32; j; --j) want = plus(times(want, z), b[j - 1]);
    CHECK(a[i] == want);
    z = times(z, w);
  }
  CHECK(mask_openings());
  return puts("generator, extension, inverse, transforms, coset and opening mask checks passed") < 0 ||
         fflush(stdout) != 0;
}
