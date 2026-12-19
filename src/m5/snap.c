/* Compare an independent Git traversal with the closure computed from
   the audited graph. Resolve references against ordinary tracked files. */
#include "m5/history.h"

enum { FILES = 8192, REFERENCES = 4096 };
typedef struct { const char *path; CommitId blob; } Tracked;
typedef struct { unsigned issue, index; } Hit;

static M5Status traversal(const Graph *g, unsigned base, char *walk, Report *out) {
  Reachable computed, actual;
  unsigned i, count = 0;
  if (!ancestors(g, base, &computed)) return M5_STALE;
  memset(&actual, 0, sizeof actual);
  while (walk && *walk) {
    char *row = take(&walk, '\n'), *when = take(&row, ' ');
    unsigned t;
    if (!walk || !row || !number(when, &t) || !lookup(g, row, &i) ||
        actual.seen[i] || t != g->rows[i].time) return M5_BAD;
    ++count;
    actual.seen[i] = 1;
  }
  if (memcmp(actual.seen, computed.seen, COMMITS)) return M5_STALE;
  return append_line(out, "checked\t%s\t%u\n", g->rows[base].id.oid, count);
}

static M5Status locate(const char *base, char *refs, char *tree, Report *out) {
  static Tracked files[FILES];
  Hit hits[REFERENCES];
  unsigned n = 0, count = 0;
  while (tree && *tree) {
    char *row = take(&tree, '\n'), *mode = take(&row, ' '), *kind = take(&row, ' ');
    char *oid = take(&row, '\t');
    if (!tree || !kind || !oid || !row || !*row) return M5_BAD;
    if (strcmp(mode, "100644") && strcmp(mode, "100755")) continue;
    if (n == FILES) return M5_LIMIT;
    if (strcmp(kind, "blob") || !object_id(&files[n].blob, oid)) return M5_BAD;
    files[n++].path = row;
  }
  if (!n) return M5_BAD;
  while (refs && *refs) {
    char *row = take(&refs, '\n'), *issue = take(&row, '\t'), *rev = take(&row, '\t');
    char *offset = take(&row, '\t');
    unsigned id, at, file, i, rank = 1;
    M5Status rc;
    if (!refs || !row || !rev || !number(issue, &id) || !number(offset, &at))
      return M5_BAD;
    if (strcmp(base, rev)) continue;
    for (file = 0; file < n && strcmp(row, files[file].path); ++file) {}
    if (file == n) {
      rc = append_line(out, "absent\t%u\t%s\t%u\t%s\n", id, base, at, row);
      if (rc != M5_OK) return rc;
      continue;
    }
    for (i = 0; i < count; ++i) if (hits[i].issue == id) {
      if (hits[i].index == file) break;
      ++rank;
    }
    if (i != count) continue;
    if (count == REFERENCES) return M5_LIMIT;
    hits[count].issue = id;
    hits[count++].index = file;
    rc = append_line(out, "path\t%u\t%s\t%u\t%u\t%s\t%s\n", id, base, at,
                     rank, files[file].blob.oid, row);
    if (rc != M5_OK) return rc;
  }
  return M5_OK;
}

int main(int argc, char **argv) {
  static Graph graph;
  static Report out;
  unsigned base;
  char *f[4];
  M5Status rc;
  if (argc != 2) return deliver(M5_BAD, &out);
  rc = receive(f, 4);
  if (rc == M5_OK &&
      (!pinned(f[0], "ff55d5020b5b3109bafd7695d688238a7753413e15f5268fe7a2955684a2810b") ||
       !pinned(f[1], "bc5c29acf81178eb231d1ed7b4b93e69fb6772418fd68582d11dd29b13147a0c")))
    rc = M5_STALE;
  if (rc == M5_OK) rc = parse_graph(&graph, f[0]);
  if (rc == M5_OK && !lookup(&graph, argv[1], &base)) rc = M5_STALE;
  if (rc == M5_OK) rc = traversal(&graph, base, f[2], &out);
  if (rc == M5_OK) rc = locate(argv[1], f[1], f[3], &out);
  return deliver(rc, &out);
}
