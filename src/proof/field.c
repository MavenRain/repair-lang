#include "proof/field.h"
#include <string.h>

F power(F a, uint32_t e) {
  F z = 1;
  for (; e; e >>= 1) {
    if (e & 1u) z = times(z, a);
    a = times(a, a);
  }
  return z;
}

F root(unsigned order) {
  if (!order || (order & (order - 1u)) || order > (1u << 27)) return 0;
  return power(GENERATOR, (P - 1u) / order);
}

E embed(F f) {
  E a = {{0}};
  a.v[0] = f;
  return a;
}

E add(E a, E b) {
  unsigned i;
  for (i = 0; i < EXT; ++i) a.v[i] = plus(a.v[i], b.v[i]);
  return a;
}

E sub(E a, E b) {
  unsigned i;
  for (i = 0; i < EXT; ++i) a.v[i] = minus(a.v[i], b.v[i]);
  return a;
}

E scale(E a, F k) {
  unsigned i;
  for (i = 0; i < EXT; ++i) a.v[i] = times(a.v[i], k);
  return a;
}

int same(E a, E b) {
  unsigned i;
  F d = 0;
  for (i = 0; i < EXT; ++i) d |= a.v[i] ^ b.v[i];
  return d == 0;
}

/* X^10 = 31. Four products of canonical residues plus one residue
   are below 2^64. Reduce each group before adding another. */
E mul(E a, E b) {
  uint64_t c[2 * EXT - 1] = {0};
  E r;
  unsigned i, j;
  for (i = 0; i < EXT; ++i) {
    for (j = 0; j < EXT; ++j) c[i+j] += (uint64_t)a.v[i] * b.v[j];
    if ((i & 3u) == 3u)
      for (j = i+1; j < i+EXT; ++j) c[j] %= P;
  }
  for (i = 0; i < EXT-1; ++i)
    r.v[i] = plus((F)(c[i] % P), times(GENERATOR, (F)(c[i+EXT] % P)));
  r.v[EXT-1] = (F)(c[EXT-1] % P);
  return r;
}

/* Solve multiplication by a against the constant polynomial one. */
int inverse(E a, E *out) {
  F mat[EXT][EXT+1] = {{0}};
  unsigned i, j, k;
  if (!out) return 0;
  for (j = 0; j < EXT; ++j)
    for (i = 0; i < EXT; ++i)
      mat[(i+j) % EXT][j] = i+j < EXT ? a.v[i] : times(GENERATOR, a.v[i]);
  mat[0][EXT] = 1;
  for (i = 0; i < EXT; ++i) {
    F inv;
    for (k = i; k < EXT && !mat[k][i]; ++k) {}
    if (k == EXT) return 0;
    if (k != i)
      for (j = i; j <= EXT; ++j) {
        F f = mat[i][j];
        mat[i][j] = mat[k][j];
        mat[k][j] = f;
      }
    inv = power(mat[i][i], P-2);
    for (j = i; j <= EXT; ++j) mat[i][j] = times(mat[i][j], inv);
    for (k = 0; k < EXT; ++k) {
      F f = mat[k][i];
      if (k != i)
        for (j = i; j <= EXT; ++j)
          mat[k][j] = minus(mat[k][j], times(f, mat[i][j]));
    }
  }
  for (i = 0; i < EXT; ++i) out->v[i] = mat[i][EXT];
  return 1;
}

int transform(F *a, unsigned n, int back) {
  unsigned i, j, len;
  if (!a || !root(n)) return 0;
  for (i = 1, j = 0; i < n; ++i) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      F f = a[i];
      a[i] = a[j];
      a[j] = f;
    }
  }
  for (len = 2; len <= n; len <<= 1) {
    F w = root(len);
    if (back) w = power(w, P-2);
    for (i = 0; i < n; i += len) {
      F z = 1;
      for (j = i; j < i + len/2; ++j) {
        F x = a[j], y = times(a[j+len/2], z);
        a[j] = plus(x, y);
        a[j+len/2] = minus(x, y);
        z = times(z, w);
      }
    }
  }
  if (back) {
    F r = power(n, P-2);
    for (i = 0; i < n; ++i) a[i] = times(a[i], r);
  }
  return 1;
}

/* Input is n trace values followed by t fresh coefficients. Interpolate,
   add (X^n-1) times the mask, and evaluate on shift times the m roots. */
int extend(F *a, unsigned n, unsigned t, unsigned m, F shift) {
  unsigned i;
  F z = 1;
  if (!a || !shift || shift >= P || !root(m) || n > m || t > n ||
      t > m - n || !transform(a, n, 1)) return 0;
  for (i = 0; i < t; ++i) a[i] = minus(a[i], a[n+i]);
  for (i = 0; i < n+t; ++i) {
    a[i] = times(a[i], z);
    z = times(z, shift);
  }
  memset(a+n+t, 0, (m-n-t)*sizeof *a);
  return transform(a, m, 0);
}
