/* Check a zero-context diff against both complete sources. The baseline
   covers all eligible hunks, including changes outside our grammar. */
#include "m3/internal.h"
#include <string.h>

typedef struct { M1Bytes src; size_t pos, lines; } Cursor;
typedef struct { uint32_t start, count; } Lines;

static int prefix(M1Bytes *s, const char *text) {
  size_t n = strlen(text);
  if (n > s->len || memcmp(s->data, text, n)) return 0;
  s->data += n;
  s->len -= n;
  return 1;
}

/* Git supplies the object IDs. The manifest pins the actual file bytes
   by SHA-256. Require full IDs and bind every diff path to that record. */
static int blob_id(M1Bytes *s) {
  size_t i;
  if (s->len < 40) return 0;
  for (i = 0; i < 40; ++i) {
    unsigned char c = s->data[i];
    if ((c < '0' || c > '9') && (c < 'a' || c > 'f')) return 0;
  }
  s->data += 40;
  s->len -= 40;
  return 1;
}

static int git_header(M1Bytes *s, const M3Path *path) {
  return m3_path(path->text) && prefix(s, "diff --git a/") && prefix(s, path->text) &&
         prefix(s, " b/") && prefix(s, path->text) && prefix(s, "\nindex ") &&
         blob_id(s) && prefix(s, "..") && blob_id(s) && prefix(s, " 100644\n--- a/") &&
         prefix(s, path->text) && prefix(s, "\n+++ b/") && prefix(s, path->text) &&
         prefix(s, "\n");
}

static int line(M1Bytes *patch, M1Bytes *out) {
  const unsigned char *nl = memchr(patch->data, '\n', patch->len);
  if (!nl) return 0;
  out->data = patch->data;
  out->len = (size_t)(nl - patch->data) + 1;
  patch->data += out->len;
  patch->len -= out->len;
  return 1;
}

static int number(M1Bytes *s, uint32_t *value) {
  M1Bytes n = {s->data, 0};
  while (n.len < s->len && s->data[n.len] >= '0' && s->data[n.len] <= '9') ++n.len;
  if (!m3_number(n, value)) return 0;
  s->data += n.len;
  s->len -= n.len;
  return 1;
}

static int lines(M1Bytes *s, Lines *rows) {
  rows->count = 1;
  if (!number(s, &rows->start) || (prefix(s, ",") && !number(s, &rows->count)) ||
      (rows->count && !rows->start)) return 0;
  if (rows->count) --rows->start;
  return 1;
}

static int advance(Cursor *c, M1Bytes *out) {
  const unsigned char *nl;
  size_t remaining = c->src.len - c->pos;
  if (!remaining) return 0;
  out->data = c->src.data + c->pos;
  nl = memchr(out->data, '\n', remaining);
  out->len = nl ? (size_t)(nl - out->data) + 1 : remaining;
  c->pos += out->len;
  ++c->lines;
  return 1;
}

static int unchanged(Cursor *a, Cursor *b, Lines x, Lines y) {
  M1Bytes left, right;
  if (a->lines > x.start || b->lines > y.start ||
      x.start - a->lines != y.start - b->lines) return 0;
  while (a->lines < x.start)
    if (!advance(a, &left) || !advance(b, &right) || !m3_equal(left, right)) return 0;
  return 1;
}

static int changed(Cursor *c, M1Bytes *patch, const char *sign, Lines rows, M1Span *span) {
  uint32_t i;
  span->start = c->pos;
  for (i = 0; i < rows.count; ++i) {
    M1Bytes part, source;
    if (!advance(c, &source) || !line(patch, &part) || !prefix(&part, sign)) return 0;
    if (source.data[source.len-1] != '\n') {
      if (!prefix(patch, "\\ No newline at end of file\n")) return 0;
      --part.len;
    }
    if (!m3_equal(part, source)) return 0;
  }
  span->end = c->pos;
  return 1;
}

static int space(unsigned char c) { return c == ' ' || (c >= 9 && c <= 13); }
static int continued(M1Bytes s, size_t at) {
  return at < s.len && (s.data[at] & 192u) == 128u;
}

static M1Span trim(M1Bytes s, M1Span span) {
  while (span.start < span.end && space(s.data[span.start])) ++span.start;
  while (span.start < span.end && space(s.data[span.end-1])) --span.end;
  return span;
}

static int anchor(const M3Tree *tree, M1Span span, char *name, M1Span *at) {
  TSNode n = ts_node_named_descendant_for_byte_range(tree->root, (uint32_t)span.start,
                                                    (uint32_t)span.end);
  const char *kind;
  if (!m3_span(tree->src, n, at) || ts_node_is_missing(n) || m3_is(n, "source_file") ||
      m3_is(n, "line_comment") || m3_is(n, "block_comment") ||
      m3_is(n, "doc_comment") || m3_is(n, "ERROR")) return 0;
  kind = ts_node_type(n);
  if (!kind[0] || strlen(kind) >= M3_KIND) return 0;
  memcpy(name, kind, strlen(kind) + 1);
  return 1;
}

static int event(const M3Tree *old, const M3Tree *now, M3Shape *e) {
  M1Span x = e->old_lines, y = e->new_lines, t;
  M1Bytes a = old->src, b = now->src;
  while (x.start < x.end && y.start < y.end && a.data[x.start] == b.data[y.start]) {
    ++x.start;
    ++y.start;
  }
  while (x.start > e->old_lines.start && (continued(a, x.start) || continued(b, y.start))) {
    --x.start;
    --y.start;
  }
  while (x.start < x.end && y.start < y.end && a.data[x.end-1] == b.data[y.end-1]) {
    --x.end;
    --y.end;
  }
  while (x.end < e->old_lines.end && continued(a, x.end)) {
    ++x.end;
    ++y.end;
  }
  t = trim(a, x);
  y = trim(b, y);
  if (t.start == t.end && y.start == y.end) return 0;
  if (x.start == x.end) {
    if (!x.start || x.end == a.len) return 0;
    --x.start;
    ++x.end;
    while (x.start && continued(a, x.start)) --x.start;
    while (continued(a, x.end)) ++x.end;
  }
  if (!anchor(old, x, e->before, &e->old_anchor)) return 0;
  if (y.start != y.end) return anchor(now, y, e->after, &e->new_anchor);
  memcpy(e->after, "-", 2);
  return 1;
}

M3Status m3_shapes(M3Grammar *g, size_t file, const M3Tree *old, const M3Tree *now,
                   M1Bytes patch, M3Hunks *out) {
  Cursor a = {old->src, 0, 0}, b = {now->src, 0, 0};
  M1Bytes header, x, y;
  out->count = 0;
  if (!git_header(&patch, &g->history.file[file].path)) return M3_INVALID;
  while (patch.len) {
    M3Shape e = {0};
    Lines left, right;
    if (g->nshapes + g->skipped >= M3_HUNKS) return M3_BUDGET;
    if (!line(&patch, &header) || !prefix(&header, "@@ -") || !lines(&header, &left) ||
        !prefix(&header, " +") || !lines(&header, &right) || !prefix(&header, " @@") ||
        (!left.count && !right.count) || !unchanged(&a, &b, left, right) ||
        !changed(&a, &patch, "-", left, &e.old_lines) ||
        !changed(&b, &patch, "+", right, &e.new_lines)) return M3_INVALID;
    out->before[out->count] = e.old_lines;
    out->after[out->count++] = e.new_lines;
    e.file = file;
    e.change = !left.count ? M3_INSERT : !right.count ? M3_DELETE : M3_REPLACE;
    if (event(old, now, &e)) g->shapes[g->nshapes++] = e;
    else ++g->skipped;
  }
  x.data = a.src.data + a.pos;
  x.len = a.src.len - a.pos;
  y.data = b.src.data + b.pos;
  y.len = b.src.len - b.pos;
  return out->count && m3_equal(x, y) ? M3_OK : M3_INVALID;
}
