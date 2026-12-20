/* Specialize checked entries at neutral scalar arguments. All recursion,
   data construction and proofs must reduce before the target boundary.
   The remaining program is an acyclic sequence of local assignments
   and two-arm conditionals. No entry needs a heap or another call. */
#include "front/lower.h"
#include "front/check.h"
#include "notrap.h"

#include <string.h>

#define TERM_DEPTH_MAX 128u
#define IR_NODES_MAX 32768u

typedef struct {
  Machine *m;
  uint32_t params;
  uint32_t locals;
  uint32_t nodes;
} Lower;

typedef struct {
  IrBlock block;
  const IrStmt **storage;
  size_t capacity;
  uint32_t depth;
} Block;

/* A proof variable exists only in the success arm of its matching test.
   The one or two operands are evaluated before the branch and retained
   in the same immutable locals that the arithmetic instruction uses. */
typedef struct Guard Guard;
struct Guard {
  const Guard *outer;
  const Value *proof;
  const Value *test;
  const IrExpr *x;
  const IrExpr *y;
};

static const IrExpr *refuse(Lower *l, const char *code, const char *reason) {
  diag_fail(l->m->diag, code, l->m->def, "%s", reason);
  return NULL;
}

static void *space(Lower *l, size_t n) {
  void *p;
  if (l->nodes >= IR_NODES_MAX) {
    refuse(l, "REFUSE_BUDGET", "entry exceeds the IR size bound");
    return NULL;
  }
  l->nodes++;
  p = arena_alloc(l->m->arena, n);
  if (p == NULL)
    refuse(l, "OOM", "out of space during lowering");
  return p;
}

static const IrExpr *literal(Lower *l, uint64_t n) {
  IrExpr *e = space(l, sizeof *e);
  if (e != NULL) {
    e->kind = IR_EXPR_CONST;
    e->value = n;
  }
  return e;
}

static const IrExpr *local(Lower *l, uint32_t n) {
  IrExpr *e = space(l, sizeof *e);
  if (e != NULL) {
    e->kind = IR_EXPR_LOCAL;
    e->local = n;
  }
  return e;
}

static const IrExpr *fresh(Lower *l) {
  if (l->locals >= WASM_LOCALS_MAX)
    return refuse(l, "REFUSE_BUDGET", "entry exceeds the local bound");
  return local(l, l->locals++);
}

static IrStmt *append(Lower *l, Block *dst, IrStmtKind kind, const IrExpr *expr) {
  IrStmt *stmt;
  if (expr == NULL)
    return NULL;
  if (dst->block.count == dst->capacity) {
    size_t next = dst->capacity == 0 ? 8u : 2u * dst->capacity;
    const IrStmt **items = space(l, next * sizeof *items);
    if (items == NULL)
      return NULL;
    if (dst->block.count != 0)
      memcpy(items, dst->block.items, dst->block.count * sizeof *items);
    dst->storage = items;
    dst->block.items = items;
    dst->capacity = next;
  }
  stmt = space(l, sizeof *stmt);
  if (stmt != NULL) {
    stmt->kind = kind;
    stmt->expr = expr;
    dst->storage[dst->block.count++] = stmt;
  }
  return stmt;
}

static int assign(Lower *l, Block *b, const IrExpr *out, const IrExpr *e) {
  IrStmt *stmt;
  if (out == NULL || e == NULL)
    return 0;
  stmt = append(l, b, IR_STMT_SET, e);
  if (stmt == NULL)
    return 0;
  stmt->local = out->local;
  return 1;
}

static const IrExpr *binary(Lower *l, Block *dst, IrOp op, const IrExpr *x, const IrExpr *y) {
  IrExpr *e;
  const IrExpr *out;
  if (x == NULL || y == NULL)
    return NULL;
  if ((op == IR_OP_DIV || op == IR_OP_MOD) && y->kind == IR_EXPR_CONST && y->value == 0)
    return refuse(l, "REFUSE_PARTIAL", "division needs a nonzero right operand");
  e = space(l, sizeof *e);
  if (e == NULL)
    return NULL;
  e->kind = IR_EXPR_BINARY;
  e->op = op;
  e->left = x;
  e->right = y;
  out = fresh(l);
  return assign(l, dst, out, e) ? out : NULL;
}

static const IrExpr *merge(Lower *l, Block *dst, const IrExpr *test, Block *yes, const IrExpr *y,
                           Block *no, const IrExpr *n) {
  IrStmt *stmt;
  const IrExpr *out;
  if (test == NULL || y == NULL || n == NULL)
    return NULL;
  out = fresh(l);
  if (!assign(l, yes, out, y) || !assign(l, no, out, n))
    return NULL;
  stmt = append(l, dst, IR_STMT_IF, test);
  if (stmt == NULL)
    return NULL;
  stmt->body = yes->block;
  stmt->otherwise = no->block;
  return out;
}

static const IrExpr *checked(Lower *l, Block *dst, const Guard *g) {
  const IrExpr *zero, *max, *room;
  if (g->test->op == OP_NONZERO_OF)
    return g->x;
  max = literal(l, UINT64_MAX);
  if (g->test->op == OP_ADD_FITS_OF) {
    room = binary(l, dst, IR_OP_SUB, max, g->x);
    return binary(l, dst, IR_OP_LE, g->y, room);
  } else {
    Block yes = {0}, no = {0};
    const IrExpr *fits;
    yes.depth = no.depth = dst->depth + 1u;
    if (g->x->kind == IR_EXPR_CONST && g->x->value == 0)
      return literal(l, 1);
    zero = binary(l, dst, IR_OP_EQ, g->x, literal(l, 0));
    room = binary(l, &no, IR_OP_DIV, max, g->x);
    fits = binary(l, &no, IR_OP_LE, g->y, room);
    return merge(l, dst, zero, &yes, literal(l, 1), &no, fits);
  }
}

static const IrExpr *lower(Lower *l, Block *dst, const Guard *scope, const Value *v, uint32_t depth);

static const IrExpr *choice(Lower *l, Block *dst, const Guard *scope, const Value *v, uint32_t depth) {
  const Value *const *a = v->args;
  Block yes = {0}, no = {0};
  const IrExpr *test, *y, *n;
  if (dst->depth >= WASM_CONTROL_MAX)
    return refuse(l, "REFUSE_BUDGET", "branch nesting exceeds the control stack bound");
  yes.depth = no.depth = dst->depth + 1u;
  if (v->op == OP_FLAG_IF) {
    test = lower(l, dst, scope, a[0], depth);
    y = lower(l, &yes, scope, a[1], depth);
    n = lower(l, &no, scope, a[2], depth);
  } else {
    Guard arm;
    const Value *success;
    arm.outer = scope;
    arm.test = a[2];
    if (arm.test->kind != VAL_STUCK || (arm.test->op != OP_ADD_FITS_OF &&
        arm.test->op != OP_MUL_FITS_OF && arm.test->op != OP_NONZERO_OF))
      return refuse(l, "REFUSE_TARGET", "the residual option has no scalar test");
    arm.x = lower(l, dst, scope, arm.test->args[0], depth);
    arm.y = arm.test->op == OP_NONZERO_OF ? NULL : lower(l, dst, scope, arm.test->args[1], depth);
    if (l->m->diag->set)
      return NULL;
    test = checked(l, dst, &arm);
    arm.proof = val_var(l->m, ENTRY_PARAMS_MAX + dst->depth);
    success = apply_value(l->m, a[1], arm.proof);
    y = lower(l, &yes, &arm, success, depth);
    n = lower(l, &no, scope, a[0], depth);
  }
  return merge(l, dst, test, &yes, y, &no, n);
}

static const Guard *guard_for(const Guard *scope, const Value *proof, Op test) {
  const Guard *p;
  for (p = scope; p != NULL; p = p->outer)
    if (p->proof == proof && p->test->op == test)
      return p;
  return NULL;
}

static const IrExpr *divisor(Lower *l, const Guard *scope, const Value *d) {
  const Guard *g;
  if (d->kind == VAL_NAT && d->nat != 0)
    return literal(l, d->nat);
  g = guard_for(scope, d, OP_NONZERO_OF);
  return g != NULL ? g->x : refuse(l, "REFUSE_PARTIAL", "no matching nonzero test dominates this use");
}

static const IrExpr *lower(Lower *l, Block *dst, const Guard *scope, const Value *v, uint32_t depth) {
  const Value *const *a;
  const IrExpr *x, *y;
  if (l->m->diag->set)
    return NULL;
  if (v == NULL)
    return refuse(l, "REFUSE_TARGET", "no checked value for this entry");
  if (depth >= TERM_DEPTH_MAX)
    return refuse(l, "REFUSE_BUDGET", "the residual term exceeds the lowering stack bound");
  if (v->kind == VAL_NAT)
    return literal(l, v->nat);
  if (val_is(v, OP_FLAG_YES) || val_is(v, OP_FLAG_NO))
    return literal(l, val_is(v, OP_FLAG_YES) ? 1u : 0u);
  if (v->kind == VAL_VAR && v->nat < l->params)
    return local(l, (uint32_t)v->nat);
  if (v->kind != VAL_STUCK)
    return refuse(l, "REFUSE_TARGET", "an entry did not reduce to a bounded scalar expression");
  a = v->args;
  if (v->op == OP_FLAG_IF || v->op == OP_OPTION_ELIM)
    return choice(l, dst, scope, v, depth + 1u);
  if (v->op == OP_NONZERO_VALUE)
    return divisor(l, scope, a[0]);
  if (v->op == OP_NAT_ADD || v->op == OP_NAT_MUL) {
    int add = v->op == OP_NAT_ADD;
    const Guard *g = guard_for(scope, a[2], add ? OP_ADD_FITS_OF : OP_MUL_FITS_OF);
    uint32_t level = ENTRY_PARAMS_MAX + dst->depth;
    if (g == NULL || !conv_values(l->m, level, g->test->args[0], a[0]) ||
        !conv_values(l->m, level, g->test->args[1], a[1]))
      return refuse(l, "REFUSE_TRAP", "no matching fit test dominates this operation");
    return binary(l, dst, add ? IR_OP_ADD : IR_OP_MUL, g->x, g->y);
  }
  if (v->op == OP_NAT_DIV || v->op == OP_NAT_MOD) {
    y = divisor(l, scope, a[1]);
    x = lower(l, dst, scope, a[0], depth + 1u);
    return binary(l, dst, v->op == OP_NAT_DIV ? IR_OP_DIV : IR_OP_MOD, x, y);
  }
  if (v->op == OP_NAT_SUB || v->op == OP_NAT_EQ || v->op == OP_NAT_LE) {
    x = lower(l, dst, scope, a[0], depth + 1u);
    y = lower(l, dst, scope, a[1], depth + 1u);
    return binary(l, dst, v->op == OP_NAT_SUB ? IR_OP_SUB :
                  v->op == OP_NAT_EQ ? IR_OP_EQ : IR_OP_LE, x, y);
  }
  return refuse(l, "REFUSE_TARGET", "unsupported residual computation at the scalar boundary");
}

static int specialize(Machine *m, uint32_t index, const Entry *sig, IrFunc *fn) {
  Lower l = {0};
  Block block = {0};
  const Value *v;
  const IrExpr *result;
  IrScalar *params;
  uint32_t j;
  l.m = m;
  l.locals = l.params = sig->param_count;
  params = space(&l, ((size_t)l.params + 1u) * sizeof *params);
  if (params == NULL)
    return 0;
  v = def_value(m, index);
  for (j = 0; j < l.params && v != NULL; j++) {
    params[j] = sig->param_flag[j] ? IR_SCALAR_FLAG : IR_SCALAR_NAT;
    v = apply_value(m, v, val_var(m, j));
  }
  result = lower(&l, &block, NULL, v, 0);
  if (result == NULL || append(&l, &block, IR_STMT_RETURN, result) == NULL)
    return 0;
  fn->name = m->defs[index].name;
  fn->params = params;
  fn->param_count = l.params;
  fn->result = sig->result_flag ? IR_SCALAR_FLAG : IR_SCALAR_NAT;
  fn->body = block.block;
  fn->local_count = l.locals;
  fn->heap_words = 0;
  return !m->diag->set;
}

static int lower_fail(Machine *m, const DefInfo *def) {
  if (m->diag->set && !m->diag->line) {
    m->diag->line = def->line;
    m->diag->col = def->col;
  }
  return 0;
}

int lower_program(Machine *m, IrProgram *prog) {
  uint32_t i;
  size_t n = 0;
  IrFunc *funcs = arena_alloc(m->arena, WASM_FUNCTIONS_MAX * sizeof *funcs);
  if (funcs == NULL)
    return diag_fail(m->diag, "OOM", m->def, "no space for exports");
  for (i = 0; i < m->def_count; i++) {
    Entry sig;
    if (m->defs[i].origin != ORIGIN_PROGRAM || m->defs[i].law_only)
      continue;
    m->def = m->defs[i].name;
    if (!entry_of(m, m->defs[i].type, &sig)) {
      if (m->diag->set)
        return lower_fail(m, &m->defs[i]);
      continue;
    }
    if (n >= WASM_FUNCTIONS_MAX || strlen(m->def) > WASM_NAME_MAX) {
      diag_fail(m->diag, "REFUSE_BUDGET", m->def, "export count or name exceeds the module bound");
      return lower_fail(m, &m->defs[i]);
    }
    if (!specialize(m, i, &sig, &funcs[n]))
      return lower_fail(m, &m->defs[i]);
    n++;
  }
  prog->funcs = funcs;
  prog->func_count = n;
  return 1;
}

static int atom(FILE *out, const IrExpr *e) {
  if (e->kind == IR_EXPR_CONST)
    return fprintf(out, "%llu", (unsigned long long)e->value) >= 0;
  return e->kind == IR_EXPR_LOCAL && fprintf(out, "%%%u", e->local) >= 0;
}

static int expression(FILE *out, const IrExpr *e) {
  static const char *const names[] = {
    [IR_OP_ADD] = "add", [IR_OP_SUB] = "sub", [IR_OP_MUL] = "mul",
    [IR_OP_EQ] = "eq", [IR_OP_LE] = "le", [IR_OP_ADD_CARRY] = "carry",
    [IR_OP_DIV] = "div", [IR_OP_MOD] = "mod"
  };
  if (e->kind != IR_EXPR_BINARY)
    return atom(out, e);
  return (size_t)e->op < sizeof names / sizeof names[0] && fprintf(out, "%s ", names[e->op]) >= 0 &&
         atom(out, e->left) && fputc(' ', out) != EOF && atom(out, e->right);
}

static int dump(FILE *out, IrBlock block, unsigned depth) {
  size_t i;
  if (depth > WASM_CONTROL_MAX)
    return 0;
  for (i = 0; i < block.count; i++) {
    const IrStmt *s = block.items[i];
    if (s->kind == IR_STMT_SET) {
      if (fprintf(out, "  %%%u = ", s->local) < 0)
        return 0;
    } else if (fputs(s->kind == IR_STMT_IF ? "  if " : "  return ", out) == EOF) {
      return 0;
    }
    if (!expression(out, s->expr) || fputc('\n', out) == EOF)
      return 0;
    if (s->kind == IR_STMT_IF &&
        (!dump(out, s->body, depth + 1u) || fputs("  else\n", out) == EOF ||
         !dump(out, s->otherwise, depth + 1u) || fputs("  end\n", out) == EOF))
      return 0;
  }
  return 1;
}

int ir_print(const IrProgram *prog, FILE *out) {
  size_t i;
  for (i = 0; i < prog->func_count; i++) {
    const IrFunc *fn = &prog->funcs[i];
    if (fprintf(out, "func %s params %zu locals %u heap_words 0\n", fn->name, fn->param_count, fn->local_count) < 0 ||
        !dump(out, fn->body, 0))
      return 0;
  }
  return !ferror(out);
}
