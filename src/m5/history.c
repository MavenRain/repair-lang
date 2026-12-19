#include "m5/history.h"

int lookup(const Graph *g, const char *s, unsigned *out) {
  unsigned i;
  if (!s) return 0;
  for (i = 0; i < g->count; ++i)
    if (!strcmp(g->rows[i].id.oid, s)) {
      *out = i;
      return 1;
    }
  return 0;
}

/* Git emits child before parent with --topo-order. Resolve *every*
   parent, including the non-first side of a merge. A missing edge is
   a refusal, never evidence of disjoint history. */
M5Status parse_graph(Graph *g, char *data) {
  char *parents[COMMITS];
  unsigned i;
  g->count = 0;
  while (data && *data) {
    char *row = take(&data, '\n'), *id = take(&row, '\t'), *when = take(&row, '\t');
    unsigned other;
    Commit *c;
    if (g->count == COMMITS) return M5_LIMIT;
    c = &g->rows[g->count];
    if (!data || !row || !object_id(&c->id, id) || lookup(g, id, &other) ||
        !number(when, &c->time)) return M5_BAD;
    c->parents = 0;
    parents[g->count++] = row;
  }
  for (i = 0; i < g->count; ++i) {
    Commit *c = &g->rows[i];
    char *row = parents[i];
    if (!*row) continue;
    while (row) {
      char *p = take(&row, ' ');
      unsigned j;
      if (c->parents == PARENTS) return M5_LIMIT;
      if (!lookup(g, p, &j) || j <= i) return M5_STALE;
      c->parent[c->parents++] = j;
    }
  }
  return g->count ? M5_OK : M5_BAD;
}

int ancestors(const Graph *g, unsigned base, Reachable *r) {
  unsigned i, j;
  memset(r, 0, sizeof *r);
  if (base >= g->count || g->count > COMMITS) return 0;
  r->seen[base] = 1;
  for (i = base; i < g->count; ++i) if (r->seen[i]) {
    const Commit *c = &g->rows[i];
    if (c->parents > PARENTS) return 0;
    for (j = 0; j < c->parents; ++j) {
      unsigned earlier = c->parent[j];
      if (earlier <= i || earlier >= g->count) return 0;
      r->seen[earlier] = 1;
    }
  }
  return 1;
}

unsigned exclusions(const Graph *g, const Reachable *r, const Example *e, unsigned opened) {
  if (e->fix >= g->count || e->fix >= COMMITS)
    return (e->withheld ? HELD : 0) | OUTSIDE | (e->closed < opened ? 0 : LATE_CLOSE);
  return (e->withheld ? HELD : 0) | (r->seen[e->fix] ? 0 : OUTSIDE) |
         (g->rows[e->fix].time < opened ? 0 : LATE_COMMIT) |
         (e->closed < opened ? 0 : LATE_CLOSE);
}

int at_open(const Graph *g, unsigned main_tip, unsigned opened, unsigned *base) {
  unsigned i = main_tip;
  while (i < g->count && i < COMMITS) {
    const Commit *c = &g->rows[i];
    if (c->time <= opened) {
      *base = i;
      return 1;
    }
    if (!c->parents || c->parent[0] <= i) return 0;
    i = c->parent[0];
  }
  return 0;
}

int pre_change(const Graph *g, unsigned fix, unsigned base,
               unsigned created, unsigned edited, unsigned closed) {
  const Commit *c;
  if (fix >= g->count || fix >= COMMITS || base >= g->count) return 0;
  c = &g->rows[fix];
  return c->parents && c->parent[0] == base && created < c->time &&
         edited < c->time && c->time <= closed;
}
