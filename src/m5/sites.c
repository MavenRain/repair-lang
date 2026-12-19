#include "m5/coverage.h"
#include "m3/internal.h"

/* Count raw syntax independently of the editor. Do not lift a syntax
   match into a typed location or infer an issue duty from the source. */
static int syntax(M1Bytes src, TSNode node, unsigned depth, unsigned *n) {
  uint32_t i, size;
  if (!depth || ts_node_is_null(node)) return 0;
  if (m3_is(node, "if_expression")) {
    TSNode expr = m3_field(node, "condition");
    char a[M1_IDENT_CAP], b[M1_IDENT_CAP], token[3];
    M3Op op;
    if (m3_is(expr, "binary_expression") &&
        m3_text(src, m3_field(expr, "operator"), token, sizeof token) &&
        token_op(token, &op) &&
        m3_name(src, m3_field(expr, "left"), a) &&
        m3_name(src, m3_field(expr, "right"), b) && strcmp(a, b)) ++*n;
  }
  size = ts_node_named_child_count(node);
  for (i = 0; i < size; ++i)
    if (!syntax(src, ts_node_named_child(node, i), depth - 1, n)) return 0;
  return 1;
}

M5Status count_sites(M1Bytes src, const char *path, SiteCounts *c) {
  M3Tree tree;
  uint32_t i, size;
  memset(c, 0, sizeof *c);
  c->parse = m3_parse(src, &tree);
  if (c->parse == M3_TOOL) return M5_TOOL;
  if (c->parse != M3_OK) return M5_OK;
  if (!syntax(src, tree.root, 96, &c->comparisons)) {
    c->comparisons = 0;
    c->parse = M3_BUDGET;
    ts_tree_delete(tree.tree);
    return M5_OK;
  }
  size = ts_node_named_child_count(tree.root);
  for (i = 0; i < size; ++i) {
    TSNode fn = ts_node_named_child(tree.root, i);
    M3Site site;
    char name[M1_IDENT_CAP];
    M3Status rc;
    if (!m3_is(fn, "function_item")) continue;
    ++c->functions;
    rc = m3_name(src, m3_field(fn, "name"), name)
      ? m3_locate(src, path, name, &site) : M3_SCOPE;
    if (rc == M3_TOOL) {
      ts_tree_delete(tree.tree);
      return M5_TOOL;
    }
    if (rc == M3_OK) ++c->admitted;
    else if (rc == M3_SCOPE || rc == M3_TYPE) ++c->outside;
    else if (rc == M3_BUDGET) ++c->limited;
    else ++c->unsupported;
  }
  ts_tree_delete(tree.tree);
  return M5_OK;
}
