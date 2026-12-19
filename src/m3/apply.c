/* The proposal carries the complete ordered match list. Only its first
   member is applied. No external verdict enters this decision. */
#include "m3/internal.h"
#include <string.h>

static M3Status choose(const M3Grammar *g, M3Edit *e) {
  const M3Node *n = &e->site.node;
  size_t i;
  int seen = 0;
  for (i = 0; i < g->nrules; ++i) {
    const M3Pattern *p = &g->rules[i].pattern;
    if (n->op != p->from) continue;
    seen = 1;
    if (p->first != n->atom[0].form || p->second != n->atom[1].form ||
        p->repeated != m3_same(&n->atom[0], &n->atom[1])) continue;
    e->matches[e->count++] = i;
  }
  if (e->count) return M3_OK;
  return seen ? M3_BINDING : M3_NO_MATCH;
}

static int append(M3Edit *e, M1Bytes src, size_t start, size_t end) {
  if (end < start || end > src.len || end - start > sizeof e->output - e->len) return 0;
  memcpy(e->output + e->len, src.data + start, end - start);
  e->len += end - start;
  return 1;
}

static int splice(M1Bytes src, const M3Pattern *p, M3Edit *e) {
  const M3Node *n = &e->site.node;
  M1Span x = n->atom[0].use, y = n->atom[1].use;
  if (p->move == M3_KEEP) {
    const char *to = m3_token(p->to);
    M1Bytes token = {(const unsigned char *)to, strlen(to)};
    return append(e, src, 0, n->token.start) && append(e, token, 0, token.len) &&
           append(e, src, n->token.end, src.len);
  } else {
    M1Span first = p->move == M3_LEFT ? x : y;
    M1Span second = p->move == M3_RIGHT ? y : x;
    return append(e, src, 0, x.start) && append(e, src, first.start, first.end) &&
           append(e, src, x.end, y.start) && append(e, src, second.start, second.end) &&
           append(e, src, y.end, src.len);
  }
}

/* Never bypass the narrower policy on its own input. Reconstruct the
   exact M1 operation and compare the two applications byte for byte. */
static M3Status m1_check(M1Bytes source, M1Bytes after, const M3Pattern *p, M3Edit *e) {
  M1Site site, readback;
  M1Edit edit;
  M1Bytes key;
  size_t len;
  unsigned char out[M1_SOURCE_CAP];
  if (m1_discover(source, e->site.path.text, e->site.node.function, &site) != M1_OK ||
      strcmp(site.subtree.tag, e->site.subtree.tag) ||
      site.expression.start != e->site.node.expr.start ||
      site.expression.end != e->site.node.expr.end) return M3_SCOPE;
  if (m1_bind(&site, site.op, &edit) != M1_OK ||
      m1_operation(source, &edit, e->operation, sizeof e->operation) != M1_OK)
    return M3_BINDING;
  key.data = (const unsigned char *)e->operation;
  key.len = strlen(e->operation);
  if (!m1_hash(key, &e->anchor) || m1_bind(&site, m3_token(p->to), &edit) != M1_OK ||
      m1_apply(source, &edit, 1, out, sizeof out, &len) != M1_OK ||
      len != after.len || memcmp(out, after.data, len) ||
      m1_readback(source, &edit, after, &readback) != M1_OK ||
      strcmp(readback.subtree.tag, e->readback.subtree.tag) ||
      m1_operation(source, &edit, e->operation, sizeof e->operation) != M1_OK)
    return M3_BINDING;
  return M3_OK;
}

static M3Status check(M1Bytes src, const M3Pattern *p, M3Edit *e) {
  const M3Site *old = &e->site, *new_site = &e->readback;
  M3Pattern actual;
  M1Bytes candidate = {e->output, e->len};
  M3Status s = m3_locate(candidate, old->path.text, old->node.function, &e->readback);
  if (s != M3_OK) return s;
  if (old->arity != new_site->arity || old->node.expr.start != new_site->node.expr.start ||
      old->node.decl.start != new_site->node.decl.start ||
      src.len - old->node.expr.end != e->len - new_site->node.expr.end ||
      memcmp(src.data, candidate.data, old->node.expr.start) ||
      memcmp(src.data + old->node.expr.end, candidate.data + new_site->node.expr.end,
             src.len - old->node.expr.end) ||
      strcmp(old->callee.tag, new_site->callee.tag) ||
      m3_generalize(&old->node, &new_site->node, &actual) != M3_OK ||
      actual.from != p->from || actual.to != p->to || actual.move != p->move ||
      actual.first != p->first || actual.second != p->second || actual.repeated != p->repeated)
    return M3_BINDING;
  if (!strcmp(old->path.text, "counter.rs")) return m1_check(src, candidate, p, e);
  {
    unsigned char key[512];
    M3Buffer bytes = {key, 0, sizeof key};
    M1Bytes value;
    if (!m3_write(&bytes, "rust %s %s %s %zu..%zu %s", old->path.text,
                  old->source.tag, old->node.function, old->node.expr.start,
                  old->node.expr.end, old->subtree.tag)) return M3_TOOL;
    value.data = key;
    value.len = bytes.len;
    return m1_hash(value, &e->anchor) ? M3_OK : M3_TOOL;
  }
}

M3Status m3_propose(const M3Grammar *g, M1Bytes src, const char *path, const char *fn,
                    const StoreHash *expected, M3Edit *e) {
  StoreHash digest;
  M3Status s;
  size_t i;
  const M3Pattern *p;
  if (!g || !e || !expected || !m3_path(path) || !m3_ident(fn)) return M3_SCOPE;
  if (g->nrules > M3_RULES || g->history.count > M3_FILES || src.len > M1_SOURCE_CAP)
    return M3_BUDGET;
  if (!m1_hash(src, &digest) || memcmp(expected->tag, digest.tag, sizeof digest.tag))
    return M3_STALE;
  for (i = 0; i < g->history.count; ++i) {
    const M3File *f = &g->history.file[i];
    if (!strcmp(f->path.text, path) || !strcmp(f->before.tag, digest.tag) ||
        !strcmp(f->after.tag, digest.tag)) return M3_OVERLAP;
  }
  memset(e, 0, sizeof *e);
  s = m3_locate(src, path, fn, &e->site);
  if (s != M3_OK) return s;
  s = choose(g, e);
  if (s != M3_OK) return s;
  p = &g->rules[e->matches[0]].pattern;
  if (!splice(src, p, e)) return M3_BUDGET;
  return check(src, p, e);
}
