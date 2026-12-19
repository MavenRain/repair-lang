/* Only the audit executable sees the export tables. No predictions,
   paths, test outcomes or labels are returned by crosscheck. */
#include "m5/audit.h"

#define CASE_PIN "9038cdf45a71b0b5aa661e00f8a12f47fc58adeed1a08da6b6ca70e02990c277"
#define J(name) "json_extract(value,'$." name "')"
#define TIME(name) "coalesce(strftime('%s'," J(name) "),0)"

const char *field(sqlite3_stmt *s, int i) {
  const char *p = (const char *)sqlite3_column_text(s, i);
  if (!p || (size_t)sqlite3_column_bytes(s, i) != strlen(p)) return NULL;
  return p;
}

int row_number(sqlite3_stmt *s, int i, unsigned *out) {
  return number(field(s, i), out);
}

int start_rows(sqlite3 *db, sqlite3_stmt **s, const char *sql, const char *input) {
  return sqlite3_prepare_v2(db, sql, -1, s, NULL) == SQLITE_OK &&
         sqlite3_bind_text(*s, 1, input, -1, SQLITE_STATIC) == SQLITE_OK;
}

M5Status finish_rows(sqlite3_stmt *s, M5Status status) {
  return sqlite3_finalize(s) == SQLITE_OK ? status : M5_TOOL;
}

int contains(const Census *c, unsigned id) {
  unsigned i;
  for (i = 0; i < M5_CASES; ++i) if (c->row[i].issue == id) return 1;
  return 0;
}

static int read_case(sqlite3_stmt *s, Case *r) {
  const char *label = field(s, 7), *title = field(s, 8);
  unsigned recent, distinct, linked;
  if (!label || !title || !*title || !digest(title, strlen(title), &r->title) ||
      !row_number(s, 0, &r->issue) || !r->issue || !row_number(s, 1, &r->rank) ||
      !row_number(s, 2, &r->opened) || !r->opened || !row_number(s, 3, &r->closed) ||
      r->closed < r->opened || !row_number(s, 4, &r->edited) ||
      !row_number(s, 5, &r->changed) || !object_id(&r->base, field(s, 6)) ||
      !row_number(s, 9, &recent) || !row_number(s, 10, &distinct) ||
      !row_number(s, 11, &linked) || recent > 1 || distinct > 1 || linked > 1)
    return 0;
  r->recent = (int)recent;
  r->distinct = (int)distinct;
  r->linked = (int)linked;
  if (!strcmp(label, "unverified")) {
    r->link = OPENING;
    return field(s, 12) && !*field(s, 12) && field(s, 13) && !*field(s, 13) &&
           !r->changed && r->recent;
  }
  if (!strcmp(label, "group")) r->link = GROUP;
  else if (!strcmp(label, "standalone") || !strcmp(label, "tagged") ||
           !strcmp(label, "first_tagged")) r->link = SINGLE;
  else return 0;
  return object_id(&r->target, field(s, 12)) && object_id(&r->closing, field(s, 13)) &&
         r->opened < r->changed && r->edited < r->changed && r->changed <= r->closed;
}

M5Status census(sqlite3 *db, const char *json, Census *c) {
  const char *sql = "select " J("issue") "," J("rank") "," TIME("created") ","
    TIME("closed") "," TIME("edited") "," TIME("change_time") "," J("base") ","
    J("class") "," J("title") "," J("latest100") "," J("independent100") ","
    J("paired100") "," J("fix") "," J("closing_commit") " from json_each(?1)";
  unsigned n = 0, latest = 0, linked = 0, distinct = 0, overlap = 0, opening = 0;
  sqlite3_stmt *s = NULL;
  int rc;
  if (!pinned(json, CASE_PIN)) return M5_STALE;
  if (!start_rows(db, &s, sql, json)) return finish_rows(s, M5_TOOL);
  while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
    Case *r;
    unsigned i;
    int unique;
    if (n == M5_CASES) return finish_rows(s, M5_LIMIT);
    r = &c->row[n];
    if (!read_case(s, r) || r->recent != (r->rank <= 100) ||
        (!r->recent && !r->linked && !r->distinct)) return finish_rows(s, M5_BAD);
    if (n) {
      Case *prev = &c->row[n - 1];
      if (prev->rank >= r->rank || prev->closed < r->closed ||
          (prev->closed == r->closed && prev->issue <= r->issue)) return finish_rows(s, M5_BAD);
    }
    unique = r->link == SINGLE;
    for (i = 0; i < n; ++i) {
      const Case *old = &c->row[i];
      if (old->issue == r->issue) return finish_rows(s, M5_BAD);
      if (old->link == SINGLE && unique && !strcmp(old->target.oid, r->target.oid))
        unique = 0;
    }
    if (r->linked != (r->link != OPENING && linked < 100) ||
        r->distinct != (unique && distinct < 100)) return finish_rows(s, M5_BAD);
    latest += r->recent;
    linked += r->linked;
    distinct += r->distinct;
    opening += r->link == OPENING;
    overlap += r->recent && r->distinct;
    ++n;
  }
  return finish_rows(s, rc == SQLITE_DONE && n == M5_CASES && latest == 100 &&
    linked == 100 && distinct == 100 && latest + distinct - overlap == M5_TARGETS &&
    opening == 52 ? M5_OK : M5_BAD);
}

typedef enum { RECENT, CHANGES, LINKED, UNION_ROWS, MEASURES } FileKind;
static const struct { FileKind kind; const char *name, *hash; } tables[] = {
  {RECENT, "latest100", "766dab39088e01183634e4ed0b403e352cebbde02452778bcb78772fac24a631"},
  {CHANGES, "distinct100", "c4ce0ed692250cbc92718d88bc67806969830b83cccb6f91816a8354826e19c0"},
  {LINKED, "linked100", "65d0f1b8d188f282080735551ee904a618b66585e9d3711cb8fc757b21e97155"},
  {UNION_ROWS, "plans", "f31fa915b20d84c7b3cbe85cb6bf47f0368a28be07df8c0f7c3bac50f36f803c"},
  {MEASURES, "measurements", "0da93404d2a56f193bd3be08e3477911007c41253efde5ac8abd6cfbc33f7d57"}
};

static int included(FileKind kind, const Case *r) {
  switch (kind) {
    case RECENT: return r->recent;
    case CHANGES: return r->distinct;
    case LINKED: return r->linked;
    case UNION_ROWS: case MEASURES: return 1;
  }
  return 0;
}

static int matches(sqlite3_stmt *s, const Case *r) {
  unsigned id, rank, created, closed, k = 6;
  const char *title = field(s, 4), *base = field(s, 5), *snapshot = field(s, 10);
  StoreHash hash;
  if (!row_number(s, 0, &id) || id != r->issue || !row_number(s, 1, &rank) ||
      rank != r->rank || !row_number(s, 2, &created) || created != r->opened ||
      !row_number(s, 3, &closed) || closed != r->closed || !title ||
      !digest(title, strlen(title), &hash) || strcmp(hash.tag, r->title.tag) ||
      !base || strcmp(base, r->base.oid) || !snapshot ||
      strcmp(snapshot, r->link == OPENING ? "opening" : "pre_change")) return 0;
  if (r->recent && (!field(s, k) || strcmp(field(s, k++), "latest100"))) return 0;
  if (r->distinct && (!field(s, k) || strcmp(field(s, k++), "distinct100"))) return 0;
  if (r->linked && (!field(s, k) || strcmp(field(s, k++), "linked100"))) return 0;
  return sqlite3_column_int(s, 9) == (int)(k - 6) && sqlite3_column_type(s, 11) == SQLITE_NULL;
}

M5Status crosscheck(sqlite3 *db, const Census *c, const char *name, char *input, Report *out) {
  const char *sql = "select " J("issue") "," J("rank") "," TIME("created") ","
    TIME("closed") "," J("title") "," J("base") "," J("sets[0]") "," J("sets[1]") ","
    J("sets[2]") ", json_array_length(" J("sets") ")," J("snapshot") ","
    "json_type(value,'$.body') from (select ?1 as value)";
  sqlite3_stmt *s = NULL;
  unsigned file, i, n = 0, open = 0, overlap = 0;
  M5Status status = M5_OK;
  for (file = 0; file < sizeof tables / sizeof tables[0]; ++file)
    if (!strcmp(name, tables[file].name)) break;
  if (file == sizeof tables / sizeof tables[0]) return M5_BAD;
  if (!pinned(input, tables[file].hash)) return M5_STALE;
  if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) return finish_rows(s, M5_TOOL);
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    char *line;
    if (!included(tables[file].kind, r)) continue;
    line = take(&input, '\n');
    if (!line || !*line || sqlite3_bind_text(s, 1, line, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_step(s) != SQLITE_ROW || !matches(s, r) ||
        sqlite3_step(s) != SQLITE_DONE || sqlite3_reset(s) != SQLITE_OK) {
      status = M5_BAD;
      break;
    }
    ++n;
    open += r->link == OPENING;
    overlap += r->recent && r->distinct;
  }
  if (input && *input) status = M5_BAD;
  if (status == M5_OK)
    status = append_line(out, "%s\t%u\t%u\t%u\t%s\n", name, n, open, overlap, tables[file].hash);
  return finish_rows(s, status);
}
