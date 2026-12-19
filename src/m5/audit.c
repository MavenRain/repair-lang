/* Reconstruct admission from the frozen public metadata and the Git
   graph. The training ledger contains no issue text or answer bytes. */
#include "m5/audit.h"

#define QUERIES "9f698f5d0821915573d4ede1cc43692bdc15f3f0545f8abc710f683a03ba71d5"
#define EXAMPLES "59e0031d58567b74f44f566f3a469c859f920f48a9c8c31f331c934cfc48ff74"
#define MAIN_TIP "5d83405e812836932df1f5a8bfdad7bd6be51926"
#define GRAPH_PIN "ff55d5020b5b3109bafd7695d688238a7753413e15f5268fe7a2955684a2810b"

typedef struct {
  Graph graph;
  unsigned bases[M5_CASES];
  unsigned char held[COMMITS];
  Example prior[M5_HISTORY];
} Study;

static int validate_bases(Study *d, const Census *c) {
  const Graph *g = &d->graph;
  unsigned tip, i;
  if (!lookup(g, MAIN_TIP, &tip)) return 0;
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    unsigned fix, closing, base;
    if (!lookup(g, r->base.oid, &base)) return 0;
    d->bases[i] = base;
    if (r->link == OPENING) {
      unsigned at;
      if (!at_open(g, tip, r->opened, &at) || base != at) return 0;
    } else {
      if (!lookup(g, r->target.oid, &fix) || !lookup(g, r->closing.oid, &closing) ||
          !pre_change(g, fix, base, r->opened, r->edited, r->closed) ||
          g->rows[fix].time != r->changed) return 0;
      d->held[fix] = 1;
      d->held[closing] = 1;
    }
  }
  return 1;
}

static M5Status history(sqlite3 *db, const Census *c, Study *d, const char *json) {
  const char *sql = "select json_extract(value,'$.issue'),json_extract(value,'$.base'),"
    "json_extract(value,'$.fix'),strftime('%s',json_extract(value,'$.closed'))"
    " from json_each(?1)";
  const Graph *g = &d->graph;
  sqlite3_stmt *s = NULL;
  unsigned n = 0, i;
  int rc;
  if (!pinned(json, EXAMPLES)) return M5_STALE;
  if (!start_rows(db, &s, sql, json)) return finish_rows(s, M5_TOOL);
  while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
    unsigned base;
    Example *e;
    if (n == M5_HISTORY) return finish_rows(s, M5_LIMIT);
    e = &d->prior[n++];
    if (!row_number(s, 0, &e->issue) || !e->issue || !lookup(g, field(s, 1), &base) ||
        !lookup(g, field(s, 2), &e->fix) || !row_number(s, 3, &e->closed) ||
        !g->rows[e->fix].parents || g->rows[e->fix].parent[0] != base)
      return finish_rows(s, M5_BAD);
    if (contains(c, e->issue)) d->held[e->fix] = 1;
  }
  if (rc != SQLITE_DONE || n != M5_HISTORY) return finish_rows(s, M5_BAD);
  /* Mark a shared fix for all its issues, regardless of their order. */
  for (i = 0; i < n; ++i) d->prior[i].withheld = d->held[d->prior[i].fix];
  return finish_rows(s, M5_OK);
}

static M5Status ledger(const Study *d, const Census *c, Report *out) {
  const Graph *g = &d->graph;
  unsigned i, j;
  M5Status rc = append_line(out, "kind\tissue\tcommit\tcommitted\tclosed\tparent\n");
  for (i = 0; i < M5_HISTORY && rc == M5_OK; ++i) {
    const Example *e = &d->prior[i];
    const Commit *fix = &g->rows[e->fix];
    rc = append_line(out, "prior\t%u\t%s\t%u\t%u\t%s\n", e->issue, fix->id.oid,
                     fix->time, e->closed, g->rows[fix->parent[0]].id.oid);
  }
  if (rc == M5_OK) rc = append_line(out, "kind\tissue\tbase\topened\tunique\tmasks\n");
  for (i = 0; i < M5_CASES && rc == M5_OK; ++i) {
    const Case *r = &c->row[i];
    Reachable reachable;
    unsigned char used[COMMITS] = {0};
    char masks[M5_HISTORY + 1];
    unsigned unique = 0;
    if (!r->distinct && !r->recent) continue;
    if (!ancestors(g, d->bases[i], &reachable)) return M5_STALE;
    for (j = 0; j < M5_HISTORY; ++j) {
      const Example *e = &d->prior[j];
      unsigned rejected = exclusions(g, &reachable, e, r->opened);
      masks[j] = "0123456789abcdef"[rejected];
      if (!rejected && !used[e->fix]) {
        used[e->fix] = 1;
        ++unique;
      }
    }
    masks[j] = 0;
    rc = append_line(out, "query\t%u\t%s\t%u\t%u\t%s\n", r->issue, r->base.oid,
                     r->opened, unique, masks);
  }
  return rc;
}

/* Only a reviewed case may request history. Restrict the pool further
   to commits and closures before the earliest withheld change. The
   pinned history is in decreasing order of closure. */
static M5Status pool(const Study *d, const Census *c, Report *out) {
  const Graph *g = &d->graph;
  unsigned char used[COMMITS] = {0};
  Reachable r;
  unsigned i, which = M5_CASES, limit = 0, count = 0;
  for (i = 0; i < M5_CASES; ++i) {
    unsigned t = c->row[i].changed;
    if (c->row[i].issue == 1909) which = i;
    if (t && (!limit || t < limit)) limit = t;
  }
  if (which == M5_CASES || !limit || !ancestors(g, d->bases[which], &r)) return M5_BAD;
  for (i = 0; i < M5_HISTORY && count < 96; ++i) {
    const Example *e = &d->prior[i];
    const Commit *fix = &g->rows[e->fix];
    M5Status rc;
    if (exclusions(g, &r, e, c->row[which].opened) || fix->time >= limit ||
        e->closed >= limit || used[e->fix]) continue;
    used[e->fix] = 1;
    rc = append_line(out, "%s %s %u %u %u %u\n", g->rows[fix->parent[0]].id.oid,
                     fix->id.oid, e->issue, fix->time, e->closed, limit);
    if (rc != M5_OK) return rc;
    ++count;
  }
  return count ? M5_OK : M5_UNSUPPORTED;
}

static M5Status queries(sqlite3 *db, const Census *c, const char *json,
                        const char *mode, Report *out) {
  const char *sql = "select json_extract(value,'$.issue'),json_extract(value,'$.base'),"
    "strftime('%s',json_extract(value,'$.created')),json_extract(value,'$.title'),"
    "json_extract(value,'$.body') from json_each(?1)";
  sqlite3_stmt *s = NULL;
  unsigned n = 0;
  int rc;
  if (!pinned(json, QUERIES)) return M5_STALE;
  if (!start_rows(db, &s, sql, json)) return finish_rows(s, M5_TOOL);
  while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
    const Case *r;
    const char *base = field(s, 1), *title = field(s, 3), *body = field(s, 4);
    unsigned issue, created;
    StoreHash hash;
    M5Status result;
    if (n == M5_CASES) return finish_rows(s, M5_LIMIT);
    r = &c->row[n++];
    if (!row_number(s, 0, &issue) || issue != r->issue || !base ||
        strcmp(base, r->base.oid) || !row_number(s, 2, &created) || created != r->opened ||
        !title || !digest(title, strlen(title), &hash) || strcmp(hash.tag, r->title.tag) ||
        !body) return finish_rows(s, M5_BAD);
    result = project_issue(r, body, mode, out);
    if (result != M5_OK) return finish_rows(s, result);
  }
  return finish_rows(s, rc == SQLITE_DONE && n == M5_CASES ? M5_OK : M5_BAD);
}

M5Status audit(sqlite3 *db, const Census *c, const char *raw, const char *prior,
               char *graph, const char *mode, Report *out) {
  static Study d;
  M5Status result;
  memset(&d, 0, sizeof d);
  if (!pinned(graph, GRAPH_PIN)) return M5_STALE;
  result = parse_graph(&d.graph, graph);
  if (result != M5_OK) return result;
  if (!validate_bases(&d, c)) return M5_STALE;
  result = history(db, c, &d, prior);
  if (result != M5_OK) return result;
  result = queries(db, c, raw, mode, out);
  if (result == M5_OK && !strcmp(mode, "ledger")) result = ledger(&d, c, out);
  if (result == M5_OK && !strcmp(mode, "pool")) result = pool(&d, c, out);
  if (result == M5_OK && !strcmp(mode, "bases")) {
    unsigned char seen[COMMITS] = {0};
    unsigned i;
    for (i = 0; i < M5_CASES; ++i) if (!seen[d.bases[i]]) {
      seen[d.bases[i]] = 1;
      result = append_line(out, "%s\n", c->row[i].base.oid);
      if (result != M5_OK) return result;
    }
  }
  return result;
}
