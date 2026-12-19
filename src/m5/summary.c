#include "m5/grade.h"

int m5_columns(char **rows, char **f, unsigned n) {
  char *p = take(rows, '\n');
  unsigned i;
  if (!p || !*rows) return 0;
  for (i = 0; i < n; ++i) if (!(f[i] = take(&p, '\t')) || !*f[i]) return 0;
  return !p;
}

/* One contribution per issue to each of its two populations. The union
   and the overlap are crosschecks, never additional observations. */
enum {
  TOTAL, LABELS, BROAD, EDITED, AVAILABLE, PARSED, RAW, TYPED,
  FILES, READABLE, OVER, COMPARISONS, FUNCTIONS, LOCATED, SCOPE_TYPE, UNSUPPORTED,
  LIMITED, BYTES, TARGETS, ABSENT, NAMED, TOP_FILES, ALL_FILES, FIRST_FILE,
  FIVE_FILES, EXAMPLES, NO_HISTORY, SHAPED, EVENTS, FIRST_SHAPE, FIVE_SHAPES,
  LAB_ANCHOR, LAB_CONDITIONED, LAB_FREQUENCY, NCOL
};
static const char *const names[NCOL] = {
  "cases", "graded", "groups", "edited", "with_files", "with_parse",
  "with_if", "with_m3", "files", "parsed", "file_limits", "guards",
  "functions", "m3", "scope_type", "unsupported", "fn_limits", "bytes",
  "targets", "unavailable", "mentions_changed", "files_found5", "complete5",
  "file1", "file5", "donors", "no_donors", "shape_eligible", "events",
  "shape1", "shape5", "lab_anchor5", "lab_joint5", "lab_freq5"
};
typedef struct { unsigned long long n[NCOL]; } Counts;

static int aligned(const Case *r, char **rows, unsigned n, unsigned *out) {
  char *f[17];
  unsigned id, i;
  if (n > 17 || n < 2 || !m5_columns(rows, f, n) || !number(f[0], &id) ||
      r->issue != id || strcmp(r->base.oid, f[1])) return 0;
  for (i = 2; i < n; ++i) if (!number(f[i], &out[i - 2])) return 0;
  return 1;
}

static int contribution(const Case *r, char **files, char **shapes, Counts *a) {
  unsigned f[15], s[6];
  int graded = r->link != OPENING;
  if (!aligned(r, files, 17, f) || !aligned(r, shapes, 8, s) ||
      (f[10] > 0) != graded || f[11] > f[10] || f[12] > 1 ||
      f[13] > f[10] || f[13] > TOP || f[13] > f[0] || f[14] > TOP ||
      f[14] > f[0] || (!f[14] != !f[13]) || s[0] > DONORS ||
      s[2] > TOP || s[3] > TOP || s[4] > TOP || s[5] > TOP ||
      (!graded && (s[1] || f[12])) || (!s[1] && (s[2] || s[3] || s[4] || s[5])) ||
      (!s[0] && s[2])) return 0;
  a->n[TOTAL] = 1;
  a->n[LABELS] = graded;
  a->n[BROAD] = r->link == GROUP;
  a->n[EDITED] = r->edited != 0;
  a->n[AVAILABLE] = f[0] != 0;
  a->n[PARSED] = f[1] != 0;
  a->n[RAW] = f[3] != 0;
  a->n[TYPED] = f[5] != 0;
  a->n[FILES] = f[0];
  a->n[READABLE] = f[1];
  a->n[OVER] = f[2];
  a->n[COMPARISONS] = f[3];
  a->n[FUNCTIONS] = f[4];
  a->n[LOCATED] = f[5];
  a->n[SCOPE_TYPE] = f[6];
  a->n[UNSUPPORTED] = f[7];
  a->n[LIMITED] = f[8];
  a->n[BYTES] = f[9];
  a->n[TARGETS] = f[10];
  a->n[ABSENT] = f[11];
  a->n[NAMED] = f[12];
  a->n[TOP_FILES] = f[13];
  a->n[ALL_FILES] = graded && f[13] == f[10];
  a->n[FIRST_FILE] = f[14] == 1;
  a->n[FIVE_FILES] = f[14] != 0;
  a->n[EXAMPLES] = s[0];
  a->n[NO_HISTORY] = !s[0];
  a->n[SHAPED] = s[1] != 0;
  a->n[EVENTS] = s[1];
  a->n[FIRST_SHAPE] = s[2] == 1;
  a->n[FIVE_SHAPES] = s[2] != 0;
  a->n[LAB_ANCHOR] = s[3] != 0;
  a->n[LAB_CONDITIONED] = s[4] != 0;
  a->n[LAB_FREQUENCY] = s[5] != 0;
  return 1;
}

static void count(Counts *to, const Counts *from) {
  unsigned i;
  for (i = 0; i < NCOL; ++i) to->n[i] += from->n[i];
}

M5Status summarize_scores(const Census *c, char *files, char *shapes, Report *out) {
  Counts d = {{0}}, l = {{0}}, both = {{0}}, all = {{0}};
  M5Status rc;
  unsigned i;
  if (!pinned(files, "0472c5b86911bed9652f65622dbfab614ce975374fa5bc8f8c315766196f33bb") ||
      !pinned(shapes, "553169d0703d483d96d38db1404d861facbe0b5ac2f2abae453e193a0341294f"))
    return M5_STALE;
  for (i = 0; i < M5_CASES; ++i) {
    const Case *r = &c->row[i];
    Counts row = {{0}};
    if (!r->distinct && !r->recent) continue;
    if (!contribution(r, &files, &shapes, &row)) return M5_BAD;
    count(&all, &row);
    if (r->distinct) count(&d, &row);
    if (r->recent) count(&l, &row);
    if (r->recent && r->distinct) count(&both, &row);
  }
  if (!files || *files || !shapes || *shapes || d.n[TOTAL] != 100 || l.n[TOTAL] != 100 ||
      both.n[TOTAL] != 44 || all.n[TOTAL] != M5_TARGETS) return M5_BAD;
  rc = append_line(out, "metric\tdistinct100\tlatest100\toverlap\tunion\n");
  for (i = 0; i < NCOL && rc == M5_OK; ++i) {
    if (!names[i] || d.n[i] + l.n[i] != both.n[i] + all.n[i]) return M5_BAD;
    rc = append_line(out, "%s\t%llu\t%llu\t%llu\t%llu\n", names[i], d.n[i], l.n[i],
                     both.n[i], all.n[i]);
  }
  return rc;
}
