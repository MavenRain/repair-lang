/* Issues are data. No Rust, prose or model token is spliced into a law. */
#include "m4/internal.h"

typedef enum { BLANK, QUOTE, CLAIM, ASK, FEATURE, UNKNOWN } LineKind;
typedef struct { LineKind kind; Duty duty; M1Bytes raw; char name[M1_IDENT_CAP]; } Line;
typedef enum { PENDING, ADMIT, DECLINE } Choice;
typedef struct { Duty duty; Choice choice; } Offer;
typedef struct {
  Line lines[M4_LINES];
  Offer offers[M4_PROPOSALS];
  unsigned count, n, open;
  StoreHash model;
  Program program;
} Issue;

static int bounded(M1Bytes *s, Input *x) {
  return m4_take(s, "bounded(") && m4_number(s, &x->n) && m4_take(s, ", ") &&
         m4_number(s, &x->limit) && m4_take(s, ")");
}

static int ident(M1Bytes s, char *name) {
  size_t i;
  if (!s.len || s.len >= M1_IDENT_CAP) return 0;
  for (i = 0; i < s.len; ++i) {
    unsigned c = s.data[i];
    if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
        !(i && c >= '0' && c <= '9')) return 0;
  }
  memcpy(name, s.data, s.len);
  name[s.len] = 0;
  return 1;
}

static LineKind parse(Line *line) {
  M1Bytes s = line->raw;
  Duty *d = &line->duty;
  if (m4_take(&s, "Feature: top-level function "))
    return ident(s, line->name) ? FEATURE : UNKNOWN;
  if (m4_take(&s, "Question: "))
    return bounded(&s, &d->input) && m4_take(&s, " = ?") && !s.len ? ASK : UNKNOWN;
  if (m4_take(&s, "Example: ")) d->kind = EXAMPLE;
  else if (m4_take(&s, "Test: assert_eq!(")) d->kind = TEST_CASE;
  else if (m4_take(&s, "Preserve: ")) d->kind = PRESERVE;
  else if (m4_take(&s, "Invariant: ")) d->kind = LIMIT;
  else return UNKNOWN;
  if (!bounded(&s, &d->input)) return UNKNOWN;
  if (d->kind == EXAMPLE) {
    if (!m4_take(&s, " = ") || !m4_number(&s, &d->word)) return UNKNOWN;
  } else if (d->kind == TEST_CASE) {
    if (!m4_take(&s, ", ") || !m4_number(&s, &d->word) || !m4_take(&s, ");"))
      return UNKNOWN;
  } else if (d->kind == LIMIT && !m4_take(&s, " <= limit")) {
    if (!m4_take(&s, " does not panic")) return UNKNOWN;
    d->kind = NO_PANIC;
  }
  return s.len ? UNKNOWN : CLAIM;
}

typedef struct { unsigned byte, width, paragraph; } Quoting;
static int prefix(M1Bytes s, const char *tag) { return m4_take(&s, tag); }

static LineKind classify(Line *line, Quoting *q) {
  M1Bytes t = line->raw;
  unsigned indent = 0, width = 0, c;
  while (m4_take(&t, " ")) ++indent;
  c = t.len ? t.data[0] : 0;
  if (c == '~' || c == 96)
    while (width < t.len && t.data[width] == c) ++width;
  if (q->width) {
    size_t end = width;
    while (end < t.len && (t.data[end] == ' ' || t.data[end] == '\t')) ++end;
    if (c == q->byte && width >= q->width && end == t.len && indent < 4)
      q->width = 0;
    return QUOTE;
  }
  if (!t.len) {
    q->paragraph = 0;
    return BLANK;
  }
  if (width >= 3 && indent < 4) {
    q->width = width;
    q->byte = c;
    q->paragraph = 0;
    return QUOTE;
  }
  if (q->paragraph || prefix(t, "diff --git ") || prefix(t, "--- a/")) {
    q->paragraph = 1;
    return QUOTE;
  }
  if (indent >= 4 || c == '>' || c == '\t' || c == 96) return QUOTE;
  if (m4_take(&t, "Solution:") || m4_take(&t, "Proposed code:")) {
    while (m4_take(&t, " ") || m4_take(&t, "\t")) { }
    q->paragraph = t.len == 0;
    return QUOTE;
  }
  return parse(line);
}

static M4Status split(M1Bytes issue, Issue *x) {
  size_t i = 0;
  Quoting q = {0};
  if (issue.len > M4_ISSUE) return M4_BUDGET;
  while (i < issue.len) {
    size_t start = i;
    Line *l;
    if (x->count == M4_LINES) return M4_BUDGET;
    while (i < issue.len && issue.data[i] != '\n') {
      unsigned c = issue.data[i++];
      if ((c < 32 && c != '\t') || c > 126) return M4_UNSUPPORTED;
    }
    l = &x->lines[x->count];
    l->raw.data = issue.data + start;
    l->raw.len = i - start;
    l->duty.cite.line = x->count++;
    l->duty.cite.start = (unsigned)start;
    l->duty.cite.end = (unsigned)i;
    l->kind = classify(l, &q);
    if (i < issue.len) ++i;
  }
  if (q.width) x->open = 1;
  return M4_OK;
}

/* Export only canonical holes. Model input never needs a solution or
   rejected proposal, even if one was present in the issue. */
M4Status m4_questions(M1Bytes raw, M2Buffer *out) {
  Issue x;
  unsigned i;
  memset(&x, 0, sizeof x);
  TRY(split(raw, &x));
  if (x.open) return M4_OPEN;
  for (i = 0; i < x.count; ++i) {
    const Line *l = &x.lines[i];
    if (l->kind == ASK)
      WRITE(out, "%u bounded(%u, %u) = ?\n", i, l->duty.input.n, l->duty.input.limit);
  }
  return M4_OK;
}

static M4Status propose(Issue *x, M1Bytes p, M1Bytes choices, int deciding) {
  if (p.len) {
    if (!m4_take(&p, "model ") || p.len <= HASH_CHARS) return M4_INVALID;
    memcpy(x->model.tag, p.data, HASH_CHARS);
    x->model.tag[HASH_CHARS] = 0;
    if (!valid_hash(x->model.tag) || !m4_take(&p, x->model.tag) ||
        !m4_take(&p, "\n") || !p.len) return M4_INVALID;
  }
  while (p.len) {
    Offer *a;
    uint32_t at, id;
    if (x->n == M4_PROPOSALS) return M4_BUDGET;
    a = &x->offers[x->n];
    if (!m4_number(&p, &at) || at >= x->count || x->lines[at].kind != ASK ||
        !m4_take(&p, " ") || !bounded(&p, &a->duty.input) ||
        !m4_same(x->lines[at].duty.input, a->duty.input) ||
        !m4_take(&p, " = ") || !m4_number(&p, &a->duty.word) ||
        !m4_take(&p, "\n")) return M4_INVALID;
    a->duty.cite = x->lines[at].duty.cite;
    a->duty.kind = PROPOSAL;
    a->duty.offer = x->n;
    if (deciding) {
      if (m4_take(&choices, "accept ")) a->choice = ADMIT;
      else if (m4_take(&choices, "reject ")) a->choice = DECLINE;
      else return M4_INVALID;
      if (!m4_number(&choices, &id) || id != x->n || !m4_take(&choices, "\n"))
        return M4_INVALID;
    }
    ++x->n;
  }
  return choices.len ? M4_INVALID : M4_OK;
}

static M4Status source(M1Bytes src, M2Index *ix, char *data) {
  M2Buffer b = {data, 0, M1_SOURCE_CAP + 32};
  M1Bytes packet;
  M2Status status;
  if (!src.len) return M4_INVALID;
  if (src.len > M1_SOURCE_CAP) return M4_BUDGET;
  WRITE(&b, "10:counter.rs%zu:", src.len);
  memcpy(data + b.len, src.data, src.len);
  packet.data = (const unsigned char *)data;
  packet.len = b.len + src.len;
  status = m2_sources(ix, packet);
  if (status == M2_OK) return M4_OK;
  if (status == M2_LIMIT) return M4_BUDGET;
  return status == M2_TOOL ? M4_TOOL : M4_UNSUPPORTED;
}

static int present(const M2Index *ix, const char *name) {
  unsigned i;
  for (i = 0; i < ix->defs; ++i)
    if (!strcmp(ix->def[i].symbol, name)) return 1;
  return 0;
}

static M4Status suggestions(const Issue *x, M2Buffer *out) {
  unsigned i;
  if (x->n) WRITE(out, "model %s\n", x->model.tag);
  for (i = 0; i < x->n; ++i) {
    const Offer *a = &x->offers[i];
    const Duty *d = &a->duty;
    WRITE(out, "suggestion %u line %u bounded %u,%u returns %u %s\n",
          i, d->cite.line, d->input.n, d->input.limit, d->word,
          a->choice == ADMIT ? "accepted" : a->choice == DECLINE ? "rejected" : "pending");
  }
  return M4_OK;
}

static M4Status add(Program *p, Duty d, M2Buffer *out) {
  if (p->len == M4_DUTIES) return M4_BUDGET;
  WRITE(out, "duty %u %s line %u bytes %u..%u", p->len, m4_name(d.kind),
        d.cite.line, d.cite.start, d.cite.end);
  if (d.kind == PROPOSAL) WRITE(out, " suggestion %u", d.offer);
  WRITE(out, " singleton bounded %u,%u ", d.input.n, d.input.limit);
  if (m4_exact(d.kind)) WRITE(out, "returns %u", d.word);
  else if (d.kind == PRESERVE) WRITE(out, "returns old word");
  else if (d.kind == LIMIT) WRITE(out, "returns at most %u", d.input.limit);
  else WRITE(out, "returns without panic");
  WRITE(out, " under strict via LLBC and Path\n");
  p->item[p->len++] = d;
  return M4_OK;
}

static M4Status describe(Issue *x, const M2Index *ix, M2Buffer *out) {
  unsigned i, j;
  if (x->open) WRITE(out, "open unterminated fence\n");
  for (i = 0; i < x->count; ++i) {
    const Line *l = &x->lines[i];
    const Duty *d = &l->duty;
    switch (l->kind) {
      case BLANK: break;
      case QUOTE:
        WRITE(out, "quoted line %u bytes %u..%u\n", i, d->cite.start, d->cite.end);
        break;
      case CLAIM: TRY(add(&x->program, *d, out)); break;
      case ASK: {
        unsigned before = x->program.len;
        for (j = 0; j < x->n; ++j)
          if (x->offers[j].duty.cite.line == i && x->offers[j].choice == ADMIT)
            TRY(add(&x->program, x->offers[j].duty, out));
        if (before == x->program.len) {
          WRITE(out, "open underspecified line %u bounded %u,%u\n",
                i, d->input.n, d->input.limit);
          x->open = 1;
        }
        break;
      }
      case FEATURE:
        WRITE(out, "open feature line %u bytes %u..%u top-level %s %s\n", i,
              d->cite.start, d->cite.end, present(ix, l->name) ? "present" : "missing-capability",
              l->name);
        x->open = 1;
        break;
      case UNKNOWN:
        WRITE(out, "open unsupported line %u bytes %u..%u\n", i, d->cite.start, d->cite.end);
        x->open = 1;
        break;
    }
  }
  if (x->program.len && !present(ix, "bounded")) {
    WRITE(out, "open missing-capability bounded\n");
    x->open = 1;
  }
  if (!x->program.len) {
    WRITE(out, "open vacuous\n");
    x->open = 1;
  }
  TRY(m4_conflicts(&x->program, NULL, &x->open, out));
  WRITE(out, "%s\n", x->open ? "unresolved" : "ready");
  return M4_OK;
}

static M4Status render(const Program *p, M2Buffer *out) {
  unsigned i;
  for (i = 0; i < p->len; ++i) {
    const Duty *d = &p->item[i];
    WRITE(out, "%s %u %u %u %u %u", m4_name(d->kind), d->cite.line, d->cite.start,
          d->cite.end, d->input.n, d->input.limit);
    if (m4_exact(d->kind)) WRITE(out, " %u", d->word);
    if (d->kind == PROPOSAL) WRITE(out, " %u", d->offer);
    WRITE(out, "\n");
  }
  return M4_OK;
}

M4Status m4_compile(const char *verb, M1Bytes *f, M2Buffer *out) {
  Issue x;
  M2Index ix;
  StoreHash id[4];
  unsigned i;
  char backing[M1_SOURCE_CAP + 32], review[M4_OUTPUT];
  M2Buffer b = {review, 0, sizeof review};
  M1Bytes empty = {(const unsigned char *)"", 0};
  int deciding = !strcmp(verb, "review") || !strcmp(verb, "program");
  memset(&x, 0, sizeof x);
  TRY(split(f[1], &x));
  TRY(propose(&x, f[2], deciding ? f[3] : empty, deciding));
  if (!strcmp(verb, "quotes")) {
    for (i = 0; i < x.count; ++i) {
      const Line *l = &x.lines[i];
      if (l->kind == QUOTE)
        WRITE(out, "%u %u..%u %.*s\n", i, l->duty.cite.start, l->duty.cite.end,
              (int)l->raw.len, (const char *)l->raw.data);
    }
    return M4_OK;
  }
  if (!strcmp(verb, "proposals")) return suggestions(&x, out);
  TRY(source(f[0], &ix, backing));
  for (i = 0; i < 4; ++i)
    if (!m2_digest(i == 3 && !deciding ? empty : f[i], &id[i])) return M4_TOOL;
  WRITE(&b, "m4 %s v1\ncounter.rs %s\nissue %s\nproposals %s\ndecisions %s\n",
        deciding ? "review" : "draft", id[0].tag, id[1].tag, id[2].tag, id[3].tag);
  WRITE(&b, "strict u32 pairs and checked overflow, no extra assumptions\n");
  TRY(suggestions(&x, &b));
  TRY(describe(&x, &ix, &b));
  if (strcmp(verb, "program")) {
    WRITE(out, "%s", review);
    return M4_OK;
  }
  if (f[4].len != b.len || memcmp(f[4].data, b.data, b.len)) return M4_STALE;
  return x.open ? M4_OPEN : render(&x.program, out);
}
