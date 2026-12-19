/* Syntax only. Rust type checking remains an external observation. */
#include "m3/internal.h"
#include <string.h>

extern const TSLanguage *tree_sitter_rust(void);
enum { MAX_TICKS = 65536, MAX_DEPTH = 96, MAX_NODES = 65536 };

static const char *read_source(void *payload, uint32_t at, TSPoint point, uint32_t *n) {
  const M1Bytes *s = payload;
  (void)point;
  *n = 0;
  if (at >= s->len) return "";
  *n = (uint32_t)(s->len - at);
  return (const char *)s->data + at;
}

static bool stop(TSParseState *state) {
  unsigned *budget = state->payload;
  if (!*budget) return true;
  --*budget;
  return false;
}

int m3_is(TSNode n, const char *kind) {
  return !ts_node_is_null(n) && !strcmp(ts_node_type(n), kind);
}

TSNode m3_field(TSNode n, const char *key) {
  if (ts_node_is_null(n)) return n;
  return ts_node_child_by_field_name(n, key, (uint32_t)strlen(key));
}

int m3_span(M1Bytes src, TSNode n, M1Span *s) {
  if (ts_node_is_null(n)) return 0;
  s->start = ts_node_start_byte(n);
  s->end = ts_node_end_byte(n);
  return s->start < s->end && s->end <= src.len;
}

int m3_text(M1Bytes src, TSNode n, char *out, size_t cap) {
  M1Span s;
  size_t len;
  if (!m3_span(src, n, &s) || (len = s.end - s.start) >= cap) return 0;
  memcpy(out, src.data + s.start, len);
  out[len] = 0;
  return 1;
}

int m3_name(M1Bytes src, TSNode n, char *out) {
  return m3_is(n, "identifier") && m3_text(src, n, out, M1_IDENT_CAP) &&
         m3_ident(out);
}

static M3Status bounded(TSNode n, unsigned depth, unsigned *left) {
  uint32_t i, count;
  if (ts_node_is_null(n) || ts_node_is_missing(n)) return M3_SYNTAX;
  if (!depth || !*left) return M3_BUDGET;
  --*left;
  count = ts_node_child_count(n);
  if (count > *left) return M3_BUDGET;
  for (i = 0; i < count; ++i) {
    M3Status status = bounded(ts_node_child(n, i), depth - 1, left);
    if (status != M3_OK) return status;
  }
  return M3_OK;
}

M3Status m3_parse(M1Bytes src, M3Tree *out) {
  TSInput input = {&src, read_source, TSInputEncodingUTF8, NULL};
  unsigned fuel = MAX_TICKS, left = MAX_NODES;
  TSParseOptions opts = {&fuel, stop};
  TSParser *parser;
  M3Status status;
  if (src.len > M3_BLOB) return M3_BUDGET;
  if (!src.data || !src.len || memchr(src.data, 0, src.len)) return M3_SYNTAX;
  parser = ts_parser_new();
  if (!parser) return M3_TOOL;
  if (!ts_parser_set_language(parser, tree_sitter_rust())) {
    ts_parser_delete(parser);
    return M3_TOOL;
  }
  out->src = src;
  out->tree = ts_parser_parse_with_options(parser, NULL, input, opts);
  ts_parser_delete(parser);
  if (!out->tree) return fuel ? M3_TOOL : M3_BUDGET;
  out->root = ts_tree_root_node(out->tree);
  status = !m3_is(out->root, "source_file") || ts_node_has_error(out->root) ||
           ts_node_end_byte(out->root) != src.len ? M3_SYNTAX :
           bounded(out->root, MAX_DEPTH, &left);
  if (status != M3_OK) ts_tree_delete(out->tree);
  return status;
}

const char *m3_role(M3Role role) {
  switch (role) {
    case M3_IF: return "if";
    case M3_WHILE: return "while";
    case M3_TAIL: return "tail";
  }
  return "?";
}

const char *m3_token(M3Op op) {
  switch (op) {
    case M3_LT: return "<";
    case M3_LE: return "<=";
    case M3_GT: return ">";
    case M3_GE: return ">=";
    case M3_EQ: return "==";
    case M3_NE: return "!=";
    case M3_AND: return "&&";
    case M3_OR: return "||";
    case M3_CALL: return "call";
  }
  return "?";
}

static M3Status atom(M1Bytes src, TSNode n, M3Sort sort, M3Atom *out) {
  M1Bytes value;
  if (!m3_span(src, n, &out->use)) return M3_SYNTAX;
  out->sort = sort;
  if (m3_name(src, n, out->name)) {
    out->form = M3_NAME;
    return M3_OK;
  }
  out->form = M3_LITERAL;
  value.data = src.data + out->use.start;
  value.len = out->use.end - out->use.start;
  if (m3_is(n, "integer_literal"))
    return sort == M3_WORD && m3_number(value, &out->value) ? M3_OK : M3_TYPE;
  if (m3_is(n, "boolean_literal")) {
    if (sort != M3_TRUTH) return M3_TYPE;
    out->value = value.len == 4;
    return M3_OK;
  }
  return M3_UNSUPPORTED;
}

M3Status m3_node(M1Bytes src, TSNode fn, TSNode expr, M3Role role, M3Node *out) {
  TSNode left, right, token;
  M3Sort sort;
  M3Status s;
  memset(out, 0, sizeof *out);
  out->role = role;
  if (!m3_name(src, m3_field(fn, "name"), out->function) ||
      !m3_span(src, fn, &out->decl) || !m3_span(src, expr, &out->expr))
    return M3_UNSUPPORTED;
  if (m3_is(expr, "call_expression")) {
    TSNode args = m3_field(expr, "arguments");
    token = m3_field(expr, "function");
    if (!m3_name(src, token, out->callee) || !m3_is(args, "arguments") ||
        ts_node_named_child_count(args) != 2) return M3_UNSUPPORTED;
    out->op = M3_CALL;
    left = ts_node_named_child(args, 0);
    right = ts_node_named_child(args, 1);
  } else if (m3_is(expr, "binary_expression")) {
    char op[3];
    unsigned i;
    token = m3_field(expr, "operator");
    if (!m3_text(src, token, op, sizeof op)) return M3_UNSUPPORTED;
    for (i = M3_LT; i < M3_CALL; ++i)
      if (!strcmp(op, m3_token((M3Op)i))) break;
    if (i == M3_CALL) return M3_UNSUPPORTED;
    out->op = (M3Op)i;
    left = m3_field(expr, "left");
    right = m3_field(expr, "right");
  } else return M3_UNSUPPORTED;
  if (!m3_span(src, token, &out->token)) return M3_SYNTAX;
  sort = out->op == M3_AND || out->op == M3_OR ? M3_TRUTH : M3_WORD;
  s = atom(src, left, sort, &out->atom[0]);
  if (s != M3_OK) return s;
  s = atom(src, right, sort, &out->atom[1]);
  if (s != M3_OK) return s;
  if (out->op < M3_AND && out->atom[0].form == M3_LITERAL &&
      out->atom[1].form == M3_LITERAL) {
    if (out->atom[0].value > INT32_MAX || out->atom[1].value > INT32_MAX) return M3_TYPE;
    out->atom[0].form = out->atom[1].form = M3_DEFAULT;
    out->atom[0].sort = out->atom[1].sort = M3_I32;
  }
  return M3_OK;
}
