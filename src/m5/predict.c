/* Predict unordered hunk types before opening evaluation labels.
   Every donor must have its own zero mask for this query. */
#include "m5/forecast.h"

typedef struct {
  CommitId commit;
  unsigned issue;
} Origin;
typedef struct {
  Origin origin;
  unsigned slot;
} Donor;

static int origins(char **ledger, Origin *past) {
  unsigned i;
  if (!take(ledger, '\n')) return 0;
  for (i = 0; i < M5_HISTORY; ++i) {
    char *line = take(ledger, '\n'), *kind = take(&line, '\t');
    if (!kind || strcmp(kind, "prior") || !number(take(&line, '\t'), &past[i].issue) ||
        !object_id(&past[i].commit, take(&line, '\t'))) return 0;
  }
  return take(ledger, '\n') != NULL;
}

static int donors(char *pool, const Origin *past, Donor *selected) {
  unsigned i;
  for (i = 0; i < DONORS; ++i) {
    char *line = take(&pool, '\n');
    Origin *row = &selected[i].origin;
    unsigned j;
    if (!take(&line, ' ') || !object_id(&row->commit, take(&line, ' ')) ||
        !number(take(&line, ' '), &row->issue)) return 0;
    for (j = 0; j < i; ++j)
      if (!strcmp(row->commit.oid, selected[j].origin.commit.oid)) return 0;
    for (j = 0; j < M5_HISTORY; ++j)
      if (past[j].issue == row->issue && !strcmp(row->commit.oid, past[j].commit.oid)) break;
    if (j == M5_HISTORY) return 0;
    selected[i].slot = j;
  }
  return pool && !*pool;
}

static M5Status patterns(char *rules, const Donor *selected, Patterns *p) {
  while (rules && *rules) {
    char *row = take(&rules, '\n'), *kind = take(&row, '\t');
    char *commit = take(&row, '\t');
    unsigned i;
    M5Status rc;
    if (!kind || !commit || !take(&row, '\t')) return M5_BAD;
    if (strcmp(kind, "shape")) continue;
    for (i = 0; i < DONORS && strcmp(selected[i].origin.commit.oid, commit); ++i) {}
    if (i == DONORS || !row) return M5_BAD;
    /* Keep the M3 operation ordinal, old kind and new kind as one key. */
    for (char *s = row; *s; ++s) if (*s == '\t') *s = ':';
    rc = offer_shape(p, i, row);
    if (rc != M5_OK) return rc;
  }
  return M5_OK;
}

static M5Status forecast(char **input, Report *out) {
  static Patterns prior;
  Origin past[M5_HISTORY];
  Donor selected[DONORS];
  char *ledger = input[0];
  unsigned n = 0;
  M5Status rc;
  if (!pinned(ledger, "ead307b720eb9dc9e9cc1139e2fef0387f43df516f7d860a73dea78195569b2c") ||
      !pinned(input[1], "23de017b08ea976ab62d72cb2a2f3112204bb75932bc6aedb21934afe2d2688e") ||
      !pinned(input[2], "645d3e853cf0bf5baaa677c399df55fdb8c26cb1bffdc602d007603f1e15497e"))
    return M5_STALE;
  if (!origins(&ledger, past) || !donors(input[1], past, selected)) return M5_BAD;
  rc = patterns(input[2], selected, &prior);
  if (rc != M5_OK) return rc;
  while (ledger && *ledger) {
    char *line = take(&ledger, '\n'), *kind = take(&line, '\t');
    CommitId base;
    unsigned id, i, admitted = 0;
    unsigned char allow[DONORS];
    char mask[DONORS + 1];
    Ranked best[TOP];
    if (!kind || strcmp(kind, "query") || !number(take(&line, '\t'), &id) ||
        !object_id(&base, take(&line, '\t')) || !take(&line, '\t') ||
        !take(&line, '\t') || !line || strlen(line) != M5_HISTORY) return M5_BAD;
    for (i = 0; i < DONORS; ++i) {
      allow[i] = line[selected[i].slot] == '0';
      mask[i] = allow[i] ? '1' : '0';
      admitted += allow[i];
    }
    mask[DONORS] = 0;
    rc = top_shapes(&prior, allow, best);
    if (rc != M5_OK) return rc;
    rc = append_line(out, "%u\t%s\t%u\t%s", id, base.oid, admitted, mask);
    for (i = 0; i < TOP && rc == M5_OK; ++i)
      rc = append_line(out, "\t%s\t%u", best[i].name, best[i].support);
    if (rc == M5_OK) rc = append_line(out, "\n");
    if (rc != M5_OK) return rc;
    ++n;
  }
  return n == M5_TARGETS ? M5_OK : M5_BAD;
}

int main(int argc, char **argv) {
  static Report out;
  char *input[3];
  M5Status rc;
  (void)argv;
  if (argc != 1) return deliver(M5_BAD, &out);
  rc = receive(input, 3);
  if (rc == M5_OK) rc = forecast(input, &out);
  return deliver(rc, &out);
}
