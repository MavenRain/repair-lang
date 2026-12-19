/* One observation per distinct input, in order of first use. The last
   three probes can distinguish ties. They never vote on a duty. */
#include "m4/internal.h"

static int next(M1Bytes *s, uint32_t *n) {
  return m4_take(s, " ") && m4_number(s, n);
}

static M4Status point(Table *t, Input x) {
  unsigned i;
  for (i = 0; i < t->len; ++i)
    if (m4_same(t->input[i], x)) return M4_OK;
  if (t->len == M4_POINTS) return M4_BUDGET;
  t->input[t->len++] = x;
  return M4_OK;
}

static int ordered(const Duty *a, const Duty *b) {
  if (b->cite.line == a->cite.line)
    return a->kind == PROPOSAL && b->kind == PROPOSAL &&
           a->cite.start == b->cite.start && a->cite.end == b->cite.end &&
           a->offer < b->offer && m4_same(a->input, b->input);
  return a->cite.line < b->cite.line && a->cite.end < b->cite.start;
}

M4Status m4_load(M1Bytes s, Program *p, Table *t) {
  static const Kind kinds[] = {EXAMPLE, TEST_CASE, PRESERVE, LIMIT, NO_PANIC, PROPOSAL};
  static const Input probes[] = {{0, 2}, {2, 1}, {1, 1}};
  unsigned offers = 0;
  size_t i;
  memset(p, 0, sizeof *p);
  memset(t, 0, sizeof *t);
  if (!s.len) return M4_OPEN;
  while (s.len) {
    Duty *d;
    if (p->len == M4_DUTIES) return M4_BUDGET;
    d = &p->item[p->len];
    for (i = 0; i < sizeof kinds / sizeof kinds[0]; ++i)
      if (m4_take(&s, m4_name(kinds[i]))) break;
    if (i == sizeof kinds / sizeof kinds[0]) return M4_INVALID;
    d->kind = kinds[i];
    if (!next(&s, &d->cite.line) || !next(&s, &d->cite.start) ||
        !next(&s, &d->cite.end) || !next(&s, &d->input.n) ||
        !next(&s, &d->input.limit) || (m4_exact(d->kind) && !next(&s, &d->word)) ||
        d->cite.line >= M4_LINES || d->cite.start >= d->cite.end ||
        d->cite.end > M4_ISSUE || d->cite.start < d->cite.line) return M4_INVALID;
    if (d->kind == PROPOSAL) {
      if (!next(&s, &d->offer) || d->offer >= M4_PROPOSALS ||
          (offers & (1u << d->offer))) return M4_INVALID;
      offers |= 1u << d->offer;
    }
    if (!m4_take(&s, "\n") || (p->len && !ordered(d - 1, d))) return M4_INVALID;
    TRY(point(t, d->input));
    ++p->len;
  }
  for (i = 0; i < sizeof probes / sizeof probes[0]; ++i) TRY(point(t, probes[i]));
  return M4_OK;
}

M4Status m4_read(M1Bytes s, Table *t) {
  unsigned i;
  for (i = 0; i < t->len; ++i) {
    Input x;
    Reading *r = &t->value[i];
    if (!m4_number(&s, &x.n) || !m4_take(&s, ",") || !m4_number(&s, &x.limit) ||
        !m4_take(&s, "\t") || !m4_same(x, t->input[i])) return M4_STALE;
    if (m4_take(&s, "panic")) r->outcome = PANICKED;
    else {
      if (!m4_number(&s, &r->word)) return M4_UNSUPPORTED;
      r->outcome = RETURNED;
    }
    if (!m4_take(&s, "\n")) return M4_STALE;
  }
  return s.len ? M4_STALE : M4_OK;
}

const Reading *m4_at(const Table *t, Input x) {
  unsigned i;
  if (!t) return NULL;
  for (i = 0; i < t->len; ++i)
    if (m4_same(t->input[i], x)) return &t->value[i];
  return NULL;
}

static int expected(const Duty *d, const Table *old, uint32_t *word) {
  if (d->kind == PRESERVE) {
    const Reading *r = m4_at(old, d->input);
    if (!r || r->outcome != RETURNED) return 0;
    *word = r->word;
    return 1;
  }
  *word = d->word;
  return m4_exact(d->kind);
}

int m4_met(const Duty *d, const Table *old, const Table *actual) {
  uint32_t word;
  const Reading *r = m4_at(actual, d->input);
  if (!r || r->outcome != RETURNED) return 0;
  if (d->kind == NO_PANIC) return 1;
  if (d->kind == LIMIT) return r->word <= d->input.limit;
  return expected(d, old, &word) && r->word == word;
}

M4Status m4_conflicts(const Program *p, const Table *old, unsigned *open, M2Buffer *out) {
  unsigned i, j;
  for (i = 0; i < p->len; ++i) {
    const Duty *a = &p->item[i];
    uint32_t u;
    if (!expected(a, old, &u)) {
      if (a->kind == PRESERVE && old) {
        WRITE(out, "open unsupported preservation at %u,%u line %u\n",
              a->input.n, a->input.limit, a->cite.line);
        *open = 1;
      }
      continue;
    }
    for (j = 0; j < p->len; ++j) {
      const Duty *b = &p->item[j];
      uint32_t v;
      if (!m4_same(a->input, b->input)) continue;
      if ((j > i && expected(b, old, &v) && u != v) ||
          (b->kind == LIMIT && u > a->input.limit)) {
        WRITE(out, "open conflict at %u,%u lines %u and %u\n",
              a->input.n, a->input.limit, a->cite.line, b->cite.line);
        *open = 1;
      }
    }
  }
  return M4_OK;
}

static M4Status show(M2Buffer *out, const Reading *r) {
  if (!r) return M4_STALE;
  if (r->outcome == PANICKED) WRITE(out, "panic");
  else WRITE(out, "%u", r->word);
  return M4_OK;
}

static M4Status compare(const Table *a, const Table *b, M2Buffer *out) {
  unsigned i;
  for (i = 0; i < a->len; ++i) {
    const Reading *r = &a->value[i], *s = &b->value[i];
    if (r->outcome != s->outcome || (r->outcome == RETURNED && r->word != s->word)) {
      WRITE(out, "open underspecified at %u,%u left ", a->input[i].n, a->input[i].limit);
      TRY(show(out, r));
      WRITE(out, " right ");
      TRY(show(out, s));
      WRITE(out, "\n");
      return M4_OK;
    }
  }
  WRITE(out, "open indistinguishable on these inputs\n");
  return M4_OK;
}

static M4Status results(const Program *p, const Table *old, const Table *t,
                        int base, M2Buffer *out) {
  unsigned i, misses = 0, open = 0;
  TRY(m4_conflicts(p, old, &open, out));
  if (open) return M4_OK;
  for (i = 0; i < p->len; ++i) misses += !m4_met(&p->item[i], old, t);
  if (base) WRITE(out, "%s\n", misses ? "regression" : "open no-regression");
  else WRITE(out, "%s\n", misses ? "counterexample" : "checked-observation");
  for (i = 0; i < p->len; ++i) {
    const Duty *d = &p->item[i];
    uint32_t word;
    WRITE(out, "duty %u line %u %s %u,%u observed ", i, d->cite.line,
          m4_name(d->kind), d->input.n, d->input.limit);
    TRY(show(out, m4_at(t, d->input)));
    if (expected(d, old, &word)) WRITE(out, " required %u", word);
    else if (d->kind == LIMIT) WRITE(out, " required at most %u", d->input.limit);
    else WRITE(out, " required return");
    WRITE(out, " %s\n", m4_met(d, old, t) ? "met-here" : "open");
  }
  return M4_OK;
}

M4Status m4_measure(const char *verb, M1Bytes *f, M2Buffer *out) {
  Program p;
  Table old, actual;
  unsigned i;
  TRY(m4_load(f[0], &p, &old));
  if (!strcmp(verb, "calls")) {
    for (i = 0; i < old.len; ++i)
      WRITE(out, "%u,%u\n", old.input[i].n, old.input[i].limit);
    return M4_OK;
  }
  actual = old;
  TRY(m4_read(f[1], &old));
  if (!strcmp(verb, "baseline")) return results(&p, &old, &old, 1, out);
  TRY(m4_read(f[2], &actual));
  if (!strcmp(verb, "distinguish")) return compare(&old, &actual, out);
  return results(&p, &old, &actual, 0, out);
}
