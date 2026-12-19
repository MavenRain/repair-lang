/* Resolve operands at the target, independently of historical names. */
#include "m3/internal.h"
#include <string.h>

static int comment(TSNode n) {
  return m3_is(n, "line_comment") || m3_is(n, "block_comment");
}

/* Only free functions are in scope. A duplicate is never a tie break. */
static M3Status lookup(const M3Tree *t, const char *name, TSNode *fn) {
  uint32_t i, count = ts_node_named_child_count(t->root);
  int found = 0;
  for (i = 0; i < count; ++i) {
    TSNode item = ts_node_named_child(t->root, i);
    char key[M1_IDENT_CAP];
    if (comment(item)) continue;
    if (!m3_is(item, "function_item") ||
        !m3_name(t->src, m3_field(item, "name"), key)) return M3_SCOPE;
    if (!strcmp(key, name)) {
      if (found) return M3_SCOPE;
      *fn = item;
      found = 1;
    }
  }
  return found ? M3_OK : M3_SCOPE;
}

static int scalar(M1Bytes src, TSNode node, M3Sort *sort) {
  char spelling[6];
  if (!m3_is(node, "primitive_type") ||
      !m3_text(src, node, spelling, sizeof spelling)) return 0;
  if (!strcmp(spelling, "bool")) *sort = M3_TRUTH;
  else if (!strcmp(spelling, "u32")) *sort = M3_WORD;
  else return 0;
  return 1;
}

static M3Status signature(M1Bytes src, TSNode fn, M3Parameter *params, unsigned *arity,
                          M3Sort *result) {
  TSNode list = m3_field(fn, "parameters");
  uint32_t i, count = ts_node_named_child_count(fn);
  if (!m3_is(list, "parameters") || !scalar(src, m3_field(fn, "return_type"), result))
    return M3_TYPE;
  for (i = 0; i < count; ++i) {
    TSNode c = ts_node_named_child(fn, i);
    if (!comment(c) && !m3_is(c, "visibility_modifier") && !m3_is(c, "identifier") &&
        !m3_is(c, "parameters") && !m3_is(c, "primitive_type") && !m3_is(c, "block"))
      return M3_UNSUPPORTED;
  }
  count = ts_node_named_child_count(list);
  *arity = 0;
  for (i = 0; i < count; ++i) {
    TSNode p = ts_node_named_child(list, i), name, type;
    M3Parameter *slot;
    if (comment(p)) continue;
    if (*arity >= 2 || !m3_is(p, "parameter") || ts_node_named_child_count(p) != 2)
      return M3_SCOPE;
    name = m3_field(p, "pattern");
    type = m3_field(p, "type");
    slot = &params[*arity];
    if (!m3_name(src, name, slot->name) || !m3_span(src, name, &slot->decl) ||
        !m3_span(src, type, &slot->type) ||
        (*arity && !strcmp(slot->name, params[0].name))) return M3_SCOPE;
    if (!scalar(src, type, &slot->sort)) return M3_TYPE;
    ++*arity;
  }
  return M3_OK;
}

static int single(TSNode n, TSNode *item) {
  uint32_t i, count;
  unsigned used = 0;
  if (ts_node_is_null(n)) return 0;
  count = ts_node_named_child_count(n);
  for (i = 0; i < count; ++i) {
    TSNode c = ts_node_named_child(n, i);
    if (comment(c)) continue;
    if (used++) return 0;
    *item = c;
  }
  return used == 1;
}

static M3Status resolve_call(const M3Tree *t, M3Site *site) {
  unsigned i, arity;
  TSNode fn = {0};
  M3Parameter params[2];
  M1Span name;
  M3Sort ret;
  M3Status s;
  for (i = 0; i < site->arity; ++i)
    if (!strcmp(site->params[i].name, site->node.callee)) return M3_SCOPE;
  s = lookup(t, site->node.callee, &fn);
  if (s != M3_OK) return s;
  s = signature(t->src, fn, params, &arity, &ret);
  if (s != M3_OK) return s;
  if (ret != M3_WORD || arity != 2 || params[0].sort != M3_WORD ||
      params[1].sort != M3_WORD) return M3_TYPE;
  if (!m3_span(t->src, m3_field(fn, "name"), &name) ||
      !m3_digest(t->src, name, &site->callee)) return M3_TOOL;
  return M3_OK;
}

static M3Status resolve(const M3Tree *t, const char *fn_name, M3Site *site) {
  TSNode fn = {0}, expr = {0};
  M3Sort result;
  M3Role role = M3_TAIL;
  unsigned i;
  M3Status s = lookup(t, fn_name, &fn);
  if (s != M3_OK) return s;
  s = signature(t->src, fn, site->params, &site->arity, &result);
  if (s != M3_OK) return s;
  if (!single(m3_field(fn, "body"), &expr)) return M3_SCOPE;
  if (m3_is(expr, "expression_statement")) {
    TSNode inner = {0};
    if (!single(expr, &inner) || ts_node_end_byte(inner) != ts_node_end_byte(expr))
      return M3_UNSUPPORTED;
    expr = inner;
  }
  if (m3_is(expr, "if_expression")) {
    if (ts_node_is_null(m3_field(expr, "alternative"))) return M3_UNSUPPORTED;
    role = M3_IF;
    expr = m3_field(expr, "condition");
  }
  s = m3_node(t->src, fn, expr, role, &site->node);
  if (s != M3_OK) return s;
  if (role == M3_IF ? site->node.op == M3_CALL :
      (site->node.op == M3_CALL) != (result == M3_WORD)) return M3_TYPE;
  for (i = 0; i < 2; ++i) {
    const M3Atom *a = &site->node.atom[i];
    unsigned j;
    if (a->form != M3_NAME) continue;
    for (j = 0; j < site->arity && strcmp(a->name, site->params[j].name); ++j) {}
    if (j == site->arity || site->params[j].type.end > site->node.expr.start)
      return M3_SCOPE;
    if (site->params[j].sort != a->sort) return M3_TYPE;
    site->slot[i] = j;
  }
  if (!m1_hash(t->src, &site->source) ||
      !m3_digest(t->src, site->node.expr, &site->subtree)) return M3_TOOL;
  return site->node.op == M3_CALL ? resolve_call(t, site) : M3_OK;
}

M3Status m3_locate(M1Bytes src, const char *path, const char *fn, M3Site *site) {
  size_t i;
  M3Tree tree;
  M3Status s;
  if (src.len > M1_SOURCE_CAP) return M3_BUDGET;
  if (!src.data || !site || !m3_path(path) || !m3_ident(fn)) return M3_SCOPE;
  for (i = 0; i < src.len; ++i) {
    unsigned char c = src.data[i];
    if (c >= 127 || (c < 32 && c != '\r' && c != '\n' && c != '\t')) return M3_UNSUPPORTED;
  }
  memset(site, 0, sizeof *site);
  memcpy(site->path.text, path, strlen(path) + 1);
  s = m3_parse(src, &tree);
  if (s != M3_OK) return s;
  s = resolve(&tree, fn, site);
  ts_tree_delete(tree.tree);
  return s;
}
