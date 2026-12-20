#include "m6/m6.h"

static int parse_span(char **line, M1Span *out) {
  unsigned start, end;
  if (!number(take(line, '\t'), &start) || !number(take(line, '\t'), &end) ||
      start >= end || end > M1_SOURCE_CAP) return 0;
  out->start = start;
  out->end = end;
  return 1;
}

const char *condition_type(S14Language language, Guard op) {
  if (language == S14_RUST) return "bool";
  return op == EQ || op == NE ? "Bool" : "Prop";
}

M1Status lean_sites(const char *text, GuardSite *sites) {
  char buffer[M6_LOCATIONS], *cursor = buffer;
  size_t i, size;
  if (!text || !sites) return M1_SCOPE;
  size = strlen(text);
  if (size >= sizeof buffer) return M1_BUDGET;
  memcpy(buffer, text, size + 1);
  for (i = 0; i < M6_GATES; ++i) {
    GuardSite *s = &sites[i];
    char *row = take(&cursor, '\n'), *name = take(&row, '\t');
    char *type;
    if (!name || strcmp(name, i ? "further" : "initial") ||
        !parse_span(&row, &s->decl) || !parse_span(&row, &s->selection) ||
        !parse_span(&row, &s->tree)) return M1_SCOPE;
    type = take(&row, '\t');
    if (!type || !parse_span(&row, &s->condition) || !parse_span(&row, &s->token) ||
        !guard_at(take(&row, '\t'), &s->op) ||
        strcmp(type, condition_type(S14_LEAN, s->op)) ||
        !parse_span(&row, &s->left.binding) || !parse_span(&row, &s->right.binding) ||
        !parse_span(&row, &s->left.annotation) || !parse_span(&row, &s->left.use) ||
        !parse_span(&row, &s->right.use) || row) return M1_SCOPE;
    s->right.annotation = s->left.annotation;
  }
  return cursor && !*cursor ? M1_OK : M1_SCOPE;
}

static int inside(M1Span outer, M1Span inner) {
  return outer.start <= inner.start && inner.start < inner.end && inner.end <= outer.end;
}

static int at(M1Bytes src, M1Span r, const char *s) {
  return s && r.end <= src.len && r.start < r.end &&
         r.end - r.start == strlen(s) && !memcmp(src.data + r.start, s, strlen(s));
}

static int equal_span(M1Span a, M1Span b) {
  return a.start == b.start && a.end == b.end;
}

static int authentic(const Scope *p, unsigned i) {
  const GuardSite *s = &p->sites[i];
  M1Bytes src = p->source;
  const Argument *x = &s->left, *y = &s->right;
  const char *word = p->language == S14_LEAN ? "UInt32" : "u32";
  if (s->decl.end > src.len || !inside(s->decl, s->selection) ||
      !inside(s->decl, s->tree) || !inside(s->tree, s->condition) ||
      !inside(s->condition, s->token) ||
      !inside(s->decl, x->binding) || !inside(s->decl, y->binding) ||
      !inside(s->decl, x->annotation) || !inside(s->decl, y->annotation) ||
      !inside(s->condition, x->use) || !inside(s->condition, y->use) ||
      s->selection.end > x->binding.start || x->binding.end > y->binding.start ||
      x->binding.end > x->annotation.start || y->binding.end > y->annotation.start ||
      y->annotation.end > s->tree.start || x->use.start != s->condition.start ||
      y->use.end != s->condition.end || x->use.end > s->token.start ||
      s->token.end > y->use.start) return 0;
  if (p->language == S14_LEAN) {
    if (!equal_span(x->annotation, y->annotation) ||
        s->tree.start >= s->condition.start || s->condition.end >= s->tree.end ||
        s->tree.end - s->tree.start < 7 ||
        memcmp(src.data + s->tree.start, "if", 2) ||
        memcmp(src.data + s->tree.end - 5, "false", 5)) return 0;
  } else if (x->annotation.end > y->binding.start ||
             !equal_span(s->tree, s->condition)) return 0;
  return at(src, s->selection, i ? "further" : "initial") &&
         at(src, x->binding, "n") && at(src, y->binding, "limit") &&
         at(src, x->annotation, word) && at(src, y->annotation, word) &&
         at(src, x->use, "n") && at(src, y->use, "limit") &&
         at(src, s->token, guard_text(s->op));
}

static int ascii_source(M1Bytes src) {
  size_t i;
  for (i = 0; i < src.len; ++i) {
    unsigned char c = src.data[i];
    if (c > 126 || (c < 32 && c != '\n' && c != '\t')) return 0;
  }
  return 1;
}

M1Status m6_packet(char *data, size_t n, char **fields, size_t count) {
  size_t i, pos = 0, dst = 0;
  if (n > M5_CAP) return M1_BUDGET;
  if (!data || !fields || !count || data[n] || memchr(data, 0, n))
    return M1_MISMATCH;
  for (i = 0; i < count; ++i) {
    size_t len = 0, digits = 0;
    while (pos < n && data[pos] != ':') {
      unsigned c = (unsigned char)data[pos];
      if (c < '0' || c > '9' || (digits && !len) ||
          len > (M5_CAP - (size_t)(c - '0')) / 10u)
        return M1_MISMATCH;
      len = len * 10u + (size_t)(c - '0');
      ++digits;
      ++pos;
    }
    if (!digits || pos == n || data[pos] != ':' || len > n - pos - 1)
      return M1_MISMATCH;
    ++pos;
    fields[i] = data + dst;
    if (len) memmove(data + dst, data + pos, len);
    data[dst + len] = 0;
    pos += len;
    dst += len + 1;
  }
  return pos == n ? M1_OK : M1_MISMATCH;
}

M1Status check_sites(Scope *p) {
  if (!p || !p->source.data || !p->source.len) return M1_SCOPE;
  if (p->source.len > M1_SOURCE_CAP) return M1_BUDGET;
  if (p->language != S14_RUST && p->language != S14_LEAN) return M1_UNSUPPORTED;
  if (!ascii_source(p->source)) return M1_UNSUPPORTED;
  if (p->sites[0].decl.end > p->sites[1].decl.start) return M1_OVERLAP;
  if (!authentic(p, 0) || !authentic(p, 1)) return M1_SCOPE;
  return digest(p->source.data, p->source.len, &p->digest) ? M1_OK : M1_TOOL;
}

static M1Status resolve(Scope *p, S14Language l, const char *src, const char *ranges) {
  M1Status status;
  if (!src) return M1_SCOPE;
  p->language = l;
  p->source.data = (const unsigned char *)src;
  p->source.len = strlen(src);
  if (p->source.len > M1_SOURCE_CAP) return M1_BUDGET;
  if (!ascii_source(p->source)) return M1_UNSUPPORTED;
  status = l == S14_LEAN ? lean_sites(ranges, p->sites) : rust_sites(p->source, p->sites);
  return status == M1_OK ? check_sites(p) : status;
}

M1Status resolve_sources(const char *revision, const char *rust, const char *lean,
                         const char *locations, SourcePair *out) {
  SourcePair p = {0};
  M1Status status;
  if (!out || !revision || strlen(revision) != HASH_CHARS || !valid_hash(revision))
    return M1_STALE;
  memcpy(p.revision.tag, revision, sizeof p.revision.tag);
  status = resolve(&p.rust, S14_RUST, rust, NULL);
  if (status != M1_OK) return status;
  status = resolve(&p.lean, S14_LEAN, lean, locations);
  if (status != M1_OK) return status;
  if (p.rust.sites[0].op != p.lean.sites[0].op ||
      p.rust.sites[1].op != p.lean.sites[1].op) return M1_MISMATCH;
  *out = p;
  return M1_OK;
}
