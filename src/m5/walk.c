#include "m5/walk.h"
#include "m3/internal.h"

int token_op(const char *s, M3Op *op) {
  unsigned i;
  if (!s) return 0;
  for (i = 0; i < ORDERS; ++i)
    if (!strcmp(s, m3_token((M3Op)i))) {
      *op = (M3Op)i;
      return 1;
    }
  return 0;
}

static int same(M1Bytes src, TSNode n, const char *s) {
  M1Span part;
  return m3_span(src, n, &part) && part.end - part.start == strlen(s) &&
         !memcmp(src.data + part.start, s, part.end - part.start);
}

static int bindings(M1Bytes src, TSNode fn, Readback *read) {
  TSNode parameters = m3_field(fn, "parameters");
  uint32_t i, n;
  unsigned left = 0, right = 0;
  if (ts_node_is_null(parameters)) return 0;
  n = ts_node_named_child_count(parameters);
  for (i = 0; i < n; ++i) {
    TSNode p = ts_node_named_child(parameters, i);
    TSNode name = m3_field(p, "pattern");
    int a = same(src, name, "number"), b = same(src, name, "end_number");
    if (!a && !b) continue;
    if (!m3_is(name, "identifier") || !same(src, m3_field(p, "type"), "u64") ||
        !m3_span(src, p, a ? &read->number : &read->end_number)) return 0;
    if (a) ++left;
    else ++right;
  }
  return left == 1 && right == 1;
}

static int guard(M1Bytes src, TSNode expr, GuardAt *site) {
  TSNode a = m3_field(expr, "left"), b = m3_field(expr, "right");
  TSNode op = m3_field(expr, "operator");
  char symbol[3];
  return m3_is(a, "identifier") && m3_is(b, "identifier") &&
    m3_span(src, a, &site->left) && m3_span(src, b, &site->right) &&
    m3_span(src, expr, &site->expression) && m3_span(src, op, &site->token) &&
    m3_text(src, op, symbol, sizeof symbol) && token_op(symbol, &site->op) &&
    m3_digest(src, site->expression, &site->tree);
}

static int visit(M1Bytes src, TSNode node, Readback *r, unsigned depth) {
  uint32_t i, n;
  if (!depth || ts_node_is_null(node) || m3_is(node, "function_item")) return 0;
  if (m3_is(node, "let_declaration") && same(src, m3_field(node, "pattern"), "number")) {
    if (r->shadow.end || !same(src, node, "let mut number = number;") ||
        !m3_span(src, node, &r->shadow)) return 0;
  }
  if (m3_is(node, "assignment_expression") && same(src, m3_field(node, "left"), "number")) {
    if (r->update.end || !same(src, node, "number = next_number") ||
        !m3_span(src, node, &r->update)) return 0;
  }
  if (m3_is(node, "if_expression")) {
    TSNode expr = m3_field(node, "condition");
    if (m3_is(expr, "binary_expression") && same(src, m3_field(expr, "left"), "number") &&
        same(src, m3_field(expr, "right"), "end_number")) {
      TSNode body = m3_field(node, "consequence");
      TSNode stmt;
      Station where;
      if (ts_node_is_null(body) || ts_node_named_child_count(body) != 1 ||
          !ts_node_is_null(m3_field(node, "alternative"))) return 0;
      stmt = ts_node_named_child(body, 0);
      if (same(src, stmt, "return;")) where = ENTRY_GUARD;
      else if (same(src, stmt, "break;")) where = CONTINUE_GUARD;
      else return 0;
      if (r->site[where].expression.end || !guard(src, expr, &r->site[where])) return 0;
    }
  }
  n = ts_node_named_child_count(node);
  for (i = 0; i < n; ++i)
    if (!visit(src, ts_node_named_child(node, i), r, depth - 1)) return 0;
  return 1;
}

M5Status discover(M1Bytes src, Readback *r) {
  M3Tree tree;
  M3Status status;
  unsigned found = 0;
  uint32_t n, i;
  int ok = 1;
  memset(r, 0, sizeof *r);
  if (!src.data || !src.len) return M5_BAD;
  if (src.len > M3_BLOB) return M5_LIMIT;
  if (!m1_hash(src, &r->file)) return M5_TOOL;
  status = m3_parse(src, &tree);
  if (status != M3_OK)
    return status == M3_BUDGET ? M5_LIMIT : status == M3_TOOL ? M5_TOOL : M5_UNSUPPORTED;
  n = ts_node_named_child_count(tree.root);
  for (i = 0; i < n; ++i) {
    TSNode fn = ts_node_named_child(tree.root, i);
    if (!m3_is(fn, "function_item") || !same(src, m3_field(fn, "name"), WALK_DECL)) continue;
    if (++found != 1 || !m3_span(src, fn, &r->function) || !bindings(src, fn, r) ||
        !visit(src, m3_field(fn, "body"), r, 96)) {
      ok = 0;
      break;
    }
  }
  ts_tree_delete(tree.tree);
  if (!ok || !found || !r->site[0].expression.end || !r->site[1].expression.end ||
      r->site[0].expression.end >= r->shadow.start || r->shadow.end >= r->update.start ||
      r->update.end >= r->site[1].expression.start) return M5_UNSUPPORTED;
  return M5_OK;
}

static int identical(M1Span a, M1Span b) {
  return a.start == b.start && a.end == b.end;
}

static int same_reading(const Readback *a, const Readback *b) {
  unsigned i;
  if (memcmp(a->file.tag, b->file.tag, sizeof a->file.tag) ||
      !identical(a->function, b->function) || !identical(a->number, b->number) ||
      !identical(a->end_number, b->end_number) || !identical(a->shadow, b->shadow) ||
      !identical(a->update, b->update)) return 0;
  for (i = 0; i < STATIONS; ++i) {
    const GuardAt *x = &a->site[i], *y = &b->site[i];
    if (x->op != y->op || !identical(x->expression, y->expression) ||
        !identical(x->token, y->token) || !identical(x->left, y->left) ||
        !identical(x->right, y->right) ||
        memcmp(x->tree.tag, y->tree.tag, sizeof x->tree.tag)) return 0;
  }
  return 1;
}

M5Status rewrite(M1Bytes src, const Readback *anchor, Proposal p, Application *out) {
  Readback base;
  M1Span token;
  const char *to;
  size_t len, tail;
  M1Bytes changed;
  M5Status rc;
  if ((unsigned)p.where >= STATIONS || (unsigned)p.replacement >= ORDERS) return M5_BAD;
  rc = discover(src, &base);
  if (rc != M5_OK) return rc;
  if (!same_reading(&base, anchor)) return M5_STALE;
  if (p.replacement == base.site[p.where].op) return M5_BAD;
  token = base.site[p.where].token;
  to = m3_token(p.replacement);
  len = strlen(to);
  tail = src.len - token.end;
  if (token.start + len + tail > M3_BLOB) return M5_LIMIT;
  memcpy(out->data, src.data, token.start);
  memcpy(out->data + token.start, to, len);
  memcpy(out->data + token.start + len, src.data + token.end, tail);
  out->size = token.start + len + tail;
  out->data[out->size] = 0;
  changed.data = out->data;
  changed.len = out->size;
  rc = discover(changed, &out->read);
  if (rc != M5_OK) return rc;
  if (out->read.site[p.where].token.start != token.start ||
      out->read.site[p.where].token.end != token.start + len ||
      out->read.site[p.where].op != p.replacement ||
      out->read.site[1 - p.where].op != base.site[1 - p.where].op ||
      strcmp(out->read.site[1 - p.where].tree.tag, base.site[1 - p.where].tree.tag))
    return M5_STALE;
  return M5_OK;
}

M5Status describe(const Readback *r, Report *out) {
  unsigned i;
  M5Status rc = append_line(out, "file %s %s %s %s\nfunction %s %zu %zu\n"
    "u64 number %zu %zu end_number %zu %zu shadow %zu %zu update %zu %zu\n",
    WALK_REV, WALK_FILE, WALK_BLOB, r->file.tag, WALK_DECL, r->function.start,
    r->function.end, r->number.start, r->number.end, r->end_number.start,
    r->end_number.end, r->shadow.start, r->shadow.end, r->update.start, r->update.end);
  for (i = 0; i < STATIONS && rc == M5_OK; ++i) {
    const GuardAt *g = &r->site[i];
    rc = append_line(out,
      "guard %u binary_expression %zu %zu %s left %zu %zu right %zu %zu token %zu %zu %s\n",
      i, g->expression.start, g->expression.end, g->tree.tag, g->left.start, g->left.end,
      g->right.start, g->right.end, g->token.start, g->token.end, m3_token(g->op));
  }
  return rc;
}
