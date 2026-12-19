/* Grade the M3 hunk type as a case-level prediction. Keep the lab's
   exact-anchor ranks separate. No hunk type has repair credit. */
#include "m5/grade.h"

static M5Status load_shapes(const Census *c, char *rows, ShapeScore *scores) {
  unsigned i;
  if (!pinned(rows, "a338aa9619c1ed57eb5f20883fce4edca0ea98707dcf727219f77fd6f3efdbd0"))
    return M5_STALE;
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    ShapeScore *x = &scores[i];
    char *f[4 + 2 * TOP];
    unsigned j, id, donors = 0, prev = DONORS;
    if (!r->recent && !r->distinct) continue;
    if (!m5_columns(&rows, f, 4 + 2 * TOP) || !number(f[0], &id) || id != r->issue ||
        strcmp(f[1], r->base.oid) || !number(f[2], &x->donors) ||
        strlen(f[3]) != DONORS || strspn(f[3], "01") != DONORS) return M5_BAD;
    for (j = 0; j < DONORS; ++j) donors += f[3][j] == '1';
    if (x->donors != donors) return M5_BAD;
    for (j = 0; j < TOP; ++j) {
      unsigned support;
      x->prediction[j] = f[4 + 2 * j];
      if (!number(f[5 + 2 * j], &support) || support > donors || support > prev ||
          (!support != !strcmp(x->prediction[j], "-"))) return M5_BAD;
      prev = support;
    }
  }
  return rows && !*rows ? M5_OK : M5_BAD;
}

static M5Status events(sqlite3 *db, const char *observed, ShapeScore *x,
                       int active, unsigned count) {
  const char *sql = "select (case json_extract(value,'$.operation') "
    "when 'insert' then '0' when 'delete' then '1' when 'replace' then '2' end) || ':' || "
    "json_extract(value,'$.old_kind') || ':' || coalesce(json_extract(value,'$.new_kind'),'-') "
    "from json_each(?1)";
  sqlite3_stmt *s = NULL;
  int rc;
  if (!start_rows(db, &s, sql, observed)) return finish_rows(s, M5_TOOL);
  while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
    const char *key = field(s, 0);
    unsigned j;
    if (!key || !*key) return finish_rows(s, M5_BAD);
    ++x->hit.eligible;
    if (active) for (j = 0; j < TOP; ++j) if (!strcmp(x->prediction[j], key)) {
      if (!x->hit.rank || j + 1 < x->hit.rank) x->hit.rank = j + 1;
      break;
    }
  }
  return finish_rows(s, rc != SQLITE_DONE ? M5_TOOL :
                     count == x->hit.eligible ? M5_OK : M5_BAD);
}

static int labelled(sqlite3_stmt *s, const Case *r, ShapeScore *x, unsigned *count) {
  unsigned issue;
  const char *base = field(s, 1), *fix = field(s, 2);
  if (!row_number(s, 0, &issue) || issue != r->issue || !base || !fix ||
      strcmp(base, r->base.oid) || strcmp(fix, r->target.oid) ||
      !row_number(s, 3, count) || !field(s, 4)) return 0;
  if (!*count) return sqlite3_column_type(s, 5) == SQLITE_NULL;
  return row_number(s, 5, &x->anchor) && x->anchor <= TOP &&
    row_number(s, 6, &x->conditioned) && x->conditioned <= TOP &&
    row_number(s, 7, &x->frequency) && x->frequency <= TOP &&
    (!x->conditioned || (x->anchor && x->anchor <= x->conditioned)) &&
    (!x->frequency || (x->anchor && x->anchor <= x->frequency));
}

M5Status shape_scores(sqlite3 *db, const Census *c, char *forecasts, char *labels,
                      Report *out) {
  const char *sql = "select json_extract(value,'$.issue'),json_extract(value,'$.base'),"
    "json_extract(value,'$.fix'),json_array_length(value,'$.observed'),"
    "json_extract(value,'$.observed'),json_extract(value,'$.ranks.anchor'),"
    "json_extract(value,'$.ranks.conditioned'),json_extract(value,'$.ranks.frequency') "
    "from json_each(?1)";
  static ShapeScore scores[M5_CASES];
  sqlite3_stmt *s = NULL;
  unsigned i;
  M5Status rc;
  memset(scores, 0, sizeof scores);
  rc = load_shapes(c, forecasts, scores);
  if (rc != M5_OK) return rc;
  if (!pinned(labels, "b83da43898693b04ad78544479753516aeaf8eece4a3d2671efe85fd211cd210"))
    return M5_STALE;
  if (!start_rows(db, &s, sql, labels)) return finish_rows(s, M5_TOOL);
  for (i = 0; i < M5_CASES && rc == M5_OK; ++i) {
    const Case *r = &c->row[i];
    ShapeScore *x = &scores[i];
    int active = r->distinct || r->recent;
    if (r->link != OPENING) {
      unsigned count;
      if (sqlite3_step(s) != SQLITE_ROW || !labelled(s, r, x, &count))
        return finish_rows(s, M5_STALE);
      rc = events(db, field(s, 4), x, active, count);
    }
    if (rc == M5_OK && active)
      rc = append_line(out, "%u\t%s\t%u\t%u\t%u\t%u\t%u\t%u\n", r->issue, r->base.oid,
        x->donors, x->hit.eligible, x->hit.rank, x->anchor, x->conditioned, x->frequency);
  }
  if (rc == M5_OK && sqlite3_step(s) != SQLITE_DONE) rc = M5_BAD;
  return finish_rows(s, rc);
}
