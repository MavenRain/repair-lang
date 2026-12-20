/* The graph check identifies the two direct leaf calls. This adapter
   authorizes only the tail operator of their free function declarations. */
#include "m6/m6.h"
#include <tree_sitter/api.h>

extern const TSLanguage *tree_sitter_rust(void);

static const char *input(void *data, uint32_t at, TSPoint pt, uint32_t *n) {
  const M1Bytes *src = data;
  (void)pt;
  *n = 0;
  if (at >= src->len) return "";
  *n = (uint32_t)(src->len - at);
  return (const char *)src->data + at;
}

static bool stop(TSParseState *state) {
  unsigned *fuel = state->payload;
  if (!*fuel) return true;
  --*fuel;
  return false;
}

static int kind(TSNode n, const char *name) {
  return !ts_node_is_null(n) && !strcmp(ts_node_type(n), name);
}

static TSNode field(TSNode n, const char *name) {
  if (ts_node_is_null(n)) return n;
  return ts_node_child_by_field_name(n, name, (uint32_t)strlen(name));
}

static int span(TSNode n, M1Span *s) {
  if (ts_node_is_null(n)) return 0;
  s->start = ts_node_start_byte(n);
  s->end = ts_node_end_byte(n);
  return s->start < s->end;
}

static int spelling(M1Bytes src, TSNode n, const char *s) {
  M1Span range;
  return span(n, &range) && range.end <= src.len &&
         range.end - range.start == strlen(s) &&
         !memcmp(src.data + range.start, s, strlen(s));
}

static int argument(M1Bytes src, TSNode p, TSNode use, Argument *arg) {
  TSNode name = field(p, "pattern"), type = field(p, "type");
  return kind(p, "parameter") && ts_node_named_child_count(p) == 2 &&
         kind(name, "identifier") && kind(use, "identifier") &&
         kind(type, "primitive_type") && spelling(src, type, "u32") &&
         span(name, &arg->binding) && span(type, &arg->annotation) &&
         span(use, &arg->use);
}

static M1Status resolve(M1Bytes src, TSNode fn, GuardSite *site) {
  TSNode params = field(fn, "parameters"), ret = field(fn, "return_type");
  TSNode body = field(fn, "body"), expr, op;
  char token[3];
  size_t n;
  if (!kind(params, "parameters") || ts_node_named_child_count(params) != 2 ||
      !kind(ret, "primitive_type") || !spelling(src, ret, "bool") ||
      !kind(body, "block") || ts_node_named_child_count(body) != 1 ||
      !ts_node_is_null(field(fn, "type_parameters")) ||
      ts_node_named_child_count(fn) != 4) return M1_UNSUPPORTED;
  expr = ts_node_named_child(body, 0);
  op = field(expr, "operator");
  if (!kind(expr, "binary_expression") || ts_node_child_count(expr) != 3 ||
      !span(fn, &site->decl) || !span(field(fn, "name"), &site->selection) ||
      !span(expr, &site->tree) || !span(op, &site->token) ||
      !argument(src, ts_node_named_child(params, 0), field(expr, "left"), &site->left) ||
      !argument(src, ts_node_named_child(params, 1), field(expr, "right"), &site->right))
    return M1_SCOPE;
  site->condition = site->tree;
  n = site->token.end - site->token.start;
  if (site->token.end > src.len || n >= sizeof token) return M1_UNSUPPORTED;
  memcpy(token, src.data + site->token.start, n);
  token[n] = 0;
  return guard_at(token, &site->op) ? M1_OK : M1_UNSUPPORTED;
}

static M1Status functions(M1Bytes src, TSNode root, GuardSite *sites) {
  uint32_t i, count;
  unsigned seen[2] = {0, 0}, route = 0;
  if (!kind(root, "source_file") || ts_node_has_error(root)) return M1_SYNTAX;
  count = ts_node_named_child_count(root);
  for (i = 0; i < count; ++i) {
    TSNode item = ts_node_named_child(root, i), name;
    unsigned which;
    M1Status status;
    if (kind(item, "line_comment") || kind(item, "block_comment")) continue;
    if (!kind(item, "function_item")) return M1_UNSUPPORTED;
    name = field(item, "name");
    if (!kind(name, "identifier")) return M1_SCOPE;
    if (spelling(src, name, "route")) {
      ++route;
      continue;
    }
    if (spelling(src, name, "initial")) which = 0;
    else if (spelling(src, name, "further")) which = 1;
    else continue;
    if (++seen[which] != 1) return M1_SCOPE;
    status = resolve(src, item, &sites[which]);
    if (status != M1_OK) return status;
  }
  return seen[0] == 1 && seen[1] == 1 && route == 1 ? M1_OK : M1_SCOPE;
}

M1Status rust_sites(M1Bytes src, GuardSite *sites) {
  TSParser *parser;
  TSTree *tree;
  TSInput in = {&src, input, TSInputEncodingUTF8, NULL};
  unsigned fuel = 4096;
  TSParseOptions opts = {&fuel, stop};
  M1Status status = M1_TOOL;
  if (!src.data || !src.len || !sites) return M1_SCOPE;
  if (src.len > M1_SOURCE_CAP) return M1_BUDGET;
  parser = ts_parser_new();
  if (!parser) return M1_TOOL;
  if (ts_parser_set_language(parser, tree_sitter_rust())) {
    tree = ts_parser_parse_with_options(parser, NULL, in, opts);
    if (tree) {
      status = functions(src, ts_tree_root_node(tree), sites);
      ts_tree_delete(tree);
    } else if (!fuel) status = M1_BUDGET;
  }
  ts_parser_delete(parser);
  return status;
}
