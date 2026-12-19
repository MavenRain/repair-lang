/* No filesystem, Git, reference labels or model. The release hashes
   identify the reviewed source and the complete blinded schedule. */
#include "m5/experiment.h"

#define SOURCE_PIN "0359d4ae351a793f25ab550531c676b75ec493af4077205a1d62079072df39b2"
#define RELEASE_PIN "0d695df89f79d5d6c30b0ecae31f3d6b132733f276cbc2fdcc96dfa325a76e9c"

static const char *const names[] = {"seed", "mined", "combined"};
static const char *const orders[] = {"cmpLt", "cmpLe", "cmpGt", "cmpGe", "cmpEq", "cmpNe"};

/* All edits cost one token. The canonical bytes are the fixed-width
   guard ordinal followed by the exact replacement token. */
static int earlier(const Choice *a, const Choice *b) {
  if (a->votes != b->votes) return a->votes > b->votes;
  if (a->edit.where != b->edit.where) return a->edit.where < b->edit.where;
  return strcmp(m3_token(a->edit.replacement), m3_token(b->edit.replacement)) < 0;
}

M5Status enumerate(Arm arm, const Rules *rules, const Readback *read, Choices *offers) {
  unsigned where, op;
  offers->count = 0;
  if ((unsigned)arm > COMBINED) return M5_BAD;
  for (where = 0; where < STATIONS; ++where) {
    if ((unsigned)read->site[where].op >= ORDERS) return M5_BAD;
    for (op = 0; op < ORDERS; ++op) {
      Choice item;
      unsigned j;
      if (op == (unsigned)read->site[where].op || (arm == MINED && !rules->support[op]))
        continue;
      if (offers->count == MAX_EDITS) return M5_LIMIT;
      item.votes = arm == SEED ? 0 : rules->support[op];
      item.edit.where = (Station)where;
      item.edit.replacement = (M3Op)op;
      j = offers->count++;
      while (j && earlier(&item, &offers->ranked[j - 1])) {
        offers->ranked[j] = offers->ranked[j - 1];
        --j;
      }
      offers->ranked[j] = item;
    }
  }
  return M5_OK;
}

static M5Status schedule(char *rows, Rules *rules, char **cases) {
  unsigned i;
  char *votes;
  if (!pinned(rows, RELEASE_PIN)) return M5_STALE;
  votes = take(&rows, '\n');
  if (!votes || strncmp(votes, "votes ", 6)) return M5_BAD;
  votes += 6;
  for (i = 0; i < ORDERS; ++i)
    if (!number(take(&votes, ' '), &rules->support[i]) || rules->support[i] > 96)
      return M5_BAD;
  if (votes) return M5_BAD;
  for (i = 0; i < 6; ++i) if (!take(&rows, '\n')) return M5_BAD;
  *cases = rows;
  return rows ? M5_OK : M5_BAD;
}

static M5Status matrix(char *rows, const Choices *offers, Report *out) {
  unsigned n = 0, runs = 0;
  while (rows && *rows) {
    char *line = take(&rows, '\n'), *f[9];
    unsigned i, arm, spec;
    for (i = 0; i < 9; ++i) if (!(f[i] = take(&line, ' '))) return M5_BAD;
    if (line || strcmp(f[0], "case")) return M5_BAD;
    for (spec = 0; spec < 2; ++spec) for (arm = 0; arm < 3; ++arm) {
      int go = spec && !strcmp(f[8], "range");
      const char *why = go ? "run" : !spec ? f[5] : "no-review";
      M5Status rc;
      if (go) ++runs;
      rc = append_line(out, "%s\t%s\t%s\t%s\t%s\t%s\t%s\t%u\t%u\t%u\n", f[1],
        spec ? "reviewed" : "literal", names[arm], f[2], f[6], f[7], why, MAX_EDITS,
        go ? 1u : 0u, go ? offers[arm].count : 0u);
      if (rc != M5_OK) return rc;
    }
    ++n;
  }
  return n == M5_TARGETS && runs == 3 ? M5_OK : M5_BAD;
}

static M5Status queue(const Choices *offers, Report *out) {
  unsigned i, j;
  for (i = 0; i < 3; ++i) for (j = 0; j <= offers[i].count; ++j) {
    M5Status rc = append_line(out, "%s-%02u\n", names[i], j);
    if (rc != M5_OK) return rc;
  }
  return M5_OK;
}

static int choose(const Choices *offers, const char *key, Arm *arm, unsigned *rank) {
  unsigned i, j;
  for (i = 0; i < 3; ++i) for (j = 0; j <= offers[i].count; ++j) {
    char name[32];
    int n = snprintf(name, sizeof name, "%s-%02u", names[i], j);
    if (n < 0 || (size_t)n >= sizeof name) return 0;
    if (!strcmp(key, name)) {
      *arm = (Arm)i;
      *rank = j;
      return 1;
    }
  }
  return 0;
}

static M5Status vocabulary(Report *out, const Rules *rules, int full, int edits) {
  unsigned i, n = 0;
  M5Status rc;
  for (i = 0; i < ORDERS; ++i) if ((full || rules->support[i]) && (!edits || i != M3_LT)) {
    rc = append_line(out, "(cons %s ", orders[i]);
    if (rc != M5_OK) return rc;
    ++n;
  }
  rc = append_line(out, "nil");
  for (i = 0; i < n && rc == M5_OK; ++i) rc = append_line(out, ")");
  return rc;
}

/* The guest rechecks membership and interprets the reparsed tokens.
   No expected comparison results are supplied by the C adapter. */
static M5Status terms(const Rules *rules, Arm arm, const Readback *actual, Report *out) {
  M5Status rc = append_line(out, "def learnedOrders : Vocabulary := ");
  if (rc == M5_OK) rc = vocabulary(out, rules, 0, 0);
  if (rc == M5_OK) rc = append_line(out,
    "\nlaw def armVocabulary : Path Vocabulary (editsAt %sArm learnedOrders cmpLt) ",
    names[arm]);
  if (rc == M5_OK) rc = vocabulary(out, rules, arm != MINED, 1);
  if (rc == M5_OK) rc = append_line(out,
    " := refl\ndef measuredGuards : Walk := pair %s %s\n",
    orders[actual->site[0].op], orders[actual->site[1].op]);
  if (rc == M5_OK) {
    unsigned i;
    for (i = 0; i < STATIONS; ++i) if (actual->site[i].op != M3_LT) {
      rc = append_line(out, "law def admitted%u : Path Flag (includesOrder "
        "(editsAt %sArm learnedOrders cmpLt) %s) flagYes := refl\n",
        i, names[arm], orders[actual->site[i].op]);
      if (rc != M5_OK) return rc;
    }
  }
  return rc;
}

/* Three lines of context on each side. Refuse an unterminated source
   or a token outside one line. The independent pass applies this diff. */
M5Status patch_for(M1Bytes src, const Readback *base, Proposal p, Report *out) {
  M1Span token;
  size_t at, row = 1, first, last, line, start = 0, len;
  const char *s = (const char *)src.data;
  M5Status rc;
  if (!src.data || !src.len || src.len > M3_BLOB || s[src.len - 1] != '\n' ||
      (unsigned)p.where >= STATIONS || (unsigned)p.replacement >= ORDERS ||
      memchr(s, 0, src.len)) return M5_BAD;
  token = base->site[p.where].token;
  if (token.start >= token.end || token.end > src.len) return M5_BAD;
  for (at = 0; at < token.start; ++at) if (s[at] == '\n') ++row;
  first = row > 3 ? row - 3 : 1;
  last = row;
  for (at = token.start; at < src.len && last < row + 3; ++at)
    if (s[at] == '\n' && at + 1 < src.len) ++last;
  len = last - first + 1;
  rc = append_line(out, "diff --git a/%s b/%s\n--- a/%s\n+++ b/%s\n"
    "@@ -%zu,%zu +%zu,%zu @@\n", WALK_FILE, WALK_FILE, WALK_FILE, WALK_FILE,
    first, len, first, len);
  for (line = 1; rc == M5_OK && line <= last; ++line) {
    size_t end = start;
    if (start >= src.len) return M5_BAD;
    while (end < src.len && s[end] != '\n') ++end;
    if (line == row) {
      if (token.start < start || token.end > end) return M5_BAD;
      rc = append_line(out, "-%.*s\n+%.*s%s%.*s\n", (int)(end - start), s + start,
        (int)(token.start - start), s + start, m3_token(p.replacement),
        (int)(end - token.end), s + token.end);
    } else if (line >= first) rc = append_line(out, " %.*s\n", (int)(end - start), s + start);
    start = end + 1;
  }
  return rc;
}

static M5Status plan(const char *key, const Readback *base, const Choice *edit,
                     const Readback *actual, Report *out) {
  M5Status rc = append_line(out, "trial %s\nschedule %s\n", key, RELEASE_PIN);
  if (rc == M5_OK) rc = describe(base, out);
  if (rc != M5_OK) return rc;
  if (edit) {
    const Proposal *p = &edit->edit;
    const GuardAt *guard = &base->site[p->where];
    rc = append_line(out, "replace %zu %zu %s %s\nrule u64/distinct/keep/%s/%s "
      "cost 1 support %u\nbindings number end_number station %u\n",
      guard->token.start, guard->token.end, m3_token(guard->op), m3_token(p->replacement),
      m3_token(guard->op), m3_token(p->replacement), edit->votes, (unsigned)p->where);
  } else rc = append_line(out, "unchanged cost 0\n");
  if (rc == M5_OK)
    rc = append_line(out, "result %s\nreadback %s %s\nobligation positiveEndpoint\n"
      "pending full-walk full-crate\n", actual->file.tag, m3_token(actual->site[0].op),
      m3_token(actual->site[1].op));
  return rc;
}

M5Status experiment(const char *action, const char *key, char **input, Report *out) {
  Rules rules;
  Readback base;
  Choices offers[3];
  char *cases;
  unsigned i, rank;
  Arm arm;
  const Choice *selected;
  const Readback *actual;
  Application applied;
  M1Bytes src = {(const unsigned char *)input[1], strlen(input[1])};
  M5Status rc = schedule(input[0], &rules, &cases);
  if (rc != M5_OK) return rc;
  if (!pinned(input[1], SOURCE_PIN)) return M5_STALE;
  rc = discover(src, &base);
  if (rc != M5_OK) return rc;
  if (base.site[0].op != M3_LT || base.site[1].op != M3_LT) return M5_STALE;
  for (i = 0; i < 3; ++i) {
    rc = enumerate((Arm)i, &rules, &base, &offers[i]);
    if (rc != M5_OK) return rc;
  }
  if (!key) {
    if (!strcmp(action, "matrix")) return matrix(cases, offers, out);
    if (!strcmp(action, "queue")) return queue(offers, out);
    return M5_BAD;
  }
  if (!choose(offers, key, &arm, &rank)) return M5_BAD;
  selected = rank ? &offers[arm].ranked[rank - 1] : NULL;
  actual = &base;
  if (selected) {
    rc = rewrite(src, &base, selected->edit, &applied);
    if (rc != M5_OK) return rc;
    actual = &applied.read;
  }
  if (!strcmp(action, "apply"))
    return append_line(out, "%s", selected ? (const char *)applied.data : input[1]);
  if (!strcmp(action, "diff"))
    return selected ? patch_for(src, &base, selected->edit, out) : M5_OK;
  if (!strcmp(action, "plan")) return plan(key, &base, selected, actual, out);
  if (!strcmp(action, "read")) {
    Readback observed;
    M1Bytes bytes = {(const unsigned char *)input[2], strlen(input[2])};
    if (bytes.len != (selected ? applied.size : src.len) ||
        memcmp(bytes.data, selected ? applied.data : src.data, bytes.len)) return M5_STALE;
    rc = discover(bytes, &observed);
    if (rc != M5_OK) return rc;
    return terms(&rules, arm, &observed, out);
  }
  return M5_BAD;
}
