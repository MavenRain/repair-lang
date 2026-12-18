/* Every field is a minimal decimal byte count, a colon and exactly that
   many bytes. Zero is valid only where the consumer permits empty data. */
#include "m2/locate.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

M2Status m2_append(M2Buffer *b, const char *format, ...) {
  int n;
  va_list args;
  if (!format) return M2_INVALID;
  if (!b || !b->data || b->len >= b->cap) return M2_LIMIT;
  va_start(args, format);
  n = vsnprintf(b->data + b->len, b->cap - b->len, format, args);
  va_end(args);
  if (n < 0) return M2_TOOL;
  if ((size_t)n >= b->cap - b->len) return M2_LIMIT;
  b->len += (size_t)n;
  return M2_OK;
}

int m2_frame(M1Bytes *in, M1Bytes *x) {
  size_t n = 0, i = 0;
  if (!in || !in->data || !x || in->len > M2_WIRE) return 0;
  while (i < in->len && in->data[i] != ':') {
    unsigned c = in->data[i];
    if (c < '0' || c > '9' || (i && !n) || n > (M2_WIRE - (c - '0')) / 10u)
      return 0;
    n = n * 10u + (c - '0');
    ++i;
  }
  if (!i || i == in->len || n > in->len - i - 1) return 0;
  x->data = in->data + i + 1;
  x->len = n;
  in->data = x->data + n;
  in->len -= i + 1 + n;
  return 1;
}

int m2_digest(M1Bytes data, StoreHash *sum) {
  return data.len <= M2_WIRE && m1_hash(data, sum);
}

int m2_matches(M1Bytes label, const StoreHash *expected) {
  return label.data && expected && label.len == HASH_CHARS &&
         !memcmp(label.data, expected->tag, HASH_CHARS);
}

static int same(M1Span a, M1Span b) {
  return a.start == b.start && a.end == b.end;
}

M2Status m2_bind(const M2Index *ix, M1Site *out) {
  const M2Anchor *a;
  const M2Definition *d;
  const M2File *f;
  M1Site current;
  M1Status status;
  if (!ix || !out) return M2_INVALID;
  if (ix->phase != M2_RANKED || ix->dependencies != M2_JOINED) return M2_STALE;
  if (!m2_revision(ix)) return M2_STALE;
  if (ix->decision != M2_OK) return ix->decision;
  if (ix->ties != 1 || !ix->nodes || ix->order[0] >= ix->nodes) return M2_STALE;
  a = &ix->node[ix->order[0]];
  if (a->owner >= ix->defs || !a->total) return M2_STALE;
  d = &ix->def[a->owner];
  if (d->file >= ix->files) return M2_STALE;
  f = &ix->file[d->file];
  /* A ranking can cover more sources than this edit profile supports. */
  if (strcmp(f->path, "counter.rs")) return M2_UNSUPPORTED;
  status = m1_discover(f->src, f->path, d->symbol, &current);
  if (status == M1_TOOL) return M2_TOOL;
  if (status == M1_BUDGET) return M2_LIMIT;
  if (status == M1_OVERLAP) return M2_AMBIGUOUS;
  if (status != M1_OK) return M2_UNSUPPORTED;
  if (!same(current.decl, d->decl) || !same(current.expression, a->expression) ||
      !same(current.token, a->token) || strcmp(current.kind, "binary_expression") ||
      strcmp(current.source.tag, f->hash.tag) || strcmp(current.subtree.tag, a->hash.tag))
    return M2_STALE;
  *out = current;
  return M2_OK;
}

static M2Status request(M2Index *ix, const char *verb, M1Bytes in,
                        M2Buffer *out, M2Buffer *scratch) {
  M1Bytes issue, sources, graphs, vectors, expected;
  M2Status s;
  M1Site site;
  if (!m2_frame(&in, &issue) || !m2_frame(&in, &sources)) return M2_INVALID;
  s = m2_sources(ix, sources);
  if (s != M2_OK) return s;
  s = m2_issue(ix, issue);
  if (s != M2_OK) return s;
  if (!strcmp(verb, "documents"))
    return in.len ? M2_INVALID : m2_documents(ix, out);
  if (strcmp(verb, "rank") && strcmp(verb, "bind")) return M2_INVALID;
  if (!m2_frame(&in, &graphs) || !m2_frame(&in, &vectors)) return M2_INVALID;
  s = m2_graphs(ix, graphs);
  if (s != M2_OK) return s;
  s = m2_documents(ix, scratch);
  if (s != M2_OK) return s;
  s = m2_rank(ix, vectors);
  if (s != M2_OK) return s;
  if (!strcmp(verb, "rank")) return in.len ? M2_INVALID : m2_report(ix, out);
  if (!m2_frame(&in, &expected) || in.len) return M2_INVALID;
  scratch->len = 0;
  s = m2_report(ix, scratch);
  if (s != M2_OK) return s;
  if (scratch->len != expected.len || memcmp(scratch->data, expected.data, expected.len))
    return M2_STALE;
  s = m2_bind(ix, &site);
  if (s != M2_OK) return s;
  return m2_append(out, "%s\n%s\n%s\n", site.function, site.source.tag, site.subtree.tag);
}

M2Status m2_request(const char *verb, M1Bytes in, M2Buffer *out) {
  M2Index *ix;
  M2Buffer scratch;
  M2Status status;
  if (!verb || !out || !out->data || !out->cap || out->len) return M2_INVALID;
  if (in.len > M2_WIRE) return M2_LIMIT;
  ix = calloc(1, sizeof *ix);
  if (!ix) return M2_TOOL;
  scratch.len = 0;
  scratch.cap = M2_REPORT;
  scratch.data = malloc(scratch.cap);
  status = scratch.data ? request(ix, verb, in, out, &scratch) : M2_TOOL;
  free(scratch.data);
  free(ix);
  if (status != M2_OK) {
    out->data[0] = 0;
    out->len = 0;
  }
  return status;
}

const char *m2_status(M2Status s) {
  switch (s) {
    case M2_OK: return "unique";
    case M2_INVALID: return "malformed-input";
    case M2_LIMIT: return "budget-exhausted";
    case M2_GRAPH: return "graph-mismatch";
    case M2_STALE: return "stale-anchor";
    case M2_VECTORS: return "embedding-mismatch";
    case M2_SYNTAX: return "invalid-source";
    case M2_UNSUPPORTED: return "unsupported";
    case M2_EMPTY: return "no-evidence";
    case M2_AMBIGUOUS: return "ambiguous";
    case M2_TOOL: return "tool-refusal";
  }
  return "tool-refusal";
}
