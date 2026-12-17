/* Pure bounded adapter. Errand supplies the exact module on stdin and
   immutable word vectors on argv. No files, subprocesses or guest paths. */
#include "roles/roles.h"
#include <stdio.h>
#include <string.h>

/* Decimal unsigned words and signed two's-complement spellings. */
static int number(const char **cursor, uint64_t *word) {
  const char *p = *cursor;
  int negative = *p == '-';
  uint64_t n = 0, limit = negative ? UINT64_C(1) << 63 : UINT64_MAX;
  unsigned digits = 0;
  if (negative) ++p;
  while (*p >= '0' && *p <= '9') {
    unsigned d = (unsigned)(*p++ - '0');
    if (++digits > 20 || n > (limit - d) / 10u || (digits > 1 && !n)) return 0;
    n = n * 10u + d;
  }
  if (!digits || (negative && !n)) return 0;
  *cursor = p;
  *word = negative ? UINT64_C(0) - n : n;
  return 1;
}

int main(int argc, char **argv) {
  unsigned char bytes[ROLE_BYTES + 1];
  uint64_t words[ROLE_FIELDS], replies[128];
  WasmBounds bounds;
  const RoleSpec *spec;
  unsigned role;
  size_t n;
  int i;
  if (argc < 3 || argc > 130) return 2;
  for (role = 0; role < ROLE_COUNT; ++role) {
    spec = role_spec((Role)role);
    if (spec && !strcmp(argv[1], spec->name)) break;
  }
  if (role == ROLE_COUNT || !spec || spec->fields > ROLE_FIELDS) return 2;
  n = fread(bytes, 1, sizeof bytes, stdin);
  if (ferror(stdin) || !feof(stdin) || n > ROLE_BYTES) return 2;
  for (i = 2; i < argc; ++i) {
    unsigned j;
    const char *p = argv[i];
    for (j = 0; j < spec->fields; ++j) {
      if (j && *p++ != ',') return 2;
      if (!number(&p, &words[j])) return 2;
    }
    if (*p) return 2;
    if (!role_eval((Role)role, bytes, n, words, spec->fields, &replies[i-2], &bounds)) {
      fputs("role-host: REFUSE_WASM\n", stderr);
      return 1;
    }
  }
  for (i = 2; i < argc; ++i)
    if (printf("%u\n", (unsigned)replies[i-2]) < 0) return 2;
  return fflush(stdout) ? 2 : 0;
}
