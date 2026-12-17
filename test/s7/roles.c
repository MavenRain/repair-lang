/* Synthetic rows. No fixture answer, tool receipt or search code is used. */
#include "roles/roles.h"
#include <stdio.h>
#include <string.h>

#define CHECK(p) do { if (!(p)) { fprintf(stderr, "role test %d failed\n", __LINE__); return 0; } } while (0)

typedef struct { unsigned char data[ROLE_BYTES + 1]; size_t size; } Image;

static int run(const Image *m, Role role, const uint64_t *in, size_t count, uint64_t want) {
  uint64_t got = UINT64_MAX;
  WasmBounds b;
  CHECK(role_eval(role, m->data, m->size, in, count, &got, &b));
  if (got != want) {
    fprintf(stderr, "role %u expected %llu, got %llu\n", (unsigned)role,
            (unsigned long long)want, (unsigned long long)got);
    return 0;
  }
  CHECK(b.functions == 1 && b.max_stack <= WASM_STACK_MAX && b.max_control <= WASM_CONTROL_MAX);
  return 1;
}

static int corrupt(Image *m, Role role, size_t count) {
  uint64_t words[16] = {0}, got;
  WasmBounds b;
  size_t i;
  unsigned calls = 0, ends = 0;
  CHECK(!wasm_certify(m->data, m->size, &b));
  CHECK(!role_eval(role, m->data, m->size, words, count - 1, &got, &b));
  CHECK(!role_eval(role, m->data, m->size, words, count + 1, &got, &b));
  CHECK(!role_eval(role, m->data, m->size, NULL, count, &got, &b));
  CHECK(!role_eval(role, m->data, SIZE_MAX, words, count, &got, &b));
  CHECK(!role_eval(role == ROLE_SEARCH ? ROLE_APPLY : ROLE_SEARCH,
                   m->data, m->size, words, count, &got, &b));
  for (i = 0; i < m->size; ++i)
    CHECK(!role_eval(role, m->data, i, words, count, &got, &b));
  m->data[m->size] = 0;
  CHECK(!role_eval(role, m->data, m->size + 1, words, count, &got, &b));
  for (i = 0; i < m->size; ++i) {
    unsigned char before = m->data[i];
    if (before != 0xff) {
      got = UINT64_MAX;
      m->data[i] = 0xff;
      CHECK(!role_eval(role, m->data, m->size, words, count, &got, &b));
      CHECK(got == UINT64_MAX);
      m->data[i] = before;
    }
    if (before == 0x10 && i + 2 < m->size && !m->data[i+1] && m->data[i+2] == 0x21) {
      ++calls;
      m->data[i+1] = 1; /* Recursive call instead of a host lookup. */
      CHECK(!role_eval(role, m->data, m->size, words, count, &got, &b));
      m->data[i+1] = 0;
    }
    if (before == 0x05 && i + 1 < m->size && m->data[i+1] == 0x42 && calls == count) {
      unsigned char code[] = {0, 0x03, 0x11, 0x28, 0x40, 0x80, 0x82};
      size_t j;
      for (j = 0; j < sizeof code; ++j) {
        m->data[i+1] = code[j];
        CHECK(!role_eval(role, m->data, m->size, words, count, &got, &b));
      }
      m->data[i+1] = 0x42;
      ++ends;
    }
  }
  CHECK(calls == count && ends);
  return 1;
}

static int search(const Image *m) {
  uint64_t x[] = {0,6,6,1,4,1,0,1,2,3,4,5};
  size_t slot, base, i;
  for (base = 0; base < 6; ++base) {
    x[4] = base;
    for (slot = 0; slot <= 6; ++slot) {
      x[0] = slot;
      CHECK(run(m, ROLE_SEARCH, x, 12, slot));
    }
  }
  x[0] = 0;
  for (i = 0; i < 6; ++i) {
    x[1] = i;
    CHECK(run(m, ROLE_SEARCH, x, 12, 14));
  }
  x[1] = 6;
  x[6] = 1; x[7] = 0;
  CHECK(run(m, ROLE_SEARCH, x, 12, 15));
  x[6] = 0; x[7] = 1;
  for (i = 0; i < 12; ++i) {
    uint64_t old = x[i];
    x[i] = old + (UINT64_C(1) << 32);
    CHECK(run(m, ROLE_SEARCH, x, 12, i == 1 ? 14 : i == 3 ? 10 : 15));
    x[i] = old;
  }
  x[0] = UINT64_MAX;
  CHECK(run(m, ROLE_SEARCH, x, 12, 15));
  return 1;
}

static int application(const Image *m) {
  uint64_t x[] = {0,0,0,1,8,8,1,1};
  size_t i, j;
  for (i = 0; i < 6; ++i) {
    x[0] = x[1] = i;
    x[2] = x[4] = x[5] = 6;
    x[6] = 1; x[7] = 0;
    CHECK(run(m, ROLE_APPLY, x, 8, i));
    x[7] = 1;
    CHECK(run(m, ROLE_APPLY, x, 8, 15));
    x[2] = i;
    for (j = 8; j <= 14; ++j) {
      x[4] = x[5] = j;
      x[6] = j != 9;
      CHECK(run(m, ROLE_APPLY, x, 8, j));
      x[6] = j == 9;
      CHECK(run(m, ROLE_APPLY, x, 8, 15));
    }
  }
  x[4] = x[5] = 9; x[6] = 0;
  for (i = 0; i < 8; ++i) {
    uint64_t old = x[i];
    x[i] = UINT64_MAX;
    CHECK(run(m, ROLE_APPLY, x, 8, i == 4 || i == 6 ? 15 : i == 5 ? 11 : 10));
    x[i] = old;
  }
  return 1;
}

static int replay(const Image *m) {
  uint64_t x[16] = {6,8,6,1};
  unsigned mask;
  size_t i, j;
  for (mask = 0; mask < 64; ++mask) {
    uint64_t expected = 7;
    for (i = 0; i < 6; ++i) {
      int pass = (mask & (1u << i)) != 0;
      if (pass) expected = expected == 7 ? i : 16;
      x[4+i] = x[10+i] = pass ? 9 : 8;
    }
    CHECK(run(m, ROLE_REPLAY, x, 16, expected));
    for (i = 0; i < 6; ++i) {
      x[10+i] ^= 1;
      CHECK(run(m, ROLE_REPLAY, x, 16, 10));
      x[10+i] ^= 1;
    }
  }
  for (i = 4; i < 16; ++i) x[i] = 8;
  for (i = 0; i < 6; ++i) {
    for (j = 10; j <= 15; ++j) {
      x[4+i] = x[10+i] = j;
      CHECK(run(m, ROLE_REPLAY, x, 16, j));
    }
    x[4+i] = x[10+i] = 8;
  }
  for (i = 0; i < 16; ++i) {
    uint64_t old = x[i];
    for (j = 5; j < 64; ++j) {
      x[i] = old | (UINT64_C(1) << j);
      CHECK(run(m, ROLE_REPLAY, x, 16, i == 0 || i == 2 ? 15 : 10));
    }
    x[i] = old;
  }
  x[4] = x[10] = UINT64_MAX;
  CHECK(run(m, ROLE_REPLAY, x, 16, 15));
  x[4] = x[10] = 9;
  x[2] = 14;
  CHECK(run(m, ROLE_REPLAY, x, 16, 14));
  x[2] = 6; x[0] = 1;
  CHECK(run(m, ROLE_REPLAY, x, 16, 15));
  return 1;
}

static int check(const char *path, Role r, size_t count, int (*cases)(const Image *)) {
  Image m;
  FILE *file = fopen(path, "rb");
  int ok;
  CHECK(file);
  m.size = fread(m.data, 1, sizeof m.data, file);
  ok = feof(file) && !ferror(file) && m.size && m.size <= ROLE_BYTES;
  CHECK(fclose(file) == 0 && ok);
  CHECK(cases(&m) && corrupt(&m, r, count));
  return 1;
}

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  if (!check(argv[1], ROLE_SEARCH, 12, search) || !check(argv[2], ROLE_APPLY, 8, application) ||
      !check(argv[3], ROLE_REPLAY, 16, replay)) return 1;
  return puts("S7: three role images, malformed bytes, all 64 ballots and every changed row passed") < 0 ? 2 : 0;
}
