#include "m6/m6.h"

static int block(Sha256 *hash, M1Bytes src, size_t start, size_t end) {
  unsigned char size[2];
  size_t n;
  if (start > end || end > src.len || end - start > UINT16_MAX) return 0;
  n = end - start;
  size[0] = (unsigned char)(n >> 8);
  size[1] = (unsigned char)(n & 255u);
  return sha_update(hash, size, sizeof size) && sha_update(hash, src.data + start, n);
}

static int preserved(const Scope *scope, StoreHash *out) {
  const GuardSite *sites = scope->sites;
  Sha256 hash;
  sha_init(&hash);
  if (!sha_update(&hash, "repair/m6/blocks", sizeof "repair/m6/blocks") ||
      !block(&hash, scope->source, 0, sites[0].token.start) ||
      !block(&hash, scope->source, sites[0].token.end, sites[1].token.start) ||
      !block(&hash, scope->source, sites[1].token.end, scope->source.len)) return 0;
  sha_finish(&hash, out);
  return 1;
}

static int operand(char *out, size_t cap, const char *name, const char *type,
                   const Argument *a) {
  int n = snprintf(out, cap,
    "{\"name\":\"%s\",\"type\":\"%s\",\"binding\":[%zu,%zu],"
    "\"annotation\":[%zu,%zu],\"use\":[%zu,%zu]}",
    name, type, a->binding.start, a->binding.end, a->annotation.start,
    a->annotation.end, a->use.start, a->use.end);
  return n > 0 && (size_t)n < cap;
}

/* Keep the M1 operation fields. Selection identifies the declaration name.
   The blocks commitment now covers three length-prefixed literal spans. */
static int operation(char *out, size_t cap, const Scope *scope, unsigned i, Guard to) {
  static const char *const suffix[] = {"lt", "le", "gt", "ge", "eq", "ne"};
  const GuardSite *s = &scope->sites[i];
  int lean = scope->language == S14_LEAN, n;
  const char *type = lean ? "UInt32" : "u32";
  StoreHash subtree, blocks;
  char left[256], right[256];
  if (!guard_text(to) || !guard_text(s->op) ||
      !digest(scope->source.data + s->tree.start, s->tree.end - s->tree.start, &subtree) ||
      !preserved(scope, &blocks) ||
      !operand(left, sizeof left, "n", type, &s->left) ||
      !operand(right, sizeof right, "limit", type, &s->right)) return 0;
  n = snprintf(out, cap,
    "{\"file\":\"%s\",\"source\":\"%s\",\"function\":\"%s\","
    "\"decl\":[%zu,%zu],\"selection\":[%zu,%zu],\"node\":\"%s\","
    "\"expression\":[%zu,%zu],\"subtree\":\"%s\",\"operator\":[%zu,%zu],"
    "\"condition\":[%zu,%zu],\"conditionType\":\"%s\",\"replacementConditionType\":\"%s\","
    "\"from\":\"%s\",\"to\":\"%s\",\"rule\":\"%s.u32.cmp.%s\","
    "\"result\":\"%s\",\"left\":%s,\"right\":%s,\"blocks\":\"%s\"}",
    lean ? "Range.lean" : "range.rs", scope->digest.tag, i ? "further" : "initial",
    s->decl.start, s->decl.end, s->selection.start, s->selection.end,
    lean ? "termIfThenElse" : "binary_expression", s->tree.start, s->tree.end,
    subtree.tag, s->token.start, s->token.end, s->condition.start, s->condition.end,
    condition_type(scope->language, s->op), condition_type(scope->language, to),
    guard_text(s->op), guard_text(to),
    lean ? "lean" : "rust", suffix[to], lean ? "Bool" : "bool", left, right, blocks.tag);
  return n > 0 && (size_t)n < cap;
}

static M1Status intact(const Scope *p, S14Language l) {
  Scope copy = *p;
  M1Status status = check_sites(&copy);
  if (status != M1_OK) return status;
  if (p->language != l || memcmp(copy.digest.tag, p->digest.tag, sizeof p->digest.tag))
    return M1_STALE;
  return M1_OK;
}

M1Status propose(const SourcePair *p, unsigned ordinal, Proposal *out) {
  Guards base;
  Proposal row = {0};
  char ops[4][M1_OPERATION_CAP];
  unsigned cost;
  int n;
  M1Status status;
  if (!p || !out || p->revision.tag[HASH_CHARS] || !valid_hash(p->revision.tag))
    return M1_STALE;
  status = intact(&p->rust, S14_RUST);
  if (status != M1_OK) return status;
  status = intact(&p->lean, S14_LEAN);
  if (status != M1_OK) return status;
  base.initial = p->rust.sites[0].op;
  base.further = p->rust.sites[1].op;
  if (base.initial != p->lean.sites[0].op || base.further != p->lean.sites[1].op)
    return M1_MISMATCH;
  row.ordinal = ordinal;
  status = schedule(base, ordinal, &row.guards);
  if (status != M1_OK) return status;
  cost = (unsigned)(row.guards.initial != base.initial) +
         (unsigned)(row.guards.further != base.further);
  if (!operation(ops[0], sizeof ops[0], &p->rust, 0, row.guards.initial) ||
      !operation(ops[1], sizeof ops[1], &p->rust, 1, row.guards.further) ||
      !operation(ops[2], sizeof ops[2], &p->lean, 0, row.guards.initial) ||
      !operation(ops[3], sizeof ops[3], &p->lean, 1, row.guards.further)) return M1_TOOL;
  n = snprintf(row.text, sizeof row.text,
    "{\"schema\":\"repair-m6-v1\",\"revision\":\"%s\",\"ordinal\":%u,"
    "\"cost\":%u,\"support\":0,\"rust\":[%s,%s],\"lean\":[%s,%s]}\n",
    p->revision.tag, ordinal, cost, ops[0], ops[1], ops[2], ops[3]);
  if (n < 0 || (size_t)n >= sizeof row.text) return M1_BUDGET;
  *out = row;
  return M1_OK;
}

// The input plan must match fresh discovery and the complete canonical
// serialization, including all binding ranges, both targets and the revision.
static M1Status check_plan(const SourcePair *p, const char *plan, unsigned ordinal,
                           Guards *guards) {
  Proposal expected;
  M1Status status = propose(p, ordinal, &expected);
  if (status != M1_OK) return status;
  if (!plan || strcmp(expected.text, plan)) return M1_STALE;
  *guards = expected.guards;
  return M1_OK;
}

typedef struct { unsigned char bytes[M1_SOURCE_CAP + 1]; size_t size; } Edited;

static M1Status splice(const Scope *s, Guards ops, Edited *out) {
  size_t start = 0, at = 0, i;
  for (i = 0; i < M6_GATES; ++i) {
    const char *word = guard_text(i ? ops.further : ops.initial);
    M1Span token = s->sites[i].token;
    size_t n;
    if (!word || token.start < start || token.end > s->source.len) return M1_MISMATCH;
    n = token.start - start;
    if (n > M1_SOURCE_CAP - at) return M1_BUDGET;
    memcpy(out->bytes + at, s->source.data + start, n);
    at += n;
    n = strlen(word);
    if (n > M1_SOURCE_CAP - at) return M1_BUDGET;
    memcpy(out->bytes + at, word, n);
    at += n;
    start = token.end;
  }
  if (s->source.len - start > M1_SOURCE_CAP - at) return M1_BUDGET;
  memcpy(out->bytes + at, s->source.data + start, s->source.len - start);
  out->size = at + (s->source.len - start);
  out->bytes[out->size] = 0;
  return M1_OK;
}

M1Status apply_pair(const SourcePair *p, const char *plan, unsigned ordinal,
                    S14Language language, Report *out) {
  Guards guards;
  Edited edited;
  M1Status status;
  if (!out || (language != S14_RUST && language != S14_LEAN)) return M1_UNSUPPORTED;
  status = check_plan(p, plan, ordinal, &guards);
  if (status != M1_OK) return status;
  status = splice(language == S14_LEAN ? &p->lean : &p->rust, guards, &edited);
  if (status != M1_OK) return status;
  memcpy(out->data, edited.bytes, edited.size + 1);
  out->size = edited.size;
  return M1_OK;
}

/* Check the new ranges against the old syntax independently of splicing.
   Both coordinates are bounded by the source cap. */
static int moved(M1Span a, M1Span b, size_t oldBefore, size_t newBefore) {
  return a.start + newBefore == b.start + oldBefore &&
         a.end + newBefore == b.end + oldBefore;
}

static int same_site(const GuardSite *a, const GuardSite *b, size_t old, size_t next) {
  size_t before = old + a->token.end - a->token.start;
  size_t after = next + b->token.end - b->token.start;
  return a->decl.start + next == b->decl.start + old &&
         a->decl.end + after == b->decl.end + before &&
         a->tree.start + next == b->tree.start + old &&
         a->tree.end + after == b->tree.end + before &&
         a->condition.start + next == b->condition.start + old &&
         a->condition.end + after == b->condition.end + before &&
         moved(a->selection, b->selection, old, next) &&
         moved(a->left.binding, b->left.binding, old, next) &&
         moved(a->right.binding, b->right.binding, old, next) &&
         moved(a->left.annotation, b->left.annotation, old, next) &&
         moved(a->right.annotation, b->right.annotation, old, next) &&
         moved(a->left.use, b->left.use, old, next) &&
         moved(a->right.use, b->right.use, before, after) &&
         a->token.start + next == b->token.start + old;
}

static M1Status rebind(const Scope *before, const Scope *after, Guards guards) {
  StoreHash original, actual;
  Edited expected;
  M1Span a = before->sites[0].token, b = after->sites[0].token;
  M1Status status = splice(before, guards, &expected);
  if (status != M1_OK) return status;
  if (after->sites[0].op != guards.initial || after->sites[1].op != guards.further ||
      expected.size != after->source.len ||
      memcmp(after->source.data, expected.bytes, expected.size) ||
      !same_site(before->sites, after->sites, 0, 0) ||
      !same_site(before->sites + 1, after->sites + 1, a.end - a.start, b.end - b.start))
    return M1_MISMATCH;
  if (!preserved(before, &original) || !preserved(after, &actual)) return M1_TOOL;
  return strcmp(original.tag, actual.tag) ? M1_MISMATCH : M1_OK;
}

M1Status read_back(const SourcePair *p, const char *plan, unsigned ordinal,
                   const char *rust, const char *lean, const char *locations) {
  Guards guards;
  SourcePair actual;
  M1Status status = check_plan(p, plan, ordinal, &guards);
  if (status != M1_OK) return status;
  status = resolve_sources(p->revision.tag, rust, lean, locations, &actual);
  if (status != M1_OK) return status;
  status = rebind(&p->rust, &actual.rust, guards);
  if (status != M1_OK) return status;
  return rebind(&p->lean, &actual.lean, guards);
}
