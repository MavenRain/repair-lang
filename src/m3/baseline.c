/* Frequency arm of the historical edit shape baseline. Each distinct
   originating commit has one vote per old kind, split among its hunks. */
#include "m3/internal.h"
#include <string.h>

static const char *operation(M3Change change) {
  switch (change) {
    case M3_INSERT: return "insert";
    case M3_DELETE: return "delete";
    case M3_REPLACE: return "replace";
  }
  return "?";
}

static int tie(const M3Shape *a, const M3Shape *b) {
  int c = strcmp(operation(a->change), operation(b->change));
  return c ? c : strcmp(a->after, b->after);
}

/* Use one common denominator. At most eight positive factors sum to
   at most 128, so even eight times their product fits in uint64_t. */
int m3_prediction(const M3Grammar *g, const char *kind, M3Buffer *out) {
  unsigned counts[M3_FILES] = {0}, voters = 0;
  size_t group[M3_FILES], i, j;
  uint64_t divisor = 1, best = 0;
  const M3Shape *winner = NULL;
  for (i = 0; i < g->history.count; ++i) {
    for (j = 0; j < i; ++j)
      if (!strcmp(g->history.file[i].commit.hex, g->history.file[j].commit.hex)) break;
    group[i] = j;
  }
  for (i = 0; i < g->nshapes; ++i)
    if (!strcmp(kind, g->shapes[i].before)) ++counts[group[g->shapes[i].file]];
  for (i = 0; i < g->history.count; ++i)
    if (counts[i]) {
      divisor *= counts[i];
      ++voters;
    }
  for (i = 0; i < g->nshapes; ++i) {
    const M3Shape *s = &g->shapes[i];
    uint64_t vote = 0;
    if (strcmp(kind, s->before)) continue;
    for (j = 0; j < g->nshapes; ++j) {
      const M3Shape *other = &g->shapes[j];
      if (!strcmp(kind, other->before) && !tie(s, other))
        vote += divisor / counts[group[other->file]];
    }
    if (!winner || vote > best || (vote == best && tie(s, winner) < 0)) {
      winner = s;
      best = vote;
    }
  }
  if (!winner) return m3_write(out, "frequency %s abstain\n", kind);
  return m3_write(out, "frequency %s %s %s %llu/%llu %u\n", kind,
                  operation(winner->change), winner->after,
                  (unsigned long long)best, (unsigned long long)(voters * divisor), voters);
}

int m3_baseline(const M3Grammar *g, M3Buffer *out) {
  size_t i, j;
  if (!m3_write(out, "repair-shapes-1 %s eligible=%zu skipped=%zu\n",
                g->packet.tag, g->nshapes, g->skipped)) return 0;
  for (i = 0; i < g->nshapes; ++i) {
    const M3Shape *s = &g->shapes[i];
    if (!m3_write(out, "event %zu %zu..%zu %zu..%zu %s %zu..%zu %s %s %zu..%zu\n",
                  s->file, s->old_lines.start, s->old_lines.end,
                  s->new_lines.start, s->new_lines.end, s->before,
                  s->old_anchor.start, s->old_anchor.end, operation(s->change),
                  s->after, s->new_anchor.start, s->new_anchor.end)) return 0;
  }
  for (i = 0; i < g->nshapes; ++i) {
    const char *kind = g->shapes[i].before;
    for (j = 0; j < i && strcmp(g->shapes[j].before, kind); ++j) {}
    if (j == i && !m3_prediction(g, kind, out)) return 0;
  }
  return 1;
}
