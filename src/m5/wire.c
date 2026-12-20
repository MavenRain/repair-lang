#include "m5/wire.h"
#include <limits.h>
#include <stdarg.h>

int digest(const void *src, size_t len, StoreHash *out) {
  Sha256 h;
  sha_init(&h);
  if (!sha_update(&h, src, len)) return 0;
  sha_finish(&h, out);
  return 1;
}

int pinned(const char *input, const char *hash) {
  StoreHash result;
  return input && digest(input, strlen(input), &result) && !strcmp(result.tag + 7, hash);
}

int object_id(CommitId *out, const char *s) {
  if (!s || strlen(s) != 40 || strspn(s, "0123456789abcdef") != 40 ||
      strspn(s, "0") == 40) return 0;
  memcpy(out->oid, s, 41);
  return 1;
}

int number(const char *s, unsigned *out) {
  unsigned value = 0;
  if (!s || !*s || (s[0] == '0' && s[1])) return 0;
  while (*s) {
    unsigned digit = (unsigned char)*s++ - (unsigned)'0';
    if (digit > 9 || value > (UINT_MAX - digit) / 10) return 0;
    value = value * 10 + digit;
  }
  *out = value;
  return 1;
}

char *take(char **input, char sep) {
  char *s = *input, *split;
  if (!s || !sep) return NULL;
  split = strchr(s, sep);
  if (split) *split++ = 0;
  *input = split;
  return s;
}

/* The caller supplies n + 1 bytes, with a terminator. No JSON string
   or Git header contains a literal newline-delimited M5 separator. */
M5Status packet(char *data, size_t n, char **fields, size_t count) {
  size_t i;
  if (n > M5_CAP) return M5_LIMIT;
  if (!count || data[n] || memchr(data, 0, n)) return M5_BAD;
  for (i = 0; i < count; ++i) {
    char *end = strstr(data, "\nM5\n");
    if ((end != NULL) != (i + 1 < count)) return M5_BAD;
    fields[i] = data;
    if (end) {
      *end = 0;
      data = end + 4;
    }
  }
  return M5_OK;
}

M5Status receive(char **fields, size_t count) {
  static char data[M5_CAP + 1];
  size_t n = fread(data, 1, sizeof data, stdin);
  if (ferror(stdin)) return M5_TOOL;
  if (n > M5_CAP) return M5_LIMIT;
  data[n] = 0;
  return packet(data, n, fields, count);
}

M5Status append_line(Report *r, const char *fmt, ...) {
  va_list args;
  int n;
  if (!r || !fmt) return M5_BAD;
  if (r->size > M5_CAP) return M5_LIMIT;
  va_start(args, fmt);
  n = vsnprintf(r->data + r->size, sizeof r->data - r->size, fmt, args);
  va_end(args);
  if (n < 0) {
    r->data[r->size] = 0;
    return M5_TOOL;
  }
  if ((size_t)n > M5_CAP - r->size) {
    r->data[r->size] = 0;
    return M5_LIMIT;
  }
  r->size += (size_t)n;
  return M5_OK;
}

int deliver(M5Status status, const Report *r) {
  const char *why = "invalid";
  switch (status) {
    case M5_OK:
      if (r->size <= M5_CAP && fwrite(r->data, 1, r->size, stdout) == r->size &&
          !fflush(stdout)) return 0;
      return 2;
    case M5_BAD: break;
    case M5_LIMIT: why = "budget"; break;
    case M5_STALE: why = "stale"; break;
    case M5_TOOL: why = "tool"; break;
    case M5_UNSUPPORTED: why = "unsupported"; break;
  }
  if (fprintf(stderr, "m5: unresolved %s\n", why) < 0) return 2;
  return 1;
}
