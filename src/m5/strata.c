#include "m5/grade.h"

int count_history(const char *masks, unsigned unique, unsigned *counts) {
  static const char hex[] = "0123456789abcdef";
  unsigned n[HISTORY_COLUMNS] = {0};
  if (!masks || !*masks || strlen(masks) > M5_HISTORY) return 0;
  while (*masks) {
    const char *match = strchr(hex, *masks++);
    unsigned flags;
    if (!match) return 0;
    flags = (unsigned)(match - hex);
    n[ROWS_HELD] += (flags & HELD) != 0;
    n[NOT_REACHABLE] += (flags & OUTSIDE) != 0;
    n[COMMITTED_LATE] += (flags & LATE_COMMIT) != 0;
    n[CLOSED_LATE] += (flags & LATE_CLOSE) != 0;
    n[ROWS_KEPT] += !flags;
  }
  if (unique > n[ROWS_KEPT] || (!unique != !n[ROWS_KEPT])) return 0;
  n[UNIQUE_CHANGES] = unique;
  memcpy(counts, n, sizeof n);
  return 1;
}

enum {
  CASE_COUNT = HISTORY_COLUMNS, NO_PAST, PATCH, PROPOSAL, QUOTED, EXAMPLE, FLAGGED,
  BOTH_MARKS, BYTES_LIMIT, LINE_LIMIT, NON_ASCII, EMPTY_BODY, NO_DEMAND, COUNT
};
typedef struct { unsigned n[COUNT]; } Stratum;
static const char *const labels[COUNT] = {
  "held", "unreachable", "late_commit", "late_close", "eligible_rows", "unique_changes",
  "cases", "no_eligible", "patch", "proposal", "quote", "example", "patch_or_proposal",
  "flagged_example", "bytes", "lines", "encoding", "empty", "no_demand"
};

static int history_row(const Case *r, char **ledger, Stratum *row) {
  char *f[6];
  unsigned id, opened, unique;
  if (!m5_columns(ledger, f, 6) || strcmp(f[0], "query") ||
      !number(f[1], &id) || id != r->issue || strcmp(r->base.oid, f[2]) ||
      !number(f[3], &opened) || opened != r->opened || !number(f[4], &unique) ||
      strlen(f[5]) != M5_HISTORY || !count_history(f[5], unique, row->n)) return 0;
  row->n[NO_PAST] = !unique;
  return 1;
}

static int markers(const Case *r, char **f, Stratum *row) {
  unsigned i, id;
  if (!number(f[0], &id) || id != r->issue || strcmp(f[6], r->base.oid)) return 0;
  for (i = PATCH; i <= EXAMPLE; ++i) {
    if (!number(f[14 + i - PATCH], &row->n[i]) || row->n[i] > 1) return 0;
  }
  row->n[CASE_COUNT] = 1;
  row->n[FLAGGED] = row->n[PATCH] || row->n[PROPOSAL];
  row->n[BOTH_MARKS] = row->n[FLAGGED] && row->n[EXAMPLE];
  if (!strcmp(f[13], "bytes")) row->n[BYTES_LIMIT] = 1;
  else if (!strcmp(f[13], "lines")) row->n[LINE_LIMIT] = 1;
  else if (!strcmp(f[13], "encoding")) row->n[NON_ASCII] = 1;
  else if (!strcmp(f[13], "empty")) row->n[EMPTY_BODY] = 1;
  else if (!strcmp(f[13], "no-demand")) row->n[NO_DEMAND] = 1;
  else return 0;
  return 1;
}

static void include(Stratum *total, const Stratum *row) {
  unsigned i;
  for (i = 0; i < COUNT; ++i) total->n[i] += row->n[i];
}

static M5Status annotate(const Case *r, char **f, const Stratum *row, Report *out) {
  const unsigned *n = row->n;
  return append_line(out,
    "%u\t%s\t%d\t%d\t%d\t%s\t%u\t%u\t%s\t%s\t%s\t%u\t%u\t%u\t%u"
    "\t%u\t%u\t%u\t%u\t%u\t%u\n",
    r->issue, r->base.oid, r->distinct, r->recent, r->linked, f[5],
    r->opened, r->edited, f[10], f[11], f[13],
    n[PATCH], n[PROPOSAL], n[QUOTED], n[EXAMPLE], n[ROWS_HELD], n[NOT_REACHABLE],
    n[COMMITTED_LATE], n[CLOSED_LATE], n[ROWS_KEPT], n[UNIQUE_CHANGES]);
}

M5Status disclosures(const Census *c, char *catalog, char *ledger, int rows, Report *out) {
  Stratum distinct = {{0}}, recent = {{0}}, both = {{0}}, all = {{0}};
  unsigned i;
  M5Status rc;
  if (!pinned(catalog, "0df33d7481ef9687c8c5eac97d8995baef50ecd3bb85d11f588f178b9bfebbae") ||
      !pinned(ledger, "ead307b720eb9dc9e9cc1139e2fef0387f43df516f7d860a73dea78195569b2c"))
    return M5_STALE;
  for (i = 0; i < M5_HISTORY + 2; ++i) if (!take(&ledger, '\n')) return M5_BAD;
  for (i = 0; i < M5_CASES; ++i) {
    char *f[18];
    Stratum row = {{0}};
    const Case *r = &c->row[i];
    if (!m5_columns(&catalog, f, 18) || !markers(r, f, &row)) return M5_BAD;
    if (!r->distinct && !r->recent) continue;
    if (!history_row(r, &ledger, &row)) return M5_BAD;
    include(&all, &row);
    if (r->distinct) include(&distinct, &row);
    if (r->recent) include(&recent, &row);
    if (r->distinct && r->recent) include(&both, &row);
    if (rows) {
      rc = annotate(r, f, &row, out);
      if (rc != M5_OK) return rc;
    }
  }
  if (!catalog || *catalog || !ledger || *ledger || all.n[CASE_COUNT] != M5_TARGETS)
    return M5_BAD;
  if (rows) return M5_OK;
  rc = append_line(out, "metric\tdistinct100\tlatest100\toverlap\tunion\n");
  for (i = 0; i < COUNT && rc == M5_OK; ++i) {
    if (!labels[i] || distinct.n[i] + recent.n[i] != both.n[i] + all.n[i]) return M5_BAD;
    rc = append_line(out, "%s\t%u\t%u\t%u\t%u\n", labels[i], distinct.n[i], recent.n[i],
                     both.n[i], all.n[i]);
  }
  return rc;
}
