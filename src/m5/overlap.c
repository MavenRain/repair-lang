/* Compare an issue with the two sides of its Rust diff, after search.
   The Git command and its output are trusted recordings. A shared line
   can be a coincidence. It never changes a verdict. */
#include "m5/grade.h"

static size_t trimmed(const char **p, size_t n) {
  while (n && (**p == ' ' || **p == '\t')) { ++*p; --n; }
  while (n && ((*p)[n - 1] == ' ' || (*p)[n - 1] == '\t' || (*p)[n - 1] == '\r')) --n;
  return n;
}

/* Accept a full line, optionally carrying its diff marker. */
static unsigned shared_line(const char *body, const char *line, size_t n, char side) {
  unsigned i = 1;
  while (*body) {
    size_t width = strcspn(body, "\n"), m;
    const char *s = body;
    m = trimmed(&s, width);
    if (m == n && !memcmp(s, line, n)) return i;
    if (m && *s == side) {
      ++s;
      if (trimmed(&s, m - 1) == n && !memcmp(s, line, n)) return i;
    }
    body += width;
    if (*body) ++body;
    ++i;
  }
  return 0;
}

M5Status quoted_change(const char *text, char *diff, LineMatches *counts) {
  int hunk = 0, file = 0;
  LineMatches m = {{0}, {0}};
  if (!text || !diff || !counts) return M5_BAD;
  if (strlen(text) > M5_CAP || strlen(diff) > M5_CAP) return M5_LIMIT;
  while (*diff) {
    char *line = take(&diff, '\n');
    if (!diff) return M5_BAD;
    if (!strncmp(line, "diff --git ", 11)) {
      file = 1;
      hunk = 0;
    } else if (!file) return M5_BAD;
    else if (!strncmp(line, "@@ -", 4)) hunk = 1;
    else if (hunk && (*line == '-' || *line == '+')) {
      LineCounts *side = *line == '-' ? &m.minus : &m.plus;
      const char *s = line + 1;
      size_t width = trimmed(&s, strlen(s));
      unsigned match;
      if (width < 16) continue;
      ++side->total;
      match = shared_line(text, s, width, *line);
      if (match) {
        if (!side->shared) side->first = match;
        ++side->shared;
      }
    } else if (hunk && *line != '\\' && *line != ' ') return M5_BAD;
  }
  *counts = m;
  return M5_OK;
}

static int graded(const Case *r) {
  return (r->distinct || r->recent) && r->link != OPENING;
}

#define QUERIES_PIN "9f698f5d0821915573d4ede1cc43692bdc15f3f0545f8abc710f683a03ba71d5"
#define OBSERVED_PIN "ad81c17f1ffc50c52e6d39570b8094ae9c8d4d5d89fc0a43d5de0fab67f43c3b"

M5Status graded_pairs(const Census *c, const char *issues, const char *observed, Report *out) {
  unsigned i;
  if (!pinned(issues, QUERIES_PIN) || !pinned(observed, OBSERVED_PIN)) return M5_STALE;
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    if (graded(r)) {
      M5Status rc = append_line(out, "%u\t%s\t%s\n", r->issue, r->base.oid, r->target.oid);
      if (rc != M5_OK) return rc;
    }
  }
  return M5_OK;
}

static M5Status read_overlap(sqlite3 *db, const char *issues, unsigned id,
                             const char *base, char *diff, LineMatches *m) {
  const char *sql = "select json_extract(value,'$.issue'),json_extract(value,'$.base'),"
                    "json_extract(value,'$.body') from json_each(?1)";
  sqlite3_stmt *s = NULL;
  int step;
  if (!start_rows(db, &s, sql, issues)) return finish_rows(s, M5_TOOL);
  while ((step = sqlite3_step(s)) == SQLITE_ROW) {
    unsigned n;
    if (!row_number(s, 0, &n)) return finish_rows(s, M5_BAD);
    if (n == id) {
      const char *b = field(s, 1), *text = field(s, 2);
      if (!b || !text || strcmp(base, b)) return finish_rows(s, M5_STALE);
      return finish_rows(s, quoted_change(text, diff, m));
    }
  }
  return finish_rows(s, step == SQLITE_DONE ? M5_STALE : M5_TOOL);
}

M5Status issue_overlap(sqlite3 *db, const Census *c, const char *issues,
                       char *diff, Report *out) {
  unsigned id, i;
  char *f[3];
  if (!pinned(issues, QUERIES_PIN)) return M5_STALE;
  if (!m5_columns(&diff, f, 3) || !number(f[0], &id)) return M5_BAD;
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    if (r->issue == id) {
      LineMatches m;
      M5Status rc;
      if (!graded(r) || strcmp(f[1], r->base.oid) || strcmp(f[2], r->target.oid))
        return M5_STALE;
      rc = read_overlap(db, issues, id, f[1], diff, &m);
      if (rc != M5_OK) return rc;
      return append_line(out, "%u\t%d\t%d\t%u\t%u\t%u\t%u\t%u\t%u\n",
        r->issue, r->distinct, r->recent, m.minus.total, m.minus.shared, m.minus.first,
        m.plus.total, m.plus.shared, m.plus.first);
    }
  }
  return M5_STALE;
}
