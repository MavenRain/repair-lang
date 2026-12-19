/* Earlier examples can use wider unsigned types and local bindings.
   Check available declarations. Never claim the type of an arbitrary
   initializer. Unknown initializers leave the operand guard to the site. */
#include "m3/internal.h"
#include <string.h>

typedef struct { char name[8]; } Primitive;

static int compatible(M1Bytes src, TSNode type, M3Sort sort, Primitive *declared) {
  char *key = declared->name;
  if (!m3_is(type, "primitive_type") ||
      !m3_text(src, type, key, sizeof declared->name)) return 0;
  if (sort == M3_TRUTH) return !strcmp(key, "bool");
  return !strcmp(key, "u8") || !strcmp(key, "u16") || !strcmp(key, "u32") ||
         !strcmp(key, "u64") || !strcmp(key, "u128") || !strcmp(key, "usize");
}

static int named(M1Bytes src, TSNode n, const M3Atom *a) {
  char name[M1_IDENT_CAP];
  return m3_name(src, n, name) && !strcmp(name, a->name);
}

/* A simple local or the single binding of a let Some(x) pattern. */
static int local(M1Bytes src, TSNode pattern, const M3Atom *a) {
  char name[M1_IDENT_CAP];
  if (named(src, pattern, a)) return 1;
  return m3_is(pattern, "tuple_struct_pattern") && ts_node_named_child_count(pattern) == 2 &&
         m3_name(src, ts_node_named_child(pattern, 0), name) && !strcmp(name, "Some") &&
         named(src, ts_node_named_child(pattern, 1), a);
}

/* Do not look through a pattern we cannot resolve and use a hidden
   parameter by mistake. Traversal is bounded by the checked tree. */
static int mentions(M1Bytes src, TSNode n, const M3Atom *a) {
  uint32_t i, count;
  if (ts_node_is_null(n)) return 0;
  if (named(src, n, a)) return 1;
  count = ts_node_named_child_count(n);
  for (i = 0; i < count; ++i)
    if (mentions(src, ts_node_named_child(n, i), a)) return 1;
  return 0;
}

static int conditional(M1Bytes src, TSNode n, const M3Atom *a) {
  uint32_t i, count;
  if (m3_is(n, "let_condition")) return mentions(src, m3_field(n, "pattern"), a);
  if (!m3_is(n, "let_chain")) return 0;
  count = ts_node_named_child_count(n);
  for (i = 0; i < count; ++i)
    if (conditional(src, ts_node_named_child(n, i), a)) return 1;
  return 0;
}

static int initializer(M1Bytes src, TSNode decl, M3Sort sort, Primitive *declared) {
  TSNode type = m3_field(decl, "type"), v = m3_field(decl, "value");
  if (!ts_node_is_null(type) && !compatible(src, type, sort, declared)) return 0;
  if (m3_is(v, "boolean_literal")) return sort == M3_TRUTH;
  if (m3_is(v, "integer_literal")) return sort == M3_WORD;
  return !ts_node_is_null(v) && !m3_is(v, "string_literal") &&
         !m3_is(v, "char_literal") && !m3_is(v, "float_literal") &&
         !m3_is(v, "array_expression") && !m3_is(v, "tuple_expression");
}

static int visible(M1Bytes src, TSNode fn, TSNode expr, const M3Atom *a,
                   Primitive *declared) {
  TSNode cursor = expr, list = m3_field(fn, "parameters");
  uint32_t i, count;
  if (a->form != M3_NAME) return 1;
  while (!ts_node_is_null(cursor) && !ts_node_eq(cursor, fn)) {
    TSNode parent = ts_node_parent(cursor);
    if (m3_is(parent, "block")) {
      TSNode prev = ts_node_prev_named_sibling(cursor);
      while (!ts_node_is_null(prev)) {
        if (m3_is(prev, "let_declaration")) {
          TSNode pattern = m3_field(prev, "pattern");
          if (local(src, pattern, a)) return initializer(src, prev, a->sort, declared);
          if (mentions(src, pattern, a)) return 0;
        }
        prev = ts_node_prev_named_sibling(prev);
      }
    }
    if ((m3_is(parent, "if_expression") || m3_is(parent, "while_expression")) &&
        conditional(src, m3_field(parent, "condition"), a)) return 0;
    if (m3_is(parent, "closure_expression") || m3_is(parent, "match_arm") ||
        m3_is(parent, "for_expression")) return 0;
    cursor = parent;
  }
  if (!m3_is(list, "parameters")) return 0;
  count = ts_node_named_child_count(list);
  for (i = 0; i < count; ++i) {
    TSNode p = ts_node_named_child(list, i);
    if (m3_is(p, "parameter") && named(src, m3_field(p, "pattern"), a))
      return compatible(src, m3_field(p, "type"), a->sort, declared);
  }
  return 0;
}

static int part(Sha256 *h, M1Bytes src, TSNode node) {
  M1Span s;
  if (!m3_span(src, node, &s)) return 0;
  return sha_update(h, src.data + s.start, s.end - s.start) && sha_update(h, "", 1);
}

int m3_resolved(M1Bytes src, TSNode fn, TSNode expr, M3Historical *site) {
  TSNode n;
  Sha256 h;
  Primitive left = {{0}}, right = {{0}};
  if (!visible(src, fn, expr, &site->node.atom[0], &left) ||
      !visible(src, fn, expr, &site->node.atom[1], &right) ||
      (left.name[0] && right.name[0] && strcmp(left.name, right.name))) return 0;
  sha_init(&h);
  for (n = ts_node_parent(fn); !ts_node_is_null(n); n = ts_node_parent(n)) {
    if (m3_is(n, "impl_item")) {
      TSNode trait = m3_field(n, "trait");
      if (!sha_update(&h, "impl", 5) || !part(&h, src, m3_field(n, "type")) ||
          (!ts_node_is_null(trait) && !part(&h, src, trait))) return 0;
    } else if (m3_is(n, "mod_item") || m3_is(n, "trait_item") || m3_is(n, "function_item")) {
      const char *kind = ts_node_type(n);
      if (!sha_update(&h, kind, strlen(kind)+1) || !part(&h, src, m3_field(n, "name"))) return 0;
    }
  }
  sha_finish(&h, &site->owner);
  return 1;
}
