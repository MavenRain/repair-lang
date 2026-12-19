/* Render a closed guest using only fixed tags, bounded naturals and
   decimal octets from verified digests and parsed site components. */
#include "m4/internal.h"

typedef struct {
  M1Site site;
  StoreHash profile, program, table, receipt;
} Binding;

static int digest(M1Bytes s, StoreHash *out) {
  if (s.len != HASH_CHARS) return 0;
  memcpy(out->tag, s.data, s.len);
  out->tag[s.len] = 0;
  return valid_hash(out->tag);
}

static M4Status bind_reading(Binding *b, M1Bytes program, M1Bytes table, M1Bytes src,
                             M1Bytes profile, M1Bytes receipt) {
  M1Bytes rest = receipt;
  StoreHash trace;
  M1Status status;
  if (!digest(profile, &b->profile)) return M4_INVALID;
  if (!m2_digest(program, &b->program) || !m2_digest(table, &b->table) ||
      !m2_digest(receipt, &b->receipt)) return M4_TOOL;
  status = m1_discover(src, "counter.rs", "bounded", &b->site);
  if (status == M1_BUDGET) return M4_BUDGET;
  if (status == M1_TOOL) return M4_TOOL;
  if (status != M1_OK) return M4_UNSUPPORTED;
  if (!m4_take(&rest, "source ") || !m4_take(&rest, b->site.source.tag) ||
      !m4_take(&rest, "\nprofile ") || !m4_take(&rest, b->profile.tag) ||
      !m4_take(&rest, "\nprogram ") || !m4_take(&rest, b->program.tag) ||
      !m4_take(&rest, "\nreadings ") || !m4_take(&rest, b->table.tag) ||
      !m4_take(&rest, "\nbindings ") || rest.len != HASH_CHARS + 1 ||
      rest.data[HASH_CHARS] != '\n') return M4_STALE;
  --rest.len;
  return digest(rest, &trace) ? M4_OK : M4_STALE;
}

static unsigned nibble(char c) {
  return (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
}

static M4Status close_list(M2Buffer *out, size_t count) {
  size_t i;
  WRITE(out, "nil");
  for (i = 0; i < count; ++i) WRITE(out, ")");
  return M4_OK;
}

static M4Status key(M2Buffer *out, const char *name, const StoreHash *hash) {
  size_t i;
  if (!valid_hash(hash->tag)) return M4_INVALID;
  WRITE(out, "def %s : Digest32 := pack (bytes ", name);
  for (i = 7; i < HASH_CHARS; i += 2)
    WRITE(out, "(cons %u ", nibble(hash->tag[i]) * 16u + nibble(hash->tag[i+1]));
  TRY(close_list(out, 32));
  WRITE(out, ") refl\n");
  return M4_OK;
}

static M4Status leaf(M2Buffer *out, const char *s) {
  size_t i, n = strlen(s);
  WRITE(out, "(leaf rust (bytes ");
  for (i = 0; i < n; ++i) WRITE(out, "(cons %u ", (unsigned)(unsigned char)s[i]);
  TRY(close_list(out, n));
  WRITE(out, "))");
  return M4_OK;
}

static M4Status operand(M2Buffer *out, const M1Operand *arg) {
  WRITE(out, "(fork rust ");
  TRY(leaf(out, arg->name));
  WRITE(out, " ");
  TRY(leaf(out, arg->ty));
  WRITE(out, ")");
  return M4_OK;
}

/* Same syntax and revision as material() in the M1 policy adapter. */
static M4Status subject(M2Buffer *out, const Binding *b, int base) {
  const char *prefix = base ? "base" : "candidate";
  TRY(key(out, base ? "baseSource" : "candidateSource", &b->site.source));
  TRY(key(out, base ? "oldRecord" : "candidateRecord", &b->receipt));
  WRITE(out, "def %s : Program rust := programAt rust "
        "(revisionAt rust (witness %sSource) (witness %s))\n  (fork rust ",
        base ? "issueBase" : "issueCandidate", prefix,
        base ? "issueProfile" : "suppliedProfile");
  TRY(leaf(out, b->site.op));
  WRITE(out, "\n    (fork rust ");
  TRY(operand(out, &b->site.left));
  WRITE(out, "\n      ");
  TRY(operand(out, &b->site.right));
  WRITE(out, "))\n");
  return M4_OK;
}

static M4Status observation(M2Buffer *out, const Table *t, int base) {
  unsigned i;
  const char *program = base ? "issueBase" : "issueCandidate";
  WRITE(out, "def %s : Observation %s issueSpec :=\n"
        "  pack (pair %s issueSpec) (pair refl (pair %s\n    ",
        base ? "oldRead" : "actualRead", program, program,
        base ? "oldRecord" : "candidateRecord");
  for (i = 0; i < t->len; ++i) {
    WRITE(out, "(cons (pair (pair %u %u) ", t->input[i].n, t->input[i].limit);
    if (t->value[i].outcome == PANICKED) WRITE(out, "none");
    else WRITE(out, "(some %u)", t->value[i].word);
    WRITE(out, ") ");
  }
  TRY(close_list(out, t->len));
  WRITE(out, "))\n");
  return M4_OK;
}

static M4Status claim(M2Buffer *out, const Duty *d) {
  WRITE(out, "(pair issueCheck (pair (pair (pair %u (pair %u %u)) ",
        d->cite.line, d->cite.start, d->cite.end);
  if (d->kind == PROPOSAL) WRITE(out, "(some %u)", d->offer);
  else WRITE(out, "none");
  WRITE(out, ") (pair (pair %u %u) ", d->input.n, d->input.limit);
  switch (d->kind) {
    case EXAMPLE:
    case TEST_CASE:
    case PROPOSAL: WRITE(out, "(returnsWord %u)", d->word); break;
    case PRESERVE: WRITE(out, "preserveReturn"); break;
    case LIMIT: WRITE(out, "withinLimit"); break;
    case NO_PANIC: WRITE(out, "noPanic"); break;
  }
  WRITE(out, ")))");
  return M4_OK;
}

static M4Status freeze(M2Buffer *out, const Program *p, const Table *old, M1Bytes *f) {
  StoreHash law, harness;
  Binding b;
  unsigned i;
  if (!digest(f[4], &law) || !digest(f[5], &harness)) return M4_INVALID;
  TRY(bind_reading(&b, f[0], f[1], f[2], f[3], f[6]));
  TRY(key(out, "issueProfile", &b.profile));
  TRY(key(out, "contractId", &b.program));
  TRY(key(out, "oldId", &b.table));
  TRY(key(out, "issueLaw", &law));
  TRY(key(out, "issueHarness", &harness));
  TRY(subject(out, &b, 1));
  WRITE(out,
    "def issueSpec : Specification rust :=\n"
    "  frozenSpec rust (witness issueLaw) (witness issueProfile)\n"
    "def issueCheck : Obligation rust issueSpec :=\n"
    "  checkWith rust issueSpec (bytes (cons 108 (cons 97 (cons 119 (cons 66 "
    "(cons 111 (cons 117 (cons 110 (cons 100 (cons 101 (cons 100 nil))))))))))) issueHarness\n"
    "def issueReview : Reviewed issueSpec :=\n  pair ");
  TRY(claim(out, &p->item[0]));
  for (i = 1; i < p->len; ++i) {
    WRITE(out, "\n    (cons ");
    TRY(claim(out, &p->item[i]));
  }
  WRITE(out, " ");
  TRY(close_list(out, p->len - 1));
  WRITE(out, "\n");
  return observation(out, old, 1);
}

M4Status m4_terms(int base, M1Bytes *f, M2Buffer *out) {
  Binding b;
  Program p;
  Table old, actual;
  StoreHash old_id;
  unsigned i, open = 0;
  TRY(m4_load(f[0], &p, &old));
  actual = old;
  TRY(m4_read(f[1], &old));
  TRY(m4_conflicts(&p, &old, &open, out));
  if (open) return M4_OPEN;
  for (i = 0; i < p.len; ++i)
    if (!m4_met(&p.item[i], &old, &old)) break;
  if (i == p.len) return M4_OPEN;
  if (base) return freeze(out, &p, &old, f);
  TRY(m4_read(f[2], &actual));
  TRY(bind_reading(&b, f[0], f[2], f[3], f[4], f[5]));
  if (!m2_digest(f[1], &old_id)) return M4_TOOL;
  TRY(key(out, "suppliedProgram", &b.program));
  TRY(key(out, "suppliedOld", &old_id));
  TRY(key(out, "suppliedProfile", &b.profile));
  TRY(subject(out, &b, 0));
  TRY(observation(out, &actual, 0));
  WRITE(out, "def predicted : List Decision :=\n  ");
  for (i = 0; i < p.len; ++i)
    WRITE(out, "(cons %s ", m4_met(&p.item[i], &old, &actual) ? "metHere" : "refutedHere");
  TRY(close_list(out, p.len));
  WRITE(out, "\n");
  return M4_OK;
}
