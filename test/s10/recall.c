/* Post-run evaluator for these fixed, ASCII fixtures. Link only the store
   hash, never the ranker. Read and check every replay before any labels. */
#include "m2/locate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N = 11, INPUTS = 4, LEVELS = 3, CUTS = 3, FIELDS = 20 };
static const char *const ids[N] = {
  "plant", "01", "02", "03", "04", "05", "06", "07", "08", "09", "10"
};
static const char *const files[INPUTS] = {
  "counter.rs", "counter.rs", "quota.rs", "src/queue.rs"
};
static const char *const levels[LEVELS] = {"file", "definition", "anchor"};
static const unsigned cutoffs[CUTS] = {1, 3, 5};
static char source[INPUTS][M1_SOURCE_CAP + 1], reports[N][M2_REPORT];
static char data[M2_WIRE + 1], again[M2_WIRE + 1], corpus[4 * M1_SOURCE_CAP];
static StoreHash revision[N];

typedef struct { unsigned lo, hi, score; } Rank;
typedef struct { unsigned count, last, lower, through; } Order;
typedef struct {
  const char *file, *symbol;
  M1Span decl, node;
  StoreHash src, function, expression;
} Label;
typedef struct {
  Rank rank[LEVELS];
  const char *origin, *decision, *repair, *model;
} Result;

static int load(const char *root, const char *dir, const char *name,
                char *out, size_t cap, size_t *length) {
  char path[4096];
  FILE *f;
  size_t n;
  int k = snprintf(path, sizeof path, "%s/%s/%s", root, dir, name), ok;
  if (k < 0 || (size_t)k >= sizeof path || !(f = fopen(path, "rb"))) return 0;
  n = fread(out, 1, cap, f);
  ok = n && n < cap && feof(f) && !ferror(f);
  if (fclose(f) || !ok) return 0;
  out[n] = 0;
  if (length) *length = n;
  return length || !memchr(out, 0, n);
}

static int hash(const char *p, size_t n, StoreHash *out) {
  Sha256 h;
  sha_init(&h);
  if (!sha_update(&h, p, n)) return 0;
  sha_finish(&h, out);
  return 1;
}

static int append(char *out, size_t cap, size_t *n, const char *s) {
  int wrote;
  if (*n >= cap) return 0;
  wrote = snprintf(out + *n, cap - *n, "%zu:%s", strlen(s), s);
  if (wrote < 0 || (size_t)wrote >= cap - *n) return 0;
  *n += (size_t)wrote;
  return 1;
}

static int fixture(const char *repo, unsigned i) {
  size_t len = 0;
  unsigned f;
  for (f = i ? 1 : 0; f < (i ? INPUTS : 1); ++f) {
    if (!load(repo, i ? "test/s10/corpus" : "test/fixtures/m1", files[f],
              source[f], sizeof source[f], NULL) ||
        !append(corpus, sizeof corpus, &len, files[f]) ||
        !append(corpus, sizeof corpus, &len, source[f])) return 0;
  }
  return hash(corpus, len, &revision[i]);
}

/* The leading fields have the exact issue and the independently rebuilt
   tree. Check the captured rank command and both passes byte for byte. */
static int complete(const char *repo, const char *runs, unsigned i) {
  char name[32], issue[M2_ISSUE + 1], log[4096], expect[256];
  size_t n = 0, size, copy;
  StoreHash in, out;
  const char *id = ids[i];
  int k = snprintf(name, sizeof name, "case-%s.run", id);
  if (k < 0 || (size_t)k >= sizeof name ||
      !load(runs, ".", name, log, sizeof log, NULL) || strncmp(log, "exit 0\n", 7))
    return 0;
  k = snprintf(name, sizeof name, "%s.txt", i ? id : "issue");
  if (k < 0 || (size_t)k >= sizeof name ||
      !load(repo, i ? "test/s10/issues" : "test/s10", name, issue, sizeof issue, NULL) ||
      !fixture(repo, i) ||
      !append(again, sizeof again, &n, issue) || !append(again, sizeof again, &n, corpus) ||
      !load(runs, id, "rank.input", data, sizeof data, &size) ||
      size <= n || memcmp(data, again, n) ||
      !load(runs, id, "replay/rank.input", again, sizeof again, &copy) ||
      size != copy || memcmp(data, again, size) || !hash(data, size, &in)) return 0;
  if (!load(runs, id, "rank.stdout", reports[i], M2_REPORT, NULL) ||
      !load(runs, id, "replay/rank.stdout", again, M2_REPORT, NULL) ||
      strcmp(reports[i], again) || !hash(again, strlen(again), &out)) return 0;
  k = snprintf(expect, sizeof expect, "exit 0\nstdin %s\nstdout %s\n", in.tag, out.tag);
  return k > 0 && (size_t)k < sizeof expect &&
    load(runs, id, "rank.run", log, sizeof log, NULL) && !strncmp(log, expect, (size_t)k) &&
    load(runs, id, "replay/rank.run", log, sizeof log, NULL) && !strncmp(log, expect, (size_t)k);
}

/* Labels name literal, unique expressions inside the fixture's top-level
   functions. Derive half-open byte ranges without the production parser. */
static int target(char **v, unsigned i, Label *label) {
  char prefix[96];
  const char *src, *start, *end, *node, *other;
  unsigned f;
  int n = snprintf(prefix, sizeof prefix, "pub fn %s(", v[2]);
  if (n <= 0 || (size_t)n >= sizeof prefix || strcmp(ids[i], v[0])) return 0;
  for (f = i ? 1 : 0; f < INPUTS; ++f) if (!strcmp(files[f], v[1])) break;
  if (f == INPUTS || (!i && f)) return 0;
  src = source[f];
  start = strstr(src, prefix);
  if (!start || strstr(start + 1, prefix)) return 0;
  end = strstr(start, "\n}");
  node = strstr(start, v[3]);
  if (!end || !node || node + strlen(v[3]) > end) return 0;
  other = strstr(node + 1, v[3]);
  if (other && other < end) return 0;
  label->file = v[1];
  label->symbol = v[2];
  label->decl.start = (size_t)(start - src);
  label->decl.end = (size_t)(end - src) + 2;
  label->node.start = (size_t)(node - src);
  label->node.end = label->node.start + strlen(v[3]);
  return hash(src, strlen(src), &label->src) &&
    hash(start, label->decl.end - label->decl.start, &label->function) &&
    hash(node, strlen(v[3]), &label->expression);
}

static unsigned fields(char **p, char **v) {
  unsigned n = 0;
  char *s = *p, *end = strchr(s, '\n');
  if (!end) return 0;
  *end = 0;
  *p = end + 1;
  while (n < FIELDS) {
    char *t = strchr(s, '\t');
    if (t) *t = 0;
    if (!*s) return 0;
    v[n++] = s;
    if (!t) return n;
    s = t + 1;
  }
  return 0;
}

static int number(const char *s, unsigned *value) {
  unsigned n = 0;
  if (!*s || (s[0] == '0' && s[1])) return 0;
  for (; *s; ++s) {
    if (*s < '0' || *s > '9' || n > 100000) return 0;
    n = n * 10 + (unsigned)(*s - '0');
  }
  *value = n;
  return 1;
}

static int span(char **v, M1Span s) {
  unsigned start, end;
  return number(v[0], &start) && number(v[1], &end) &&
    start == s.start && end == s.end;
}

static int record(Order *o, Rank rank) {
  if (!rank.lo || rank.hi < rank.lo || rank.hi > M2_NODES ||
      rank.score > 1000000 || o->count >= M2_NODES) return 0;
  if (o->count == o->through) {
    if (rank.lo != o->count + 1 || (o->count && rank.score >= o->last)) return 0;
    o->lower = rank.lo;
    o->through = rank.hi;
    o->last = rank.score;
  } else if (rank.score != o->last || rank.lo != o->lower || rank.hi != o->through) return 0;
  ++o->count;
  return 1;
}

static int row(Result *r, Order *o, unsigned level, char **v, unsigned n, const Label *key) {
  Rank rank;
  if (n != (level == 0 ? 10u : level == 1 ? 16u : 17u) ||
      !number(v[1], &rank.lo) || !number(v[2], &rank.hi) ||
      !number(v[level ? 9 : 5], &rank.score) || !record(o, rank)) return 0;
  if (strcmp(v[3], key->file)) return 1;
  if (level && strcmp(v[4], key->symbol)) return 1;
  if (!level) {
    if (strcmp(v[6], key->src.tag)) return 0;
    r->origin = v[4];
  } else if (level == 1) {
    if (strcmp(v[5], "function_item") || !span(v + 6, key->decl) ||
        strcmp(v[14], key->function.tag)) return 0;
  } else {
    if (!span(v + 6, key->node)) return 1;
    if (strcmp(v[5], "binary_expression") || !span(v + 11, key->decl) ||
        strcmp(v[15], key->src.tag) || strcmp(v[16], key->expression.tag)) return 0;
  }
  if (r->rank[level].lo) return 0;
  r->rank[level] = rank;
  return 1;
}

static int assess(unsigned i, const Label *key, Result *r) {
  char *v[FIELDS], *p = reports[i];
  Order orders[LEVELS] = {{0}};
  unsigned level;
  if (fields(&p, v) != 3 || strcmp(v[0], "repair-m2") || strcmp(v[1], "1") ||
      strcmp(v[2], revision[i].tag)) return 0;
  while (*p) {
    unsigned n = fields(&p, v);
    if (!n) return 0;
    for (level = 0; level < LEVELS; ++level) {
      if (!strcmp(v[0], levels[level]) && !row(r, &orders[level], level, v, n, key))
        return 0;
    }
    if (!strcmp(v[0], "model")) {
      if (r->model || n != 6) return 0;
      r->model = v[1];
    } else if (!strcmp(v[0], "decision")) {
      if (r->decision || n != 4 || strcmp(v[3], "open")) return 0;
      r->decision = v[1];
    } else if (!strcmp(v[0], "repair")) {
      if (r->repair || n != 2 || *p) return 0;
      r->repair = v[1];
    }
  }
  for (level = 0; level < LEVELS; ++level)
    if (orders[level].count != orders[level].through) return 0;
  return r->decision && r->repair && r->model &&
    orders[0].count == (i ? 3u : 1u) && orders[1].count && orders[2].count;
}

static int labels(const char *repo, Result *a, unsigned first, unsigned end) {
  char buf[4096], *p = buf, *v[FIELDS];
  unsigned i;
  if (!load(repo, "test/s10", first ? "labels.tsv" : "plant.tsv", buf, sizeof buf, NULL))
    return 0;
  for (i = first; i < end; ++i) {
    Label key;
    if (fields(&p, v) != 4 || !target(v, i, &key) || !assess(i, &key, &a[i]) ||
        strcmp(a[first].model, a[i].model)) return 0;
  }
  return !*p;
}

static int hit(Rank r, unsigned k) {
  return r.score && r.lo && r.hi <= k;
}

static int stats(const Result *a, unsigned first, unsigned end) {
  unsigned i, j, k, refused = 0, declined = 0;
  unsigned hits[LEVELS][CUTS] = {{0}};
  if (printf("%s\t%s\nid\tpath\tfile\tdefinition\tanchor\tdecision\trepair\n",
      first ? "synthetic" : "plant", a[first].model) < 0) return 0;
  for (i = first; i < end; ++i) {
    const Result *r = &a[i];
    if (printf("%s\t%s", ids[i], r->origin ? r->origin : "absent") < 0) return 0;
    for (j = 0; j < LEVELS; ++j) {
      Rank rank = r->rank[j];
      if (rank.lo) {
        if (printf("\t%u-%u%s", rank.lo, rank.hi, rank.score ? "" : "*") < 0) return 0;
      } else if (printf("\tmiss") < 0) return 0;
      for (k = 0; k < CUTS; ++k) hits[j][k] += hit(rank, cutoffs[k]);
    }
    declined += strcmp(r->decision, "unique") != 0;
    refused += strcmp(r->repair, "ready") != 0;
    if (printf("\t%s\t%s\n", r->decision, r->repair) < 0) return 0;
  }
  for (j = 0; j < LEVELS; ++j)
    for (k = 0; k < CUTS; ++k) {
      unsigned count = hits[j][k], total = end - first;
      if (printf("%s@%u\t%u/%u\tmisses=%u\n", levels[j], cutoffs[k], count,
                 total, total - count) < 0) return 0;
    }
  return printf("rank refusals=%u/%u\trepair refusals=%u/%u\n", declined,
                end - first, refused, end - first) >= 0;
}

int main(int argc, char **argv) {
  Result a[N] = {0};
  unsigned i;
  if (argc != 3 || argv[1][0] != '/' || argv[2][0] != '/') return EXIT_FAILURE;
  for (i = 0; i < N; ++i)
    if (!complete(argv[1], argv[2], i)) {
      if (fprintf(stderr, "missing or inconsistent run %s\n", ids[i]) < 0) return 2;
      return EXIT_FAILURE;
    }
  if (!labels(argv[1], a, 0, 1) || !labels(argv[1], a, 1, N)) {
    if (fprintf(stderr, "invalid report or label\n") < 0) return 2;
    return EXIT_FAILURE;
  }
  if (puts("Ranks are inclusive. * means no evidence and counts as a miss.") < 0 ||
      !stats(a, 0, 1) || !stats(a, 1, N) || fflush(stdout)) return EXIT_FAILURE;
  return EXIT_SUCCESS;
}
