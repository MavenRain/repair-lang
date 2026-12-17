/* Narrow Rust input boundary. The only editable field is the operator of
   the single comparison in the tail if of the requested free function. */
#include "m1/rust.h"
#include <tree_sitter/api.h>
#include <string.h>

extern const TSLanguage *tree_sitter_rust(void);

enum { TREE_DEPTH = 64, TREE_NODES = 8192, PARSE_TICKS = 4096 };

static const char *read_input(void *payload, uint32_t at, TSPoint point, uint32_t *n) {
  const M1Bytes *src = payload;
  (void)point;
  *n = 0;
  if (at >= src->len) return "";
  *n = (uint32_t)(src->len - at);
  return (const char *)src->data + at;
}

static bool stop_parse(TSParseState *state) {
  unsigned *fuel = state->payload;
  if (*fuel == 0) return true;
  --*fuel;
  return false;
}

static int kind(TSNode node, const char *name) {
  return !ts_node_is_null(node) && !strcmp(ts_node_type(node), name);
}

static TSNode field(TSNode n, const char *name) {
  if (ts_node_is_null(n)) return n;
  return ts_node_child_by_field_name(n, name, (uint32_t)strlen(name));
}

static int span(M1Bytes src, TSNode n, M1Span *s) {
  if (ts_node_is_null(n)) return 0;
  s->start = ts_node_start_byte(n);
  s->end = ts_node_end_byte(n);
  return s->start < s->end && s->end <= src.len;
}

static int copy_text(M1Bytes src, TSNode node, M1Span *s, char *out, size_t cap) {
  size_t n;
  if (!span(src, node, s)) return 0;
  n = s->end - s->start;
  if (n >= cap) return 0;
  memcpy(out, src.data + s->start, n);
  out[n] = 0;
  return 1;
}

static int identifier(const char *s) {
  size_t i;
  for (i = 0; i < M1_IDENT_CAP; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0) return i != 0 && !(i == 1 && s[0] == '_');
    if (c != '_' && !(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z')
        && !(i && c >= '0' && c <= '9')) return 0;
  }
  return 0;
}

static int comment(TSNode n) {
  return kind(n, "line_comment") || kind(n, "block_comment");
}

/* Ignore comments, never search their text. Reject additional statements,
   patterns, captures or parameter modifiers outside the fragment. */
static int children(TSNode n, TSNode *out, uint32_t expected) {
  uint32_t i, used = 0, count;
  if (ts_node_is_null(n)) return 0;
  count = ts_node_named_child_count(n);
  if (count > TREE_NODES) return 0;
  for (i = 0; i < count; ++i) {
    TSNode c = ts_node_named_child(n, i);
    if (comment(c)) continue;
    if (used == expected) return 0;
    out[used++] = c;
  }
  return used == expected;
}

static int word_type(M1Bytes src, TSNode t, M1Span *where, char *text) {
  return kind(t, "primitive_type") && copy_text(src, t, where, text, 4)
      && !strcmp(text, "u32");
}

static int operand(M1Bytes src, TSNode param, TSNode use, M1Operand *out) {
  TSNode parts[2], name = field(param, "pattern");
  char label[M1_IDENT_CAP];
  return kind(param, "parameter") && children(param, parts, 2)
      && kind(name, "identifier") && kind(use, "identifier")
      && copy_text(src, name, &out->param, out->name, sizeof out->name)
      && identifier(out->name)
      && word_type(src, field(param, "type"), &out->type, out->ty)
      && copy_text(src, use, &out->use, label, sizeof label)
      && !strcmp(label, out->name);
}

static int comparison(TSNode n) {
  TSNode op = field(n, "operator");
  return kind(op, "==") || kind(op, "!=") || kind(op, "<") ||
         kind(op, "<=") || kind(op, ">") || kind(op, ">=");
}

/* An iterative, metered walk. Ambiguity includes nested comparison sites. */
static M1Status unique_site(TSNode body, TSNode *site) {
  TSTreeCursor c = ts_tree_cursor_new(body);
  unsigned depth = 0, fuel = TREE_NODES, matches = 0;
  M1Status result = M1_BUDGET;
  while (fuel > 0) {
    TSNode n = ts_tree_cursor_current_node(&c);
    --fuel;
    if (kind(n, "binary_expression") && comparison(n)) {
      *site = n;
      if (++matches > 1) {
        result = M1_OVERLAP;
        break;
      }
    }
    if (ts_tree_cursor_goto_first_child(&c)) {
      if (++depth > TREE_DEPTH) break;
      continue;
    }
    while (!ts_tree_cursor_goto_next_sibling(&c)) {
      if (!depth) {
        result = matches == 1 ? M1_OK : M1_SCOPE;
        goto done;
      }
      if (!ts_tree_cursor_goto_parent(&c)) {
        result = M1_TOOL;
        goto done;
      }
      --depth;
    }
  }
done:
  ts_tree_cursor_delete(&c);
  return result;
}

static M1Status resolve(M1Bytes src, TSNode fn, M1Site *s) {
  TSNode params[2], body = field(fn, "body"), tail, expr = {0}, op;
  M1Status status;
  M1Span ret;
  char result[4];
  if (!span(src, fn, &s->decl) || !kind(body, "block") ||
      !word_type(src, field(fn, "return_type"), &ret, result) ||
      !children(field(fn, "parameters"), params, 2) ||
      !ts_node_is_null(field(fn, "type_parameters"))) return M1_UNSUPPORTED;
  status = unique_site(body, &expr);
  if (status != M1_OK) return status;
  if (!children(body, &tail, 1)) return M1_SCOPE;
  if (kind(tail, "expression_statement")) {
    TSNode inner;
    if (!children(tail, &inner, 1) || ts_node_end_byte(tail) != ts_node_end_byte(inner))
      return M1_UNSUPPORTED;
    tail = inner;
  }
  if (!kind(tail, "if_expression") || !ts_node_eq(expr, field(tail, "condition")) ||
      ts_node_is_null(field(tail, "alternative"))) return M1_SCOPE;
  op = field(expr, "operator");
  if (!span(src, expr, &s->expression) ||
      !copy_text(src, op, &s->token, s->op, sizeof s->op) ||
      !kind(op, s->op)) return M1_SYNTAX;
  if (!operand(src, params[0], field(expr, "left"), &s->left) ||
      !operand(src, params[1], field(expr, "right"), &s->right) ||
      !strcmp(s->left.name, s->right.name)) return M1_MISMATCH;
  if (s->decl.start > s->left.param.start || s->left.type.end > s->right.param.start ||
      s->right.type.end > s->expression.start || s->expression.start != s->left.use.start ||
      s->left.use.end > s->token.start || s->token.end > s->right.use.start ||
      s->right.use.end != s->expression.end || s->expression.end > s->decl.end)
    return M1_MISMATCH;
  memcpy(s->kind, "binary_expression", sizeof "binary_expression");
  return M1_OK;
}

static M1Status select_function(M1Bytes src, TSNode root, M1Site *site) {
  TSNode fn = {0};
  uint32_t i, count;
  if (!kind(root, "source_file") || ts_node_has_error(root) ||
      ts_node_end_byte(root) != src.len) return M1_SYNTAX;
  count = ts_node_named_child_count(root);
  if (count > TREE_NODES) return M1_BUDGET;
  for (i = 0; i < count; ++i) {
    TSNode node = ts_node_named_child(root, i);
    M1Span range;
    char name[M1_IDENT_CAP];
    if (comment(node)) continue;
    if (!kind(node, "function_item") ||
        !copy_text(src, field(node, "name"), &range, name, sizeof name) ||
        !identifier(name)) return M1_UNSUPPORTED;
    if (strcmp(name, site->function)) continue;
    if (!ts_node_is_null(fn)) return M1_SCOPE;
    fn = node;
  }
  if (ts_node_is_null(fn)) return M1_SCOPE;
  return resolve(src, fn, site);
}

/* Frame the two byte blocks independently. Moving a byte from one block to
   the other cannot yield the same preimage. Wire lengths fit two octets. */
static int block(Sha256 *h, const unsigned char *bytes, size_t n) {
  unsigned char size[2];
  if (n > M1_SOURCE_CAP || n > UINT16_MAX) return 0;
  size[0] = (unsigned char)(n >> 8);
  size[1] = (unsigned char)(n & 255u);
  return sha_update(h, size, sizeof size) && sha_update(h, bytes, n);
}

static int pin(M1Bytes src, M1Site *s) {
  Sha256 h;
  M1Bytes subtree;
  subtree.data = src.data + s->expression.start;
  subtree.len = s->expression.end - s->expression.start;
  sha_init(&h);
  if (!m1_hash(src, &s->source) || !m1_hash(subtree, &s->subtree) ||
      !sha_update(&h, "repair/m1/blocks", sizeof "repair/m1/blocks") ||
      !block(&h, src.data, s->token.start) ||
      !block(&h, src.data + s->token.end, src.len - s->token.end)) return 0;
  sha_finish(&h, &s->blocks);
  return 1;
}

M1Status m1_discover(M1Bytes src, const char *file, const char *function, M1Site *out) {
  TSParser *parser;
  TSTree *tree;
  TSInput input = {&src, read_input, TSInputEncodingUTF8, NULL};
  unsigned fuel = PARSE_TICKS;
  TSParseOptions opts = {&fuel, stop_parse};
  M1Status status;
  M1Site s;
  size_t i;
  if (src.len > M1_SOURCE_CAP) return M1_BUDGET;
  if (!src.data || !src.len || !file || strcmp(file, "counter.rs") ||
      !function || !identifier(function) || !out) return M1_SCOPE;
  for (i = 0; i < src.len; ++i)
    if (src.data[i] >= 127 || (src.data[i] < 32 && src.data[i] != '\t' &&
        src.data[i] != '\r' && src.data[i] != '\n')) return M1_UNSUPPORTED;
  memset(&s, 0, sizeof s);
  memcpy(s.file, "counter.rs", sizeof "counter.rs");
  memcpy(s.function, function, strlen(function) + 1u);
  parser = ts_parser_new();
  if (!parser) return M1_TOOL;
  if (!ts_parser_set_language(parser, tree_sitter_rust())) {
    ts_parser_delete(parser);
    return M1_TOOL;
  }
  tree = ts_parser_parse_with_options(parser, NULL, input, opts);
  status = !tree ? (fuel ? M1_TOOL : M1_BUDGET) :
           select_function(src, ts_tree_root_node(tree), &s);
  if (tree) ts_tree_delete(tree);
  ts_parser_delete(parser);
  if (status != M1_OK) return status;
  if (!pin(src, &s)) return M1_TOOL;
  *out = s;
  return M1_OK;
}
