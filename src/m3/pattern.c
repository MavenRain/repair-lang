/* Infer a first-order substitution. A right hand side may refer only
   to a variable observed on the left in the same scalar class. */
#include "m3/internal.h"
#include <stdio.h>
#include <string.h>

int m3_same(const M3Atom *a, const M3Atom *b) {
  return a->form == b->form && a->sort == b->sort &&
    (a->form == M3_NAME ? !strcmp(a->name, b->name) : a->value == b->value);
}

M3Status m3_generalize(const M3Node *a, const M3Node *b, M3Pattern *p) {
  int x, y;
  if (a->role != b->role || strcmp(a->function, b->function) ||
      strcmp(a->callee, b->callee)) return M3_SCOPE;
  if (a->atom[0].sort != b->atom[0].sort || (a->op == M3_CALL) != (b->op == M3_CALL))
    return M3_TYPE;
  p->first = a->atom[0].form;
  p->second = a->atom[1].form;
  p->repeated = m3_same(&a->atom[0], &a->atom[1]);
  p->from = a->op;
  p->to = b->op;
  p->move = M3_KEEP;
  x = m3_same(&a->atom[0], &b->atom[0]);
  y = m3_same(&a->atom[1], &b->atom[1]);
  if (a->op != M3_CALL)
    return x && y && a->op != b->op ? M3_OK : M3_NO_MATCH;
  if (p->repeated || (x && y) ||
      (!x && !m3_same(&a->atom[1], &b->atom[0])) ||
      (!y && !m3_same(&a->atom[0], &b->atom[1]))) return M3_BINDING;
  p->move = x ? M3_LEFT : y ? M3_RIGHT : M3_SWAP;
  return M3_OK;
}

static const char *movement(M3Move m) {
  switch (m) {
    case M3_KEEP: return "keep";
    case M3_LEFT: return "copy-0";
    case M3_RIGHT: return "copy-1";
    case M3_SWAP: return "swap";
  }
  return "?";
}

static int key(const M3Pattern *p, char *out) {
  int n = snprintf(out, M3_KEY, "%s/%s/%s/%s/%s/%s/%s",
    p->from == M3_AND || p->from == M3_OR ? "bool" :
    p->first == M3_DEFAULT ? "i32" : "u32",
    m3_token(p->from), m3_token(p->to), movement(p->move),
    p->first == M3_NAME ? "param" : "literal",
    p->second == M3_NAME ? "param" : "literal",
    p->repeated ? "same" : "distinct");
  return n > 0 && n < M3_KEY;
}

static int earlier(const M3Rule *a, const M3Rule *b) {
  if (a->cost != b->cost) return a->cost < b->cost;
  if (a->votes != b->votes) return a->votes > b->votes;
  return strcmp(a->key, b->key) < 0;
}

M3Status m3_group(M3Grammar *g) {
  size_t i, j;
  if (g->nexamples > M3_EXAMPLES || g->history.count > M3_FILES) return M3_BUDGET;
  g->nrules = 0;
  for (i = 0; i < g->nexamples; ++i) {
    const M3Example *e = &g->examples[i];
    M3Rule *r;
    char id[M3_KEY];
    if (e->file >= g->history.count || !key(&e->pattern, id)) return M3_INVALID;
    for (j = 0; j < g->nrules && strcmp(g->rules[j].key, id); ++j) {}
    if (j >= M3_RULES) return M3_BUDGET;
    r = &g->rules[j];
    if (j == g->nrules) {
      memset(r, 0, sizeof *r);
      memcpy(r->key, id, strlen(id) + 1);
      r->pattern = e->pattern;
      r->cost = e->pattern.move == M3_SWAP ? 2 : 1;
      ++g->nrules;
    }
    for (j = 0; j < r->count; ++j) {
      size_t origin = g->examples[r->support[j]].file;
      if (!strcmp(g->history.file[origin].commit.hex,
                  g->history.file[e->file].commit.hex)) break;
    }
    if (j == r->count) ++r->votes;
    r->support[r->count++] = i;
  }
  for (i = 1; i < g->nrules; ++i) {
    M3Rule r = g->rules[i];
    for (j = i; j && earlier(&r, &g->rules[j-1]); --j)
      g->rules[j] = g->rules[j-1];
    g->rules[j] = r;
  }
  return M3_OK;
}
