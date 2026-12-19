/* Historical observations stay separate from the issued grammar. */
#include "m5/wire.h"
#include "m3/internal.h"

typedef struct {
  M3Op op;
  char left[M1_IDENT_CAP], right[M1_IDENT_CAP];
  M1Span token;
} Guard;
typedef struct {
  Guard items[M3_SITES];
  unsigned n;
} Guards;

static int comparison(const M3Tree *t, TSNode node, Guard *g) {
  TSNode expr = m3_field(node, "condition");
  TSNode op = m3_field(expr, "operator");
  char token[3];
  unsigned i;
  if (!m3_is(expr, "binary_expression") || !m3_span(t->src, op, &g->token) ||
      !m3_text(t->src, op, token, sizeof token) ||
      !m3_name(t->src, m3_field(expr, "left"), g->left) ||
      !m3_name(t->src, m3_field(expr, "right"), g->right) ||
      !strcmp(g->left, g->right)) return 0;
  for (i = M3_LT; i <= M3_NE; ++i) if (!strcmp(token, m3_token((M3Op)i))) {
    g->op = (M3Op)i;
    return 1;
  }
  return 0;
}

static int guards(const M3Tree *t, TSNode node, Guards *result, unsigned depth) {
  uint32_t n, i;
  Guard g;
  if (!depth || ts_node_is_null(node)) return 0;
  if (m3_is(node, "if_expression") && comparison(t, node, &g)) {
    if (result->n == M3_SITES) return 0;
    result->items[result->n++] = g;
  }
  n = ts_node_named_child_count(node);
  for (i = 0; i < n; ++i)
    if (!guards(t, ts_node_named_child(node, i), result, depth - 1)) return 0;
  return 1;
}

static int within(const Guard *g, M1Span h) {
  return h.start <= g->token.start && g->token.end <= h.end;
}

/* Count a production only if this guard was introduced or changed.
   Existing copies and moves do not create a new historical vote.
   The donor supplies syntax. The receiver must check both bindings. */
static M5Status additions(const M3Tree *old, const M3Tree *now,
                          const M3Hunks *h, const M3File *f, Report *out) {
  Guards before, after;
  unsigned j, k;
  before.n = after.n = 0;
  if (!guards(old, old->root, &before, 96) || !guards(now, now->root, &after, 96))
    return M5_LIMIT;
  for (j = 0; j < after.n; ++j) {
    const Guard *g = &after.items[j];
    const char *from = "new";
    size_t i;
    int same = 0;
    M5Status rc;
    for (i = 0; i < h->count && !within(g, h->after[i]); ++i) {}
    if (i == h->count) continue;
    for (k = 0; k < before.n; ++k) {
      const Guard *p = &before.items[k];
      if (strcmp(g->left, p->left) || strcmp(g->right, p->right)) continue;
      if (p->op == g->op) same = 1;
      if (within(p, h->before[i])) from = m3_token(p->op);
    }
    if (same) continue;
    rc = append_line(out, "production\t%s\t%s\t%zu\t%s\t%s\t%s\t%s\n",
      f->commit.hex, f->path.text, g->token.start, from, m3_token(g->op), g->left, g->right);
    if (rc != M5_OK) return rc;
  }
  return M5_OK;
}

static M5Status extract(M3Grammar *g, M1Bytes a, M1Bytes b, M1Bytes patch, Report *out) {
  M3Tree old, now;
  M3Hunks h;
  M3File *f = &g->history.file[0];
  M3Status s = m3_parse(a, &old);
  M5Status rc = M5_OK;
  size_t i;
  if (s == M3_OK) {
    s = m3_parse(b, &now);
    if (s == M3_OK) {
      s = m3_shapes(g, 0, &old, &now, patch, &h);
      if (s == M3_OK) s = m3_align(g, 0, &old, &now, &h);
      if (s == M3_OK) s = m3_group(g);
      if (s == M3_OK) rc = additions(&old, &now, &h, f, out);
      ts_tree_delete(now.tree);
    }
    ts_tree_delete(old.tree);
  }
  if (s == M3_TOOL) return M5_TOOL;
  if (s == M3_STALE) return M5_STALE;
  if (s != M3_OK)
    return append_line(out, "skipped\t%s\t%s\t%s\n", f->commit.hex, f->path.text, m3_status(s));
  if (rc != M5_OK) return rc;
  for (i = 0; i < g->nrules; ++i) {
    rc = append_line(out, "m3\t%s\t%s\t%s\n", f->commit.hex, f->path.text, g->rules[i].key);
    if (rc != M5_OK) return rc;
  }
  for (i = 0; i < g->nshapes; ++i) {
    const M3Shape *s1 = &g->shapes[i];
    rc = append_line(out, "shape\t%s\t%s\t%u\t%s\t%s\n", f->commit.hex,
      f->path.text, (unsigned)s1->change, s1->before, s1->after);
    if (rc != M5_OK) return rc;
  }
  return append_line(out, "parsed\t%s\t%s\t%zu\t%zu\t%zu\n", f->commit.hex,
                     f->path.text, g->nexamples, g->nshapes, g->skipped);
}

static M5Status derive(char **parts, char **argv, Report *out) {
  static M3Grammar g;
  M3File *f = &g.history.file[0];
  CommitId parent, commit, old, now;
  const char *path = argv[3];
  M1Bytes a = {(const unsigned char *)parts[0], strlen(parts[0])};
  M1Bytes b = {(const unsigned char *)parts[1], strlen(parts[1])};
  M1Bytes diff = {(const unsigned char *)parts[2], strlen(parts[2])};
  StoreHash hash;
  char header[512];
  int n;
  M5Status rc;
  if (!object_id(&parent, argv[1]) || !object_id(&commit, argv[2]) ||
      !object_id(&old, argv[4]) || !object_id(&now, argv[5]) ||
      !strcmp(commit.oid, parent.oid) || !strcmp(old.oid, now.oid) ||
      !strcmp(path, "crates/state-sync/src/consensus.rs") ||
      strlen(path) >= M3_PATH || !m3_path(path)) return M5_BAD;
  g.history.count = 1;
  memcpy(f->parent.hex, parent.oid, 41);
  memcpy(f->commit.hex, commit.oid, 41);
  memcpy(f->path.text, path, strlen(path) + 1);
  if (!m1_hash(a, &f->before) || !m1_hash(b, &f->after) || !m1_hash(diff, &hash))
    return M5_TOOL;
  n = snprintf(header, sizeof header, "diff --git a/%s b/%s\nindex %s..%s 100644\n",
               path, path, old.oid, now.oid);
  if (n < 0 || (size_t)n >= sizeof header || (size_t)n > diff.len ||
      memcmp(header, diff.data, (size_t)n)) return M5_STALE;
  rc = append_line(out, "input\t%s\t%s\t%s\t%s\t%s\t%s\n", f->commit.hex, f->parent.hex,
                   path, f->before.tag, f->after.tag, hash.tag);
  if (rc != M5_OK) return rc;
  if (a.len > M3_BLOB || b.len > M3_BLOB || diff.len > M3_PACKET)
    return append_line(out, "skipped\t%s\t%s\tbudget\n", commit.oid, path);
  return extract(&g, a, b, diff, out);
}

int main(int argc, char **argv) {
  static Report out;
  char *parts[3];
  M5Status rc;
  if (argc != 6) return deliver(M5_BAD, &out);
  rc = receive(parts, 3);
  if (rc == M5_OK) rc = derive(parts, argv, &out);
  return deliver(rc, &out);
}
