/* Records are canonical ASCII. An evidence digest commits to both
   underlying blobs, not only the before and after token strings. */
#include "m3/internal.h"

static int node(M3Buffer *out, const M3Node *n, const StoreHash *digest) {
  return m3_write(out, " %zu..%zu %zu..%zu %s %zu..%zu %zu..%zu %zu..%zu %s",
                  n->decl.start, n->decl.end, n->expr.start, n->expr.end, digest->tag,
                  n->atom[0].use.start, n->atom[0].use.end, n->token.start, n->token.end,
                  n->atom[1].use.start, n->atom[1].use.end, m3_token(n->op));
}

int m3_record(const M3Grammar *g, const M3Example *e, M3Buffer *out) {
  const M3File *f = &g->history.file[e->file];
  return m3_write(out, "origin %u %s %s %s %s %s %s %s", (unsigned)f->time,
                  f->parent.hex, f->commit.hex, f->path.text, f->before.tag, f->after.tag,
                  e->old_node.function, m3_role(e->old_node.role)) &&
         node(out, &e->old_node, &e->old_tree) &&
         node(out, &e->new_node, &e->new_tree) && m3_write(out, "\n");
}

static int ledger(const M3Grammar *g, M3Buffer *out) {
  const M3History *h = &g->history;
  size_t i, j;
  if (!m3_write(out, "repair-rules-1 %s cutoff=%u tip=%s time=%u files=%zu examples=%zu rules=%zu\n",
                g->packet.tag, (unsigned)h->cutoff, h->tip.hex, (unsigned)h->time,
                h->count, g->nexamples, g->nrules)) return 0;
  for (i = 0; i < g->nrules; ++i) {
    const M3Rule *r = &g->rules[i];
    if (!m3_write(out, "rule %zu %s cost=%u commits=%u support=%zu guard=%s\n", i,
                  r->key, r->cost, r->votes, r->count, r->pattern.from == M3_CALL ?
                  "tail+local-u32-pair-to-u32+params" : "tail-or-if+params")) return 0;
    for (j = 0; j < r->count; ++j) {
      const M3Example *e = &g->examples[r->support[j]];
      if (!m3_write(out, "example %zu %zu %s ", r->support[j], e->file, e->evidence.tag) ||
          !m3_record(g, e, out)) return 0;
    }
  }
  return 1;
}

static int plan(const M3Grammar *g, const M3Edit *e, M3Buffer *out) {
  const M3Site *a = &e->site, *b = &e->readback;
  size_t i;
  if (!e->count ||
      !m3_write(out, "repair-proposal-1 %s %s\nsite %s %s %s %s %s", g->packet.tag,
                e->profile.tag, a->path.text, a->node.function, m3_role(a->node.role),
                a->source.tag, e->anchor.tag) ||
      !node(out, &a->node, &a->subtree) || !m3_write(out, "\n")) return 0;
  for (i = 0; i < a->arity; ++i) {
    const M3Parameter *p = &a->params[i];
    if (!m3_write(out, "parameter %zu %s %zu..%zu %s %zu..%zu\n", i, p->name,
                  p->decl.start, p->decl.end, p->sort == M3_WORD ? "u32" : "bool",
                  p->type.start, p->type.end)) return 0;
  }
  for (i = 0; i < 2; ++i) {
    const M3Atom *x = &a->node.atom[i];
    if (!m3_write(out, "binding %zu %s %u\n", i,
                  x->form == M3_NAME ? "parameter" : "literal",
                  x->form == M3_NAME ? a->slot[i] : (unsigned)x->value)) return 0;
  }
  if (a->node.op == M3_CALL &&
      !m3_write(out, "callee %s %s\n", a->node.callee, a->callee.tag)) return 0;
  if (!m3_prediction(g, a->node.op == M3_CALL ? "call_expression" : "binary_expression",
                     out)) return 0;
  for (i = 0; i < e->count; ++i) {
    const M3Rule *r = &g->rules[e->matches[i]];
    if (!m3_write(out, "match %zu %s cost=%u commits=%u\n", e->matches[i], r->key,
                  r->cost, r->votes)) return 0;
  }
  return m3_write(out, "selected %zu\nreadback %s", e->matches[0], b->source.tag) &&
         node(out, &b->node, &b->subtree) &&
         m3_write(out, "\nroute %s\nobligation open\n", e->operation[0] ? "m1" : "syntax");
}

M3Status m3_render(M3View view, const M3Grammar *g, const M3Edit *e, M3Buffer *out) {
  int ok = 0;
  if (!g || !out || !out->data) return M3_TOOL;
  out->len = 0;
  switch (view) {
    case M3_LEDGER: ok = ledger(g, out); break;
    case M3_TERMS: ok = m3_terms(g, out); break;
    case M3_BASELINE: ok = m3_baseline(g, out); break;
    case M3_SELECTED: ok = e && m3_selected(g, e, out); break;
    case M3_PLAN: ok = e && plan(g, e, out); break;
  }
  return ok ? M3_OK : M3_BUDGET;
}
