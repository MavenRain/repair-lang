/* An alignment must be unambiguous in both directions. Never zip lists
   by index or project a changed spelling onto an arbitrary nearby node. */
#include "m3/internal.h"
#include <string.h>

typedef struct { M3Historical item[M3_SITES]; size_t count; } Sites;

static M3Status collect(const M3Tree *t, TSNode n, TSNode fn, Sites *sites) {
  uint32_t i, count = ts_node_named_child_count(n);
  TSNode expr = {0};
  M3Role role = M3_TAIL;
  if (m3_is(n, "function_item")) fn = n;
  if (!ts_node_is_null(fn)) {
    if (m3_is(n, "if_expression") || m3_is(n, "while_expression")) {
      expr = m3_field(n, "condition");
      role = m3_is(n, "if_expression") ? M3_IF : M3_WHILE;
    } else if (m3_is(n, "block") && count && ts_node_eq(n, m3_field(fn, "body"))) {
      expr = ts_node_named_child(n, count - 1);
    }
  }
  if (!ts_node_is_null(expr)) {
    M3Historical site;
    M3Status s = m3_node(t->src, fn, expr, role, &site.node);
    if (s == M3_OK) {
      if (m3_resolved(t->src, fn, expr, &site)) {
        if (sites->count == M3_SITES) return M3_BUDGET;
        sites->item[sites->count++] = site;
      }
    } else if (s != M3_UNSUPPORTED && s != M3_TYPE) return s;
  }
  for (i = 0; i < count; ++i) {
    M3Status s = collect(t, ts_node_named_child(n, i), fn, sites);
    if (s != M3_OK) return s;
  }
  return M3_OK;
}

static int aligned(const M3Node *a, const M3Node *b) {
  if (a->role != b->role || strcmp(a->function, b->function)) return 0;
  if (a->op == M3_CALL || b->op == M3_CALL)
    return a->op == b->op && !strcmp(a->callee, b->callee);
  return m3_same(&a->atom[0], &b->atom[0]) && m3_same(&a->atom[1], &b->atom[1]);
}

static const M3Historical *unique(const M3Historical *a, const Sites *sites) {
  size_t i;
  const M3Historical *match = NULL;
  for (i = 0; i < sites->count; ++i) {
    const M3Historical *b = &sites->item[i];
    if (!strcmp(a->owner.tag, b->owner.tag) && aligned(&a->node, &b->node)) {
      if (match) return NULL;
      match = b;
    }
  }
  return match;
}

static int overlaps(M1Span a, M1Span b) {
  return a.start < b.end && b.start < a.end;
}

static int touched(const M3Hunks *h, const M3Node *a, const M3Node *b) {
  size_t k;
  for (k = 0; k < h->count; ++k)
    if (overlaps(h->before[k], a->expr) && overlaps(h->after[k], b->expr)) return 1;
  return 0;
}

M3Status m3_align(M3Grammar *g, size_t file, const M3Tree *old, const M3Tree *new_tree,
                  const M3Hunks *h) {
  Sites left, right;
  TSNode none = {0};
  M3Status s;
  size_t i;
  left.count = right.count = 0;
  s = collect(old, old->root, none, &left);
  if (s != M3_OK) return s;
  s = collect(new_tree, new_tree->root, none, &right);
  if (s != M3_OK) return s;
  for (i = 0; i < left.count; ++i) {
    const M3Historical *source = &left.item[i], *dest = unique(source, &right);
    const M3Node *a, *b;
    M3Example e;
    unsigned char storage[2048];
    M3Buffer record = {storage, 0, sizeof storage};
    M1Bytes fields;
    if (!dest || unique(dest, &left) != source) continue;
    a = &source->node;
    b = &dest->node;
    if (!touched(h, a, b) ||
        m3_generalize(a, b, &e.pattern) != M3_OK) continue;
    if (g->nexamples >= M3_EXAMPLES) return M3_BUDGET;
    e.file = file;
    e.old_node = *a;
    e.new_node = *b;
    if (!m3_digest(old->src, a->expr, &e.old_tree) ||
        !m3_digest(new_tree->src, b->expr, &e.new_tree) ||
        !m3_record(g, &e, &record)) return M3_TOOL;
    fields.data = record.data;
    fields.len = record.len;
    if (!m1_hash(fields, &e.evidence)) return M3_TOOL;
    g->examples[g->nexamples++] = e;
  }
  return M3_OK;
}
