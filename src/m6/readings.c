#include "m6/readings.h"

static int point(char *s, unsigned *n, unsigned *limit) {
  char *left = take(&s, ',');
  return number(left, n) && number(s, limit);
}

static const Direction *lookup(const Readings *r, unsigned n, unsigned limit) {
  size_t i;
  for (i = 0; i < M6_POINTS; ++i)
    if (r->calls[i].n == n && r->calls[i].limit == limit) return &r->calls[i];
  return NULL;
}

/* There must be an observation for every step, even on a rejected plan.
   Never use the desired behavior as a fallback for a missing observation. */
static M1Status visit(Readings *r, size_t index) {
  const Direction *d = &r->calls[index];
  Window *result = &r->windows[index];
  if (!(d->bits & 1u)) return M1_OK;
  while (result->count < M6_FUEL) {
    if (!d || !d->n) return M1_MISMATCH;
    result->heights[result->count++] = d->n;
    if (!(d->bits & 2u)) return M1_OK;
    if (d->n <= 1) return M1_MISMATCH;
    if (result->count == M6_FUEL) {
      result->pending = 1;
      result->next = d->n - 1;
      return M1_OK;
    }
    d = lookup(r, d->n - 1, d->limit);
    if (!d) return M1_UNSUPPORTED;
  }
  return M1_TOOL;
}

static M1Status infer_windows(Readings *r) {
  size_t i, j;
  for (i = 0; i < M6_POINTS; ++i) {
    const Direction *d = &r->calls[i];
    if (d->bits > 3 || (!d->n && d->bits) || (d->n <= 1 && d->bits >= 2))
      return M1_MISMATCH;
    for (j = 0; j < i; ++j)
      if (r->calls[j].n == d->n && r->calls[j].limit == d->limit) return M1_MISMATCH;
  }
  for (i = 0; i < M6_ROOTS; ++i) {
    M1Status status = visit(r, i);
    if (status != M1_OK) return status;
  }
  return M1_OK;
}

/* Validate the whole observation before printing even a partial claim.
   Use a zeroed destination and compare values, never struct padding. */
M1Status check_readings(const Readings *r) {
  Readings actual = {0};
  M1Status status;
  size_t i, j;
  if (!r) return M1_MISMATCH;
  memcpy(actual.calls, r->calls, sizeof actual.calls);
  status = infer_windows(&actual);
  if (status != M1_OK) return status;
  for (i = 0; i < M6_ROOTS; ++i) {
    const Window *a = &actual.windows[i], *b = &r->windows[i];
    if (a->count != b->count || a->pending != b->pending || a->next != b->next)
      return M1_MISMATCH;
    for (j = 0; j < a->count; ++j)
      if (a->heights[j] != b->heights[j]) return M1_MISMATCH;
  }
  return M1_OK;
}

M1Status read_directions(const char *calls, const char *table, Readings *out) {
  char inputs[331], values[361], *points = inputs, *rows = values;
  size_t i;
  M1Status status;
  Readings r = {0};
  if (!calls || !table || !out) return M1_MISMATCH;
  if (strlen(calls) >= sizeof inputs || strlen(table) >= sizeof values) return M1_BUDGET;
  memcpy(inputs, calls, strlen(calls) + 1);
  memcpy(values, table, strlen(table) + 1);
  for (i = 0; i < M6_POINTS; ++i) {
    char *query = take(&points, '\n'), *row = take(&rows, '\n');
    char *label = take(&row, '\t');
    unsigned n, limit, bits;
    if (!query || !label || strcmp(query, label) || !point(query, &n, &limit) ||
        !number(row, &bits)) return M1_MISMATCH;
    r.calls[i].n = n;
    r.calls[i].limit = limit;
    r.calls[i].bits = bits;
  }
  if (!points || *points || !rows || *rows) return M1_MISMATCH;
  status = infer_windows(&r);
  if (status != M1_OK) return status;
  *out = r;
  return M1_OK;
}

M1Status report_windows(const Readings *r, Report *out) {
  size_t i, j;
  M1Status status = check_readings(r);
  if (status != M1_OK) return status;
  if (!out) return M1_MISMATCH;
  for (i = 0; i < M6_ROOTS; ++i) {
    const Window *w = &r->windows[i];
    if (w->count > M6_FUEL || w->pending > 1) return M1_MISMATCH;
    if (append_line(out, "%u,%u\t", (unsigned)r->calls[i].n,
                    (unsigned)r->calls[i].limit) != M5_OK) return M1_BUDGET;
    if (!w->count && append_line(out, "-") != M5_OK) return M1_BUDGET;
    for (j = 0; j < w->count; ++j)
      if (append_line(out, "%s%u", j ? "," : "", (unsigned)w->heights[j]) != M5_OK)
        return M1_BUDGET;
    if (w->pending) {
      if (append_line(out, "\t%u\n", (unsigned)w->next) != M5_OK) return M1_BUDGET;
    } else if (append_line(out, "\t-\n") != M5_OK) return M1_BUDGET;
  }
  return M1_OK;
}

M1Status requirement(const char *calls, const char *wanted, const char *windows, Readings *out) {
  static Report buf;
  Readings r;
  M1Status status;
  if (!windows || !out) return M1_MISMATCH;
  status = read_directions(calls, wanted, &r);
  if (status != M1_OK) return status;
  buf.size = 0;
  status = report_windows(&r, &buf);
  if (status != M1_OK) return status;
  if (strcmp(windows, buf.data)) return M1_MISMATCH;
  *out = r;
  return M1_OK;
}
