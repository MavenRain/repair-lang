/* Canonical wire types. All lengths count bytes. */
#include "m3/internal.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *m3_status(M3Status s) {
  switch (s) {
    case M3_OK: return "ok";
    case M3_INVALID: return "invalid-history";
    case M3_STALE: return "stale-input";
    case M3_TYPE: return "incompatible-type";
    case M3_SCOPE: return "outside-scope";
    case M3_BINDING: return "binding-mismatch";
    case M3_NO_MATCH: return "no-match";
    case M3_UNSUPPORTED: return "unsupported-semantics";
    case M3_SYNTAX: return "syntax";
    case M3_BUDGET: return "budget-exhausted";
    case M3_TOOL: return "tool-refusal";
    case M3_OVERLAP: return "training-overlap";
  }
  return "tool-refusal";
}

int m3_write(M3Buffer *out, const char *format, ...) {
  int n;
  va_list args;
  if (!out->data || out->len >= out->cap) return 0;
  va_start(args, format);
  n = vsnprintf((char *)out->data + out->len, out->cap - out->len, format, args);
  va_end(args);
  if (n < 0 || (size_t)n >= out->cap - out->len) return 0;
  out->len += (size_t)n;
  return 1;
}

int m3_equal(M1Bytes a, M1Bytes b) {
  return a.len == b.len && (!a.len || !memcmp(a.data, b.data, a.len));
}

int m3_digest(M1Bytes src, M1Span span, StoreHash *hash) {
  M1Bytes part;
  if (!src.data || span.start > span.end || span.end > src.len) return 0;
  part.data = src.data + span.start;
  part.len = span.end - span.start;
  return m1_hash(part, hash);
}

static int digit(unsigned char c) { return c >= '0' && c <= '9'; }
static int letter(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int m3_ident(const char *s) {
  size_t i;
  if (!s) return 0;
  for (i = 0; i < M1_IDENT_CAP; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (!c) return i != 0 && !(i == 1 && s[0] == '_');
    if (!letter(c) && c != '_' && !(i && digit(c))) return 0;
  }
  return 0;
}

/* Relative Rust paths only, with no option or pathspec syntax. */
int m3_path(const char *s) {
  size_t i, start = 0;
  if (!s) return 0;
  for (i = 0; i < M3_PATH; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (!c) return i - start > 3 && !strcmp(s + i - 3, ".rs");
    if (c == '/') {
      if (i == start) return 0;
      start = i + 1;
    } else if (!letter(c) && !digit(c) && c != '_' &&
               !(i != start && (c == '-' || c == '.'))) return 0;
  }
  return 0;
}

int m3_number(M1Bytes s, uint32_t *out) {
  size_t i;
  uint32_t n = 0;
  if (!s.len || s.len > 10 || (s.len > 1 && s.data[0] == '0')) return 0;
  for (i = 0; i < s.len; ++i) {
    unsigned char c = s.data[i];
    if (!digit(c) || n > (UINT32_MAX - (c - '0')) / 10u) return 0;
    n = n * 10u + (c - '0');
  }
  *out = n;
  return 1;
}

static int take(M1Bytes *s, unsigned char delimiter, M1Bytes *word) {
  const unsigned char *end;
  if (!s->len || !s->data || !(end = memchr(s->data, delimiter, s->len))) return 0;
  word->data = s->data;
  word->len = (size_t)(end - s->data);
  s->data = end + 1;
  s->len -= word->len + 1;
  return 1;
}

int m3_frame(M1Bytes *s, M1Bytes *value) {
  M1Bytes size;
  uint32_t n;
  if (!take(s, ':', &size) || !m3_number(size, &n) || n > s->len) return 0;
  value->data = s->data;
  value->len = n;
  s->data += n;
  s->len -= n;
  return 1;
}

static int hex(M1Bytes s) {
  size_t i;
  for (i = 0; i < s.len; ++i)
    if (!digit(s.data[i]) && !(s.data[i] >= 'a' && s.data[i] <= 'f')) return 0;
  return 1;
}

int m3_hash_text(M1Bytes s, StoreHash *out) {
  M1Bytes body;
  if (s.len != HASH_CHARS || memcmp(s.data, "sha256:", 7)) return 0;
  body.data = s.data + 7;
  body.len = s.len - 7;
  if (!hex(body)) return 0;
  memcpy(out->tag, s.data, s.len);
  out->tag[s.len] = 0;
  return 1;
}

static int object(M1Bytes *in, M3Commit *id) {
  M1Bytes s;
  if (!take(in, ' ', &s) || s.len != 40 || !hex(s)) return 0;
  memcpy(id->hex, s.data, s.len);
  id->hex[s.len] = 0;
  return strcmp(id->hex, "0000000000000000000000000000000000000000") != 0;
}

static int stamp(M1Bytes *in, unsigned char sep, uint32_t *time) {
  M1Bytes s;
  return take(in, sep, &s) && m3_number(s, time) && *time;
}

static int read_file(M1Bytes *in, M3File *f) {
  M1Bytes path, before, after;
  if (!stamp(in, ' ', &f->time) || !object(in, &f->parent) ||
      !object(in, &f->commit) || !strcmp(f->parent.hex, f->commit.hex) ||
      !take(in, ' ', &path) || path.len >= M3_PATH ||
      !take(in, ' ', &before) || !m3_hash_text(before, &f->before) ||
      !take(in, '\n', &after) || !m3_hash_text(after, &f->after) ||
      !strcmp(f->before.tag, f->after.tag)) return 0;
  memcpy(f->path.text, path.data, path.len);
  f->path.text[path.len] = 0;
  return m3_path(f->path.text);
}

M3Status m3_manifest(M1Bytes in, M3History *h) {
  M1Bytes magic, expected = {(const unsigned char *)"repair-history-1", 16};
  if (!h || !in.data || in.len > 4096 || memchr(in.data, 0, in.len))
    return M3_INVALID;
  memset(h, 0, sizeof *h);
  if (!take(&in, ' ', &magic) || !m3_equal(magic, expected) ||
      !stamp(&in, ' ', &h->cutoff) || !object(&in, &h->tip) ||
      !stamp(&in, '\n', &h->time) || h->time >= h->cutoff) return M3_INVALID;
  while (in.len) {
    M3File *f;
    size_t i;
    if (h->count >= M3_FILES) return M3_BUDGET;
    f = &h->file[h->count];
    if (!read_file(&in, f) || f->time > h->time) return M3_INVALID;
    for (i = 0; i < h->count; ++i) {
      const M3File *p = &h->file[i];
      int order = strcmp(p->commit.hex, f->commit.hex);
      if (p->time > f->time || (p->time == f->time && order > 0) ||
          (!order && (p->time != f->time || strcmp(p->parent.hex, f->parent.hex) ||
                      strcmp(p->path.text, f->path.text) >= 0))) return M3_INVALID;
    }
    ++h->count;
  }
  return h->count ? M3_OK : M3_INVALID;
}
