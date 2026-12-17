#include "m1/rust.h"
#include <stdio.h>
#include <string.h>

const char *m1_status(M1Status s) {
  switch (s) {
    case M1_OK: return "ok";
    case M1_STALE: return "stale-input";
    case M1_SCOPE: return "outside-scope";
    case M1_OVERLAP: return "overlap";
    case M1_SYNTAX: return "syntax";
    case M1_MISMATCH: return "binding-mismatch";
    case M1_UNSUPPORTED: return "unsupported-semantics";
    case M1_BUDGET: return "budget-exhausted";
    case M1_TOOL: return "tool-refusal";
    case M1_EXTRACTION: return "extraction-failed";
  }
  return "tool-refusal";
}

int m1_hash(M1Bytes b, StoreHash *out) {
  Sha256 h;
  if (!b.data || !out || b.len > (size_t)1u << 20) return 0;
  sha_init(&h);
  if (!sha_update(&h, b.data, b.len)) return 0;
  sha_finish(&h, out);
  return 1;
}

static int same_range(M1Span a, M1Span b) {
  return a.start == b.start && a.end == b.end;
}

static int same_param(const M1Operand *a, const M1Operand *b) {
  return same_range(a->param, b->param) && same_range(a->type, b->type) &&
         !memcmp(a->name, b->name, sizeof a->name) && !memcmp(a->ty, b->ty, sizeof a->ty);
}

static int same_scope(const M1Site *a, const M1Site *b) {
  return !memcmp(a->file, b->file, sizeof a->file) &&
         !memcmp(a->function, b->function, sizeof a->function) &&
         !memcmp(a->kind, b->kind, sizeof a->kind) &&
         same_param(&a->left, &b->left) && same_param(&a->right, &b->right) &&
         !memcmp(a->blocks.tag, b->blocks.tag, sizeof a->blocks.tag);
}

static int same_site(const M1Site *a, const M1Site *b) {
  return same_scope(a, b) && same_range(a->decl, b->decl) &&
         same_range(a->expression, b->expression) && same_range(a->token, b->token) &&
         same_range(a->left.use, b->left.use) && same_range(a->right.use, b->right.use) &&
         !memcmp(a->op, b->op, sizeof a->op) &&
         !memcmp(a->source.tag, b->source.tag, sizeof a->source.tag) &&
         !memcmp(a->subtree.tag, b->subtree.tag, sizeof a->subtree.tag);
}

/* Recognition is independent of the order produced by the checked grammar. */
M1Status m1_bind(const M1Site *site, const char *op, M1Edit *e) {
  M1Edit made;
  int n;
  const char *tag;
  if (!site || !op || !e) return M1_MISMATCH;
  if (!strcmp(op, "==")) tag = "eq";
  else if (!strcmp(op, ">=")) tag = "ge";
  else if (!strcmp(op, "!=")) tag = "ne";
  else if (!strcmp(op, "<")) tag = "lt";
  else if (!strcmp(op, ">")) tag = "gt";
  else if (!strcmp(op, "<=")) tag = "le";
  else return M1_UNSUPPORTED;
  memset(&made, 0, sizeof made);
  made.site = *site;
  memcpy(made.to, op, strlen(op) + 1u);
  n = snprintf(made.rule, sizeof made.rule, "rust.u32.cmp.%s", tag);
  if (n < 0 || (size_t)n >= sizeof made.rule) return M1_TOOL;
  *e = made;
  return M1_OK;
}

static M1Status validate(M1Bytes src, const M1Edit *e) {
  M1Site again;
  M1Edit bound;
  M1Status status;
  StoreHash digest;
  if (src.len > M1_SOURCE_CAP) return M1_BUDGET;
  if (!e || !m1_hash(src, &digest)) return M1_MISMATCH;
  if (memcmp(e->site.source.tag, digest.tag, sizeof digest.tag)) return M1_STALE;
  if (!memchr(e->site.file, 0, sizeof e->site.file) ||
      !memchr(e->site.function, 0, sizeof e->site.function) ||
      !memchr(e->to, 0, sizeof e->to)) return M1_MISMATCH;
  status = m1_discover(src, e->site.file, e->site.function, &again);
  if (status != M1_OK) return status;
  if (!same_site(&again, &e->site) || m1_bind(&again, e->to, &bound) != M1_OK ||
      memcmp(e->to, bound.to, sizeof bound.to) ||
      memcmp(e->rule, bound.rule, sizeof bound.rule)) return M1_MISMATCH;
  return M1_OK;
}

/* M1 grants exactly one site, so no second edit can be independent. */
M1Status m1_apply(M1Bytes src, const M1Edit *edits, size_t count,
                  unsigned char *out, size_t cap, size_t *written) {
  M1Status status;
  size_t n, left, right;
  unsigned char scratch[M1_SOURCE_CAP];
  if (!written) return M1_TOOL;
  *written = 0;
  if (!count || !out || !edits) return M1_SCOPE;
  if (count != 1) return M1_OVERLAP;
  status = validate(src, edits);
  if (status != M1_OK) return status;
  left = edits->site.token.start;
  right = src.len - edits->site.token.end;
  n = strlen(edits->to);
  if (cap > sizeof scratch) cap = sizeof scratch;
  if (left > cap || n > cap - left || right > cap - left - n) return M1_BUDGET;
  memcpy(scratch, src.data, left);
  memcpy(scratch + left, edits->to, n);
  memcpy(scratch + left + n, src.data + edits->site.token.end, right);
  memcpy(out, scratch, left + n + right);
  *written = left + n + right;
  return M1_OK;
}

M1Status m1_readback(M1Bytes src, const M1Edit *e, M1Bytes fresh, M1Site *out) {
  M1Site parsed;
  const M1Site *old;
  size_t suffix;
  M1Status status = validate(src, e);
  if (status != M1_OK) return status;
  if (!out) return M1_TOOL;
  old = &e->site;
  status = m1_discover(fresh, old->file, old->function, &parsed);
  if (status != M1_OK) return status;
  suffix = src.len - old->token.end;
  if (!same_scope(old, &parsed) || strcmp(parsed.op, e->to) ||
      parsed.decl.start != old->decl.start || !same_range(parsed.left.use, old->left.use) ||
      parsed.token.start != old->token.start || suffix != fresh.len - parsed.token.end ||
      src.len - old->decl.end != fresh.len - parsed.decl.end ||
      src.len - old->right.use.start != fresh.len - parsed.right.use.start ||
      src.len - old->right.use.end != fresh.len - parsed.right.use.end ||
      memcmp(src.data, fresh.data, old->token.start) ||
      memcmp(src.data + old->token.end, fresh.data + parsed.token.end, suffix))
    return M1_MISMATCH;
  *out = parsed;
  return M1_OK;
}

/* All strings come from the checked ASCII fragment, a closed tag or a hash.
   This line also serves as the exact application request. */
M1Status m1_operation(M1Bytes src, const M1Edit *e, char *out, size_t cap) {
  const M1Site *s;
  int n;
  M1Status status = validate(src, e);
  if (status != M1_OK) return status;
  if (!out || !cap || cap > M1_OPERATION_CAP) return M1_BUDGET;
  s = &e->site;
  n = snprintf(out, cap,
    "{\"file\":\"%s\",\"source\":\"%s\",\"function\":\"%s\",\"decl\":[%zu,%zu],"
    "\"node\":\"%s\",\"expression\":[%zu,%zu],\"subtree\":\"%s\","
    "\"operator\":[%zu,%zu],\"from\":\"%s\",\"to\":\"%s\",\"rule\":\"%s\","
    "\"result\":\"bool\",\"left\":{\"name\":\"%s\",\"type\":\"%s\","
    "\"binding\":[%zu,%zu],\"annotation\":[%zu,%zu],\"use\":[%zu,%zu]},"
    "\"right\":{\"name\":\"%s\",\"type\":\"%s\","
    "\"binding\":[%zu,%zu],\"annotation\":[%zu,%zu],\"use\":[%zu,%zu]},"
    "\"blocks\":\"%s\"}",
    s->file, s->source.tag, s->function, s->decl.start, s->decl.end,
    s->kind, s->expression.start, s->expression.end, s->subtree.tag,
    s->token.start, s->token.end, s->op, e->to, e->rule,
    s->left.name, s->left.ty, s->left.param.start, s->left.param.end,
    s->left.type.start, s->left.type.end, s->left.use.start, s->left.use.end,
    s->right.name, s->right.ty, s->right.param.start, s->right.param.end,
    s->right.type.start, s->right.type.end, s->right.use.start, s->right.use.end,
    s->blocks.tag);
  if (n < 0) return M1_TOOL;
  if ((size_t)n >= cap) return M1_BUDGET;
  return M1_OK;
}
