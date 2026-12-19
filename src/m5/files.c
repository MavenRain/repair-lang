#include "m5/grade.h"

static M5Status sites(const Census *c, char *rows, LocationScore *all) {
  unsigned count = 0;
  if (!pinned(rows, "ef6c0fc6764c97555bd3469a4bad33ce69f13e8c1fa487186da218266b18ed8e"))
    return M5_STALE;
  while (rows && *rows) {
    char *f[14];
    unsigned id, rank, i, n, v[6];
    LocationScore *x;
    if (!m5_columns(&rows, f, 14) || !number(f[0], &id) || !number(f[2], &rank) ||
        !number(f[6], &n)) return M5_BAD;
    for (i = 0; i < M5_CASES && id != c->row[i].issue; ++i) {}
    if (i == M5_CASES || (!c->row[i].distinct && !c->row[i].recent) ||
        strcmp(c->row[i].base.oid, f[1])) return M5_STALE;
    x = &all[i];
    if (rank != ++x->paths) return M5_BAD;
    if (rank <= TOP) x->best[rank - 1] = f[4];
    for (i = 0; i < 6; ++i) if (!number(f[i + 8], &v[i])) return M5_BAD;
    if (v[1] != v[2] + v[3] + v[4] + v[5]) return M5_BAD;
    x->bytes += n;
    x->parsed += !strcmp(f[7], "ok");
    x->limits += !strcmp(f[7], "budget-exhausted");
    x->simple += v[0];
    x->functions += v[1];
    x->located += v[2];
    x->outside += v[3];
    x->other += v[4];
    x->function_limits += v[5];
    ++count;
  }
  return count == 575 ? M5_OK : M5_STALE;
}

static M5Status files_at(sqlite3 *db, const char *json, LocationScore *x) {
  sqlite3_stmt *s = NULL;
  int rc;
  if (!start_rows(db, &s, "select distinct value from json_each(?1)", json))
    return finish_rows(s, M5_TOOL);
  while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
    const char *name = field(s, 0);
    unsigned i;
    if (!name || !*name) return finish_rows(s, M5_BAD);
    ++x->hit.eligible;
    for (i = 0; i < x->paths && i < TOP; ++i) if (!strcmp(x->best[i], name)) {
      if (!x->hit.rank || i + 1 < x->hit.rank) x->hit.rank = i + 1;
      ++x->found;
      break;
    }
  }
  return finish_rows(s, rc == SQLITE_DONE ? M5_OK : M5_TOOL);
}

static M5Status aligned(sqlite3 *db, sqlite3_stmt *s, const Case *r, LocationScore *x) {
  unsigned id, n;
  M5Status rc;
  const char *base = field(s, 1);
  if (!row_number(s, 0, &id) || id != r->issue || !base || strcmp(r->base.oid, base))
    return M5_STALE;
  if (r->link == OPENING)
    return sqlite3_column_type(s, 2) == SQLITE_NULL &&
           sqlite3_column_type(s, 8) == SQLITE_NULL ? M5_OK : M5_STALE;
  if (!field(s, 2) || strcmp(field(s, 2), r->target.oid) || !field(s, 3) ||
      strcmp(field(s, 3), r->closing.oid) || !field(s, 4) ||
      !row_number(s, 5, &n) || !n || !row_number(s, 6, &x->unavailable) ||
      x->unavailable > n || !row_number(s, 7, &x->mentioned) || x->mentioned > 1)
    return M5_STALE;
  rc = files_at(db, field(s, 4), x);
  if (rc != M5_OK) return rc;
  return x->hit.eligible == n ? M5_OK : M5_BAD;
}

#define REF(name) "json_extract(?1,'$.reference." name "')"
M5Status file_scores(sqlite3 *db, const Census *c, char *coverage, char *labels, Report *out) {
  const char *sql = "select json_extract(?1,'$.issue'),json_extract(?1,'$.base'),"
    REF("fix") "," REF("closing_commit") "," REF("files") ",json_array_length("
    REF("files") "),json_array_length(" REF("unavailable") ")," REF("mentions_changed_path")
    ",json_extract(?1,'$.scores')";
  static LocationScore all[M5_CASES];
  sqlite3_stmt *s = NULL;
  unsigned i;
  M5Status rc;
  memset(all, 0, sizeof all);
  rc = sites(c, coverage, all);
  if (rc != M5_OK) return rc;
  if (!pinned(labels, "0da93404d2a56f193bd3be08e3477911007c41253efde5ac8abd6cfbc33f7d57"))
    return M5_STALE;
  if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) return finish_rows(s, M5_TOOL);
  for (i = 0; i < M5_CASES && rc == M5_OK; ++i) {
    const Case *r = &c->row[i];
    LocationScore *x = &all[i];
    const char *line = take(&labels, '\n');
    if (!line) return finish_rows(s, M5_STALE);
    if (sqlite3_bind_text(s, 1, line, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_step(s) != SQLITE_ROW) return finish_rows(s, M5_TOOL);
    rc = aligned(db, s, r, x);
    if (rc != M5_OK) return finish_rows(s, rc);
    if (sqlite3_step(s) != SQLITE_DONE || sqlite3_reset(s) != SQLITE_OK)
      return finish_rows(s, M5_TOOL);
    if (!r->recent && !r->distinct) continue;
    rc = append_line(out, "%u\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u"
      "\t%u\t%u\t%u\n", r->issue, r->base.oid, x->paths, x->parsed, x->limits,
      x->simple, x->functions, x->located, x->outside, x->other, x->function_limits,
      x->bytes, x->hit.eligible, x->unavailable, x->mentioned, x->found, x->hit.rank);
  }
  if (rc == M5_OK && (!labels || *labels)) rc = M5_BAD;
  return finish_rows(s, rc);
}
