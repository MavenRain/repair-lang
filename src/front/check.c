/* The repair type checker (see front/check.h).

   Checking is bidirectional. A term is checked against an expected type (the
   hint) or its type is inferred. Two types are equal when their normal forms
   are equal (front/eval.c). The checker writes core terms (front/core.h). */
#include "front/check.h"
#include "front/lexer.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define CHECK_DEPTH_LIMIT 192u
#define SPINE_MAX 64u
#define SHOW_MAX 512u
#define NAMES_MAX 64u
#define UNIVERSE_MAX 2u
#define PRINT_MAX 65536u
#define NO_FAMILY UINT32_MAX
#define NO_DEF UINT32_MAX

#define FAIL(c, code, ...) diag_fail((c)->m->diag, (code), (c)->m->def, __VA_ARGS__)

typedef struct Scope Scope;
struct Scope {
  const char *name; /* NULL for the binder of `A -> B` */
  const Value *type;
  uint32_t level;
  const Scope *next;
};

typedef struct {
  Machine *m;
  const DeclList *decls;
  size_t decl_index;
  const Scope *scope; /* the innermost binder first */
  const Env *env;     /* a variable for each binder */
  uint32_t level;     /* the number of binders */
  unsigned depth;
  uint32_t eta_count;
  uint32_t self;       /* the first family of the block whose fields are checked, or NO_FAMILY */
  uint32_t self_count; /* the number of sorts of that block */
  /* A block fold: the target of each sort, while a case type is made,
     or NULL. */
  const Value *const *fold_targets;
  uint32_t fold_first;
  uint32_t fold_count;
  /* The motive value while the case types of an elim over a domain family
     are built, else NULL. */
  const Value *elim_motive;
  uint32_t self_uses;  /* the uses of a sort of that block in the current field */
  /* The levels of the earlier point fields of the current field, from
     FIELD_BASE up to FIELD_TOP, and the uses of them. */
  uint32_t field_base;
  uint32_t field_top;
  int field_dep;
  int field_rec;
  const FieldInfo *ctor_fields; /* earlier checked fields of the current constructor */
  int field_fun;                /* the current field uses an earlier function field */
} Checker;

typedef enum {
  RULE_TYPE0,
  RULE_REALIZE,
  RULE_TYPE1,
  RULE_TYPE2,
  RULE_INTERVAL,
  RULE_IEND,
  RULE_PATHP,
  RULE_PATH,
  RULE_VALUE0,
  RULE_PAIR,
  RULE_INJ,
  RULE_EMPTY,
  RULE_SOME,
  RULE_CONS,
  RULE_PACK,
  RULE_REFL,
  RULE_PART,
  RULE_SIGMA_PART,
  RULE_EITHER,
  RULE_OPTION,
  RULE_ELIM,
  RULE_PURE,
  RULE_MAP,
  RULE_BIND,
  RULE_FILTER,
  RULE_FOLD,
  RULE_UNFOLD,
  RULE_SYM,
  RULE_CONG,
  RULE_FUNEXT,
  RULE_TRANSP,
  RULE_HCOMP,
  RULE_NAT2,
  RULE_DIM,
  RULE_COE,
  RULE_FIN_VALUE,
  RULE_FLAG_IF,
  RULE_NONZERO,       /* NonZero Nat */
  RULE_NONZERO_OF,    /* nonZero x */
  RULE_NONZERO_VALUE, /* nonZeroValue x */
  RULE_DIV,           /* natDiv, natMod: a NonZero divisor */
  RULE_FITS_TYPE,     /* AddFits a b, MulFits a b */
  RULE_FITS,          /* fits */
  RULE_FITS_OF,       /* addFits a b, mulFits a b */
  RULE_NAT_FITS,      /* natAdd a b w, natMul a b w: the evidence argument */
  RULE_FIN,
  RULE_FIN_OP,
  RULE_GLUE,
  RULE_GLUE_ELEM,
  RULE_UNGLUE,
} Rule;

typedef struct {
  const char *name;
  uint32_t arity; /* fold: the least number of arguments */
  Rule rule;
  Op op;
  Op result;     /* VALUE0, NAT2: the result type. EMPTY, INJ: the type former. NAT_FITS, FITS_OF: the evidence former. */
  uint32_t part; /* INJ, PART, SIGMA_PART: 0 or 1 */
} Builtin;

static const Builtin BUILTINS[] = {
  {"realize", 2, RULE_REALIZE, OP_REALIZE, OP_REALIZE, 0},
  {"Nat", 0, RULE_TYPE0, OP_NAT, OP_NAT, 0},
  {"Flag", 0, RULE_TYPE0, OP_FLAG, OP_NAT, 0},
  {"Unit", 0, RULE_TYPE0, OP_UNIT, OP_NAT, 0},
  {"Prod", 2, RULE_TYPE2, OP_PROD, OP_NAT, 0},
  {"Sum", 2, RULE_TYPE2, OP_SUM, OP_NAT, 0},
  {"Option", 1, RULE_TYPE1, OP_OPTION, OP_NAT, 0},
  {"List", 1, RULE_TYPE1, OP_LIST, OP_NAT, 0},
  {"Fin", 1, RULE_FIN, OP_FIN, OP_NAT, 0},
  {"finAdd", 3, RULE_FIN_OP, OP_FIN_ADD, OP_FIN, 0},
  {"finNeg", 2, RULE_FIN_OP, OP_FIN_NEG, OP_FIN, 0},
  {"I", 0, RULE_INTERVAL, OP_INTERVAL, OP_NAT, 0},
  {"i0", 0, RULE_IEND, OP_INTERVAL, OP_INTERVAL, 0},
  {"i1", 0, RULE_IEND, OP_INTERVAL, OP_INTERVAL, 1},
  {"PathP", 3, RULE_PATHP, OP_INTERVAL, OP_NAT, 0},
  {"Path", 3, RULE_PATH, OP_INTERVAL, OP_NAT, 0},
  {"unit", 0, RULE_VALUE0, OP_UNIT_VAL, OP_UNIT, 0},
  {"flagYes", 0, RULE_VALUE0, OP_FLAG_YES, OP_FLAG, 0},
  {"flagNo", 0, RULE_VALUE0, OP_FLAG_NO, OP_FLAG, 0},
  {"pair", 2, RULE_PAIR, OP_PAIR, OP_PROD, 0},
  {"inl", 1, RULE_INJ, OP_INL, OP_SUM, 0},
  {"inr", 1, RULE_INJ, OP_INR, OP_SUM, 1},
  {"none", 0, RULE_EMPTY, OP_NONE, OP_OPTION, 0},
  {"nil", 0, RULE_EMPTY, OP_NIL, OP_LIST, 0},
  {"some", 1, RULE_SOME, OP_SOME, OP_OPTION, 0},
  {"cons", 2, RULE_CONS, OP_CONS, OP_LIST, 0},
  {"pack", 2, RULE_PACK, OP_PACK, OP_NAT, 0},
  {"refl", 0, RULE_REFL, OP_INTERVAL, OP_NAT, 0},
  {"first", 1, RULE_PART, OP_FIRST, OP_PROD, 0},
  {"second", 1, RULE_PART, OP_SECOND, OP_PROD, 1},
  {"witness", 1, RULE_SIGMA_PART, OP_WITNESS, OP_NAT, 0},
  {"payload", 1, RULE_SIGMA_PART, OP_PAYLOAD, OP_NAT, 1},
  {"either", 3, RULE_EITHER, OP_EITHER, OP_SUM, 0},
  {"option", 3, RULE_OPTION, OP_OPTION_ELIM, OP_OPTION, 0},
  {"elim", 3, RULE_ELIM, OP_ELIM, OP_SUM, 0},
  {"pure", 1, RULE_PURE, OP_PURE, OP_NAT, 0},
  {"map", 2, RULE_MAP, OP_MAP, OP_NAT, 0},
  {"bind", 2, RULE_BIND, OP_BIND, OP_NAT, 0},
  {"filter", 2, RULE_FILTER, OP_FILTER, OP_NAT, 0},
  {"fold", 2, RULE_FOLD, OP_FOLD_NAT, OP_NAT, 0},
  {"unfold", 3, RULE_UNFOLD, OP_UNFOLD, OP_LIST, 0},
  {"sym", 1, RULE_SYM, OP_INTERVAL, OP_NAT, 0},
  {"cong", 2, RULE_CONG, OP_INTERVAL, OP_NAT, 0},
  {"funExt", 1, RULE_FUNEXT, OP_INTERVAL, OP_NAT, 0},
  {"transp", 3, RULE_TRANSP, OP_TRANSP, OP_NAT, 0},
  {"hcomp", 4, RULE_HCOMP, OP_HCOMP, OP_NAT, 0},
  {"Glue", 3, RULE_GLUE, OP_GLUE, OP_NAT, 0},
  {"glue", 2, RULE_GLUE_ELEM, OP_GLUE_ELEM, OP_NAT, 0},
  {"unglue", 1, RULE_UNGLUE, OP_UNGLUE, OP_NAT, 0},
  {"natAdd", 3, RULE_NAT_FITS, OP_NAT_ADD, OP_ADD_FITS, 0},
  {"natMul", 3, RULE_NAT_FITS, OP_NAT_MUL, OP_MUL_FITS, 0},
  {"AddFits", 2, RULE_FITS_TYPE, OP_ADD_FITS, OP_NAT, 0},
  {"MulFits", 2, RULE_FITS_TYPE, OP_MUL_FITS, OP_NAT, 0},
  {"fits", 0, RULE_FITS, OP_FITS, OP_NAT, 0},
  {"addFits", 2, RULE_FITS_OF, OP_ADD_FITS_OF, OP_ADD_FITS, 0},
  {"mulFits", 2, RULE_FITS_OF, OP_MUL_FITS_OF, OP_MUL_FITS, 0},
  {"natSub", 2, RULE_NAT2, OP_NAT_SUB, OP_NAT, 0},
  {"natEq", 2, RULE_NAT2, OP_NAT_EQ, OP_FLAG, 0},
  {"natLe", 2, RULE_NAT2, OP_NAT_LE, OP_FLAG, 0},
  {"flagIf", 3, RULE_FLAG_IF, OP_FLAG_IF, OP_FLAG, 0},
  {"nonZero", 1, RULE_NONZERO_OF, OP_NONZERO_OF, OP_OPTION, 0},
  {"nonZeroValue", 1, RULE_NONZERO_VALUE, OP_NONZERO_VALUE, OP_NAT, 0},
  {"finValue", 2, RULE_FIN_VALUE, OP_FIN_VALUE, OP_NAT, 0},
  {"D", 0, RULE_INTERVAL, OP_DIRECTED, OP_NAT, 0},
  {"meet", 2, RULE_DIM, OP_INTERVAL, OP_INTERVAL, 0},
  {"join", 2, RULE_DIM, OP_INTERVAL, OP_INTERVAL, 1},
  {"is0", 1, RULE_DIM, OP_IS_END, OP_FACE, 0},
  {"is1", 1, RULE_DIM, OP_IS_END, OP_FACE, 1},
  {"dir0", 1, RULE_DIM, OP_DIR_END, OP_FACE, 1},
  {"dir1", 1, RULE_DIM, OP_DIR_END, OP_FACE, 2},
  {"d0", 0, RULE_DIM, OP_DCONST, OP_DIRECTED, 1},
  {"d1", 0, RULE_DIM, OP_DCONST, OP_DIRECTED, 2},
  {"both", 0, RULE_DIM, OP_DCONST, OP_DIRECTED, 3},
  {"neither", 0, RULE_DIM, OP_DCONST, OP_DIRECTED, 0},
  {"reverse", 1, RULE_DIM, OP_DREV, OP_DIRECTED, 0},
  {"dMeet", 2, RULE_DIM, OP_DMEET, OP_DIRECTED, 0},
  {"dJoin", 2, RULE_DIM, OP_DJOIN, OP_DIRECTED, 0},
  {"coe", 4, RULE_COE, OP_COE, OP_NAT, 0},
  {"hfill", 6, RULE_HCOMP, OP_HFILL, OP_NAT, 0},
  {"comp", 4, RULE_HCOMP, OP_COMP, OP_NAT, 0},
  {"natDiv", 2, RULE_DIV, OP_NAT_DIV, OP_NAT, 0},
  {"natMod", 2, RULE_DIV, OP_NAT_MOD, OP_NAT, 0},
  {"NonZero", 1, RULE_NONZERO, OP_NONZERO, OP_NAT, 0},
};

#define BUILTIN_COUNT ((uint32_t)(sizeof BUILTINS / sizeof BUILTINS[0]))

/* Checked prelude declarations reserve their own names. */
static const char *const RESERVED[] = {
  "Bool", "Text", "Prop", "SProp", "Script", "Entry", "Serve", "Int", "total",
  "fsRead", "procRun", "httpRequest", "wasm", "import", "axiom"
};

typedef enum {
  HEAD_TERM, /* a local, a definition or another term: plain application */
  HEAD_FAMILY,
  HEAD_CTOR,
  HEAD_PROJ,
  HEAD_BUILTIN
} HeadKind;

typedef struct {
  HeadKind kind;
  uint32_t index; /* FAMILY: the family. CTOR, PROJ: the constructor. */
  uint32_t field; /* PROJ: the field number */
  const Builtin *builtin;
} Head;

/* One application of a core name to the arguments of a spine. */
typedef struct {
  Checker *c;
  const Builtin *b;
  const Term *const *args;
  uint32_t argc;      /* the arguments in the spine */
  const Value *hint;  /* the expected type of the result, or NULL */
  const Value *outer; /* the expected type of the whole spine, or NULL */
  uint32_t used;      /* the arguments that the core name takes */
  const Value *type;  /* the type of the result */
} Call;

static const Core *nul(int failed) {
  (void)failed;
  return NULL;
}

static const Value *vnul(int failed) {
  (void)failed;
  return NULL;
}

static Core *new_core(Checker *c, CoreKind kind) {
  Core *k = arena_alloc(c->m->arena, sizeof *k);
  if (k == NULL) {
    FAIL(c, "OOM", "out of memory");
    return NULL;
  }
  k->kind = kind;
  return k;
}

static const Core *core_index(Checker *c, CoreKind kind, uint32_t index) {
  Core *k = new_core(c, kind);
  if (k != NULL)
    k->index = index;
  return k;
}

static const Core *core_leaf(Checker *c, CoreKind kind, uint64_t nat) {
  Core *k = new_core(c, kind);
  if (k != NULL) {
    k->nat = nat;
    if (kind == CORE_CELL)
      k->op = OP_WORD;
  }
  return k;
}

static const Core *core_bind(Checker *c, CoreKind kind, const char *name, const Core *a, const Core *b) {
  Core *k;
  if (b == NULL || (a == NULL && kind != CORE_LAM && kind != CORE_PLAM))
    return NULL;
  k = new_core(c, kind);
  if (k == NULL)
    return NULL;
  if (kind == CORE_QUOT)
    k->op = OP_SIGMA;
  k->name = name;
  k->a = a;
  k->b = b;
  return k;
}

static const Core *core_bind_group(Checker *c, CoreKind kind, const char *const *names, size_t count, const Core *a, const Core *b) {
  Core *k;
  if (count <= 1u)
    return core_bind(c, kind, count == 1u && names != NULL ? names[0] : NULL, a, b);
  if (b == NULL || names == NULL || (a == NULL && kind != CORE_LAM && kind != CORE_PLAM))
    return NULL;
  k = new_core(c, kind);
  if (k == NULL)
    return NULL;
  if (kind == CORE_QUOT)
    k->op = OP_SIGMA;
  k->name = names[0];
  k->names = names;
  k->group = (uint32_t)count;
  k->a = a;
  k->b = b;
  return k;
}

static size_t term_count(const Term *t) {
  return t->name_count > 0 ? t->name_count : 1u;
}

static const char *term_name(const Term *t, size_t i) {
  return t->name_count > 0 ? t->names[i] : t->name;
}

static const Term *term_peel_lam(Checker *c, const Term *t) {
  Term *rest;
  if (t->name_count <= 1u)
    return t->right;
  rest = arena_alloc(c->m->arena, sizeof *rest);
  if (rest == NULL) {
    FAIL(c, "OOM", "out of memory");
    return NULL;
  }
  *rest = *t;
  rest->names = t->names + 1u;
  rest->name_count = t->name_count - 1u;
  rest->name = rest->names[0];
  return rest;
}

static const Core *core_app(Checker *c, const Core *f, const Core *x) {
  Core *k;
  if (f == NULL || x == NULL)
    return NULL;
  k = new_core(c, CORE_APP);
  if (k == NULL)
    return NULL;
  k->a = f;
  k->b = x;
  return k;
}

/* CORE_PATHP (the line B) and CORE_PAPP (the path A at the interval B), with
   the ends E0 and E1. */
static const Core *core_ends(Checker *c, CoreKind kind, const char *name, const Core *a, const Core *b, const Core *e0, const Core *e1) {
  const Core **ends;
  Core *k;
  if (b == NULL || e0 == NULL || e1 == NULL || (a == NULL && kind != CORE_PATHP))
    return NULL;
  ends = arena_alloc(c->m->arena, 2u * sizeof *ends);
  if (ends == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  k = new_core(c, kind);
  if (k == NULL)
    return NULL;
  ends[0] = e0;
  ends[1] = e1;
  k->name = name;
  k->a = a;
  k->b = b;
  k->args = ends;
  k->argc = 2;
  return k;
}

/* A connection in the free bounded distributive lattice. */
static const Core *core_iop(Checker *c, CoreKind kind, const Core *a, const Core *b) {
  Core *k;
  if (a == NULL || b == NULL)
    return NULL;
  k = new_core(c, kind);
  if (k != NULL) {
    k->a = a;
    k->b = b;
  }
  return k;
}

static const Core *core_op(Checker *c, Op op, uint32_t inst, uint32_t field, const Core *const *args, uint32_t n) {
  const Core **copy = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *copy);
  Core *k;
  uint32_t i;
  if (copy == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < n; i++) {
    if (args[i] == NULL)
      return NULL;
    copy[i] = args[i];
  }
  k = new_core(c, operation_kind(op));
  if (k == NULL)
    return NULL;
  k->op = op;
  k->inst = inst;
  k->field = field;
  k->args = copy;
  k->argc = n;
  return k;
}

static const Core *op3(Checker *c, Op op, uint32_t inst, uint32_t n, const Core *a, const Core *b, const Core *x) {
  const Core *args[3];
  args[0] = a;
  args[1] = b;
  args[2] = x;
  return core_op(c, op, inst, 0, args, n);
}

static const Value *tyop(Checker *c, Op op, uint32_t n, const Value *a, const Value *b, const Value *x) {
  return val_make(c->m, op, 0, n, a, b, x);
}

static const Value *nat_type(Checker *c) {
  return tyop(c, OP_NAT, 0, NULL, NULL, NULL);
}

static const Value *flag_type(Checker *c) {
  return tyop(c, OP_FLAG, 0, NULL, NULL, NULL);
}

/* The sort I: the type of an interval term, never a type itself. */
static const Value *interval_type(Checker *c) {
  return tyop(c, OP_INTERVAL, 0, NULL, NULL, NULL);
}

/* The value of the core term K in the current context. */
static const Value *here(Checker *c, const Core *k) {
  return k == NULL ? NULL : eval_core(c->m, c->env, k);
}

/* V in the surface syntax, for a diagnostic. */
static const char *show(Checker *c, const Value *v) {
  const char *names[NAMES_MAX] = {NULL};
  const Scope *s;
  char *buf = arena_alloc(c->m->arena, SHOW_MAX);
  uint32_t count = c->level < NAMES_MAX ? c->level : NAMES_MAX;
  for (s = c->scope; s != NULL; s = s->next) {
    if (s->level < NAMES_MAX)
      names[s->level] = s->name != NULL ? s->name : "_";
  }
  if (buf == NULL || v == NULL)
    return "?";
  value_print(c->m, names, count, v, buf, SHOW_MAX);
  return buf;
}

int check_binder_name(Diag *diag, const char *def, const char *name) {
  if (name != NULL && (strcmp(name, "I") == 0 || strcmp(name, "D") == 0))
    return diag_fail(diag, "DIM_KIND", def, "a dimension sort cannot be shadowed");
  return 1;
}

static int push_value(Checker *c, const char *name, const Value *type, const Value *value) {
  Scope *s;
  const Env *e;
  if (c->level >= EVAL_DEPTH_LIMIT)
    return FAIL(c, "SCOPE_LIMIT", "too many active binders");
  if (!check_binder_name(c->m->diag, c->m->def, name)) return 0;
  s = arena_alloc(c->m->arena, sizeof *s);
  e = env_push(c->m, c->env, value);
  if (type == NULL || value == NULL || s == NULL || e == NULL)
    return c->m->diag->set ? 0 : FAIL(c, "OOM", "out of memory");
  s->name = name;
  s->type = type;
  s->level = c->level;
  s->next = c->scope;
  c->scope = s;
  c->env = e;
  c->level++;
  return 1;
}

static int push(Checker *c, const char *name, const Value *type) {
  return push_value(c, name, type, val_fresh(c->m, c->level, type));
}

/* An interval binder: its value is an interval variable, not a neutral. */
static int push_interval(Checker *c, const char *name) {
  return push_value(c, name, interval_type(c), val_ivar(c->m, c->level));
}

static void pop(Checker *c) {
  c->scope = c->scope->next;
  c->env = c->env->next;
  c->level--;
}

static int dim_sort(const Value *v) {
  return val_is(v, OP_INTERVAL) || val_is(v, OP_DIRECTED) || val_is(v, OP_FACE);
}

static int reject_dim(Checker *c, const Value *v, const char *what) {
  if (dim_sort(v))
    return FAIL(c, "DIM_KIND", "%s cannot have a dimension or face sort", what);
  return 1;
}

/* Only diagnose an already failed conversion. Printing the common program
   prefix can otherwise fill the diagnostic before the differing index. */
static int family_type(const Machine *m, const Value *v, const char *name, uint32_t arity) {
  return val_is(v, OP_FAMILY) && v->inst < m->family_count && v->argc == arity &&
         strcmp(m->families[v->inst].name, name) == 0;
}

/* Transformation unfolds to (F : Program l -> Type 0) -> Action l F ->
   F p -> F q. Open just those first two binders, using the ordinary fuel
   and scope bounds. A neutral program need not reveal its revision. */
static const Value *action_revision(Checker *c, const Value *t) {
  Machine *m = c->m;
  const Value *family, *action, *step, *fn, *p;
  if (c->level > EVAL_DEPTH_LIMIT - 2u || !t || t->kind != VAL_PI ||
      !t->dom || t->dom->kind != VAL_PI ||
      !family_type(m, t->dom->dom, "Program", 1u))
    return NULL;
  family = val_fresh(m, c->level, t->dom);
  action = family ? closure_apply(m, t, family) : NULL;
  if (!action || action->kind != VAL_PI || !action->dom || action->dom->kind != VAL_PI ||
      !family_type(m, action->dom->dom, "Program", 1u))
    return NULL;
  step = val_fresh(m, c->level + 1u, action->dom);
  fn = step ? closure_apply(m, action, step) : NULL;
  if (!fn || fn->kind != VAL_PI || !fn->dom || fn->dom->kind != VAL_APP ||
      fn->dom->dom != family)
    return NULL;
  p = fn->dom->arg;
  if (!val_is(p, OP_CTOR) || p->inst >= m->ctor_count || p->argc != 3u ||
      strcmp(m->ctors[p->inst].name, "programAt") != 0)
    return NULL;
  return p->args[1];
}

static const char *index_reason(Checker *c, const Value *found, const Value *want) {
  Machine *m = c->m;
  if (family_type(m, want, "Expression", 4u) && family_type(m, found, "Expression", 4u)) {
    static const char *const why[] = {
      "Expression language differs", "Expression program differs",
      "Expression scope differs", "Expression operand type differs"
    };
    uint32_t i;
    for (i = 0; i < 4u; i++)
      if (!conv_values(m, c->level, found->args[i], want->args[i])) return why[i];
  }
  if (want->kind == VAL_PI && found->kind == VAL_PI) {
    const Value *need = action_revision(c, want);
    const Value *have = need && !m->diag->set ? action_revision(c, found) : NULL;
    if (have && !m->diag->set && !conv_values(m, c->level + 2u, have, need))
      return "transformation source revision differs";
  }
  return NULL;
}

/* 1 when a term of type FOUND can stand where WANT is expected.
   Universes are not cumulative (former F14). */
static int expect(Checker *c, const Value *found, const Value *want) {
  if (found == NULL || want == NULL)
    return 0;
  if (conv_values(c->m, c->level, found, want))
    return 1;
  if (!c->m->diag->set) {
    const char *why = index_reason(c, found, want);
    if (c->m->diag->set) return 0;
    if (why) return FAIL(c, "TYPE_MISMATCH", "%s", why);
  }
  if (val_is(want, OP_INTERVAL) || val_is(want, OP_DIRECTED) || val_is(want, OP_FACE)
      || val_is(found, OP_INTERVAL) || val_is(found, OP_DIRECTED) || val_is(found, OP_FACE))
    return FAIL(c, "DIM_KIND", "expected %s, found %s", show(c, want), show(c, found));
  return FAIL(c, "TYPE_MISMATCH", "expected a term of type %s, found a term of type %s", show(c, want), show(c, found));
}

static const Scope *find_local(const Checker *c, const char *name) {
  const Scope *s;
  for (s = c->scope; s != NULL; s = s->next) {
    if (s->name != NULL && strcmp(s->name, name) == 0)
      return s;
  }
  return NULL;
}

static uint32_t find_def(const Machine *m, const char *name) {
  uint32_t i;
  for (i = 0; i < m->def_count; i++) {
    if (strcmp(m->defs[i].name, name) == 0)
      return i;
  }
  return NO_DEF;
}

/* 1 when ANN is the sort I: the name I, not taken by a local or a
   definition. Only a binder annotation can name I. */
static int is_interval(const Checker *c, const Term *ann) {
  return ann != NULL && ann->kind == TERM_VAR && strcmp(ann->name, "I") == 0 && find_local(c, ann->name) == NULL && find_def(c->m, ann->name) == NO_DEF;
}

/* An environment that binds VALS in order: the last one is index 0. */
static const Env *env_of(Checker *c, const Value *const *vals, uint32_t n) {
  const Env *e = NULL;
  uint32_t i;
  for (i = 0; i < n; i++)
    e = env_push(c->m, e, vals[i]);
  return e;
}

/* The value of K, a term under one interval binder, with R for the binder. */
static const Value *at(Checker *c, const Core *k, const Value *r) {
  const Env *e = env_push(c->m, c->env, r);
  return k == NULL || e == NULL ? NULL : eval_core(c->m, e, k);
}

static int end_fail(Checker *c, int uip, const char *side, const Value *found, const Value *want) {
  if (uip)
    return FAIL(c, "PATH_UIP", "at %s the path is %s, expected %s. Equal endpoints do not identify paths", side, show(c, found), show(c, want));
  return FAIL(c, "PATH_END", "the path at %s is %s, but the type needs %s", side, show(c, found), show(c, want));
}

/* The end check of a path against the path type E: V0 and V1 are its
   values at i0 and i1. */
static int path_ends(Checker *c, const Value *e, const Value *v0, const Value *v1) {
  const Value *ends = closure_apply(c->m, e, val_iend(c->m, 0));
  int uip = ends != NULL && ends->kind == VAL_PATHP;
  if (v0 == NULL || v1 == NULL)
    return 0;
  if (!conv_values(c->m, c->level, v0, e->args[0]))
    return end_fail(c, uip, "i0", v0, e->args[0]);
  return conv_values(c->m, c->level, v1, e->args[1]) ? 1 : end_fail(c, uip, "i1", v1, e->args[1]);
}

static const Core *elab(Checker *c, const Term *t, const Value *hint, const Value **type);
static const Core *check_lam(Checker *c, const Term *t, const Value *hint, const Value **type);
static const Core *checked_annotation(Checker *c, const Term *ann, const Value *dom);

static const Core *check(Checker *c, const Term *t, const Value *want) {
  const Value *type = NULL;
  return want == NULL ? NULL : elab(c, t, want, &type);
}

static const Core *infer(Checker *c, const Term *t, const Value **type) {
  *type = NULL;
  return elab(c, t, NULL, type);
}

/* Inference can retry a missing annotation or enumerate a finite domain.
   It must never hide an exhausted budget, an authority refusal or a kernel error. */
static int kept_failure(const char *code) {
  return code != NULL && (strcmp(code, "OOM") == 0 || strcmp(code, "INTERNAL") == 0 ||
    strcmp(code, "EVAL_FUEL") == 0 || strcmp(code, "EVAL_DEPTH") == 0 ||
    strcmp(code, "DIM_LIMIT") == 0 || strcmp(code, "SCOPE_LIMIT") == 0 ||
    strcmp(code, "CHECK_DEPTH") == 0 || strcmp(code, "FOLD_LIMIT") == 0 ||
    strcmp(code, "FACE_LIMIT") == 0 || strcmp(code, "SYSTEM_LIMIT") == 0 ||
    strcmp(code, "REFUSE_AUTHORITY") == 0);
}

static void restore_diag(Checker *c, const Diag *saved) {
  Diag *current = c->m->diag;
  if (!current->set || !kept_failure(current->code))
    *current = *saved;
}

static const Core *try_infer(Checker *c, const Term *t, const Value **type) {
  Diag saved = *c->m->diag;
  const Core *k = infer(c, t, type);
  if (k == NULL)
    restore_diag(c, &saved);
  return k;
}

static const Core *check_type(Checker *c, const Term *t, uint64_t *level) {
  const Value *type = NULL;
  const Core *k = infer(c, t, &type);
  if (k == NULL)
    return NULL;
  if (type == NULL || type->kind != VAL_UNIV)
    return nul(FAIL(c, "TYPE_MISMATCH", "expected a type, found a term of type %s", show(c, type)));
  *level = type->nat;
  return k;
}

/* Compares the inferred *TYPE with HINT. */
static const Core *finish(Checker *c, const Core *k, const Value *hint, const Value **type) {
  if (k == NULL || *type == NULL)
    return NULL;
  if (hint != NULL && !expect(c, *type, hint))
    return NULL;
  *type = hint != NULL ? hint : *type;
  return k;
}

/* 1 when T is Option A, List A or Sum E A. *ELEM is A. */
static int carrier_of(const Value *t, Carrier *carrier, const Value **elem) {
  if (val_is(t, OP_OPTION) || val_is(t, OP_LIST)) {
    *carrier = val_is(t, OP_OPTION) ? CARRIER_OPTION : CARRIER_LIST;
    *elem = t->args[0];
    return 1;
  }
  if (!val_is(t, OP_SUM))
    return 0;
  *carrier = CARRIER_SUM;
  *elem = t->args[1];
  return 1;
}

/* SHAPE (Option, List or Sum E) with the element ELEM. */
static const Value *carried(Checker *c, const Value *shape, const Value *elem) {
  if (shape == NULL)
    return NULL;
  return val_is(shape, OP_SUM) ? tyop(c, OP_SUM, 2, shape->args[0], elem, NULL) : tyop(c, shape->op, 1, elem, NULL, NULL);
}

/* Checks T as a function from DOM. *RESULT is WANT, or the result type that
   T infers when WANT is NULL. */
static const Core *fn_into(Checker *c, const Term *t, const Value *dom, const Value *want, const Value **result) {
  const Value *ft = NULL;
  const Core *f;
  if (want != NULL) {
    if (!reject_dim(c, want, "a function result"))
      return NULL;
    *result = want;
    return check(c, t, val_arrow(c->m, dom, want));
  }
  f = infer(c, t, &ft);
  if (f == NULL)
    return NULL;
  if (ft == NULL || ft->kind != VAL_PI)
    return nul(FAIL(c, "TYPE_NOT_FUNCTION", "expected a function, found a term of type %s", show(c, ft)));
  if (ft->body == NULL) {
    *result = ft->arg;
  } else {
    Diag saved = *c->m->diag;
    uint32_t probe_lvl = PROBE_LEVEL_BASE;
    const Value *probe1 = closure_apply(c->m, ft, val_fresh(c->m, probe_lvl, ft->dom));
    const Value *probe2 = probe1 == NULL ? NULL : closure_apply(c->m, ft, val_fresh(c->m, probe_lvl + 1u, ft->dom));
    const Core *quoted;
    int prev_expand;
    int prev_has_probe;
    uint32_t prev_probe;
    if (probe2 == NULL)
      return NULL;
    /* Check dependence before the result leaves its binder, then expand and
       re-quote at c->level while explicitly forbidding probe_lvl in quote_var
       and quote_lit (preventing capture even under grouped Pi binders or
       expanded GlueRec presentations). */
    if (!conv_values(c->m, probe_lvl + 2u, probe1, probe2))
      return nul(FAIL(c, "TYPE_MISMATCH", "this operation needs a function with a non-dependent result type"));
    prev_expand = c->m->quote_expand;
    prev_has_probe = c->m->has_probe;
    prev_probe = c->m->probe_lvl;
    c->m->quote_expand = 1;
    c->m->has_probe = 1;
    c->m->probe_lvl = probe_lvl;
    quoted = quote_value(c->m, c->level, probe1);
    c->m->quote_expand = prev_expand;
    c->m->has_probe = prev_has_probe;
    c->m->probe_lvl = prev_probe;
    if (quoted == NULL) {
      if (c->m->diag->set && kept_failure(c->m->diag->code) && strcmp(c->m->diag->code, "INTERNAL") != 0)
        return NULL;
      *c->m->diag = saved;
      return nul(FAIL(c, "TYPE_MISMATCH", "this operation needs a function with a non-dependent result type"));
    }
    *result = here(c, quoted);
  }
  if (*result == NULL || !reject_dim(c, *result, "a function result"))
    return NULL;
  return expect(c, ft, val_arrow(c->m, dom, *result)) ? f : NULL;
}

/* The argument type of the function T, from its binder or its type. */
static const Value *lam_domain(Checker *c, const Term *t) {
  uint64_t level = 0;
  const Value *ft = NULL;
  if (t->kind == TERM_LAM && t->left != NULL)
    return here(c, check_type(c, t->left, &level));
  return try_infer(c, t, &ft) != NULL && ft != NULL && ft->kind == VAL_PI ? ft->dom : NULL;
}

/* The carried argument ARG of map, bind or filter. When ARG does not infer
   (`inr 3`), its type comes from the expected type and from the binder of
   the function FN. */
static const Core *carried_arg(Call *k, const Term *arg, const Term *fn, const Value **type) {
  Checker *c = k->c;
  Carrier carrier = CARRIER_OPTION;
  const Value *elem = NULL;
  const Value *dom;
  const Core *x = try_infer(c, arg, type);
  if (x != NULL) {
    Carrier inf_carrier = CARRIER_OPTION;
    const Value *inf_elem = NULL;
    dom = lam_domain(c, fn);
    if (dom != NULL && !dim_sort(dom) && carrier_of(*type, &inf_carrier, &inf_elem) &&
        !conv_values(c->m, c->level, inf_elem, dom)) {
      Diag saved = *c->m->diag;
      const Value *want = carried(c, *type, dom);
      const Core *x2 = check(c, arg, want);
      if (x2 != NULL) {
        *type = want;
        return x2;
      }
      restore_diag(c, &saved);
    }
    return x;
  }
  if (!carrier_of(k->hint, &carrier, &elem))
    return infer(c, arg, type);
  dom = lam_domain(c, fn);
  if (dom == NULL)
    return infer(c, arg, type);
  if (!reject_dim(c, dom, "a carrier element"))
    return NULL;
  *type = carried(c, k->hint, dom);
  return check(c, arg, *type);
}

static const Core *need_type(Call *k, const char *what) {
  return nul(FAIL(k->c, "TYPE_INFER", "%s needs a declared type %s here", k->b->name, what));
}

static const Core *not_carrier(Call *k, const Value *type) {
  return nul(FAIL(k->c, "TYPE_MISMATCH", "%s needs a value of type Option A, List A or Sum E A, found a term of type %s", k->b->name, show(k->c, type)));
}

/* Infers the argument I of K as a path. */
static const Core *infer_path(Call *k, uint32_t i, const Value **type) {
  const Core *p = infer(k->c, k->args[i], type);
  if (p == NULL)
    return NULL;
  return *type != NULL && (*type)->kind == VAL_PATHP ? p : nul(FAIL(k->c, "TYPE_MISMATCH", "%s needs a path of type PathP L a b, found a term of type %s", k->b->name, show(k->c, *type)));
}

static const Core *rule_type1(Call *k) {
  uint64_t level = 0;
  const Core *a = check_type(k->c, k->args[0], &level);
  k->type = val_univ(k->c->m, level);
  return op3(k->c, k->b->op, 0, 1, a, NULL, NULL);
}

static const Core *rule_type2(Call *k) {
  uint64_t la = 0;
  uint64_t lb = 0;
  const Core *a = check_type(k->c, k->args[0], &la);
  const Core *b = a == NULL ? NULL : check_type(k->c, k->args[1], &lb);
  k->type = val_univ(k->c->m, la > lb ? la : lb);
  return op3(k->c, k->b->op, 0, 2, a, b, NULL);
}

/* The line of PathP: `fun (i : I) => A` or `fun i => A`, with A a type of
   *LEVEL. The core is A, under the interval binder. */
static const Core *check_line(Checker *c, const Term *t, uint64_t *level) {
  const Core *body;
  const Term *rest;
  if (t->kind != TERM_LAM || (t->left != NULL && !is_interval(c, t->left)))
    return nul(FAIL(c, "TYPE_MISMATCH", "the line of PathP must be an interval abstraction fun (i : I) => A"));
  rest = term_peel_lam(c, t);
  if (rest == NULL || !push_interval(c, term_name(t, 0)))
    return NULL;
  body = check_type(c, rest, level);
  pop(c);
  return body;
}

/* PathP (fun i => A) a b, with a : A[i0] and b : A[i1]. The
   level of A is the level of the path type. */
static const Core *rule_pathp(Call *k) {
  Checker *c = k->c;
  uint64_t level = 0;
  const Core *line = check_line(c, k->args[0], &level);
  const Core *a = line == NULL ? NULL : check(c, k->args[1], at(c, line, val_iend(c->m, 0)));
  const Core *b = a == NULL ? NULL : check(c, k->args[2], at(c, line, val_iend(c->m, 1)));
  k->type = val_univ(c->m, level);
  return core_ends(c, CORE_PATHP, k->args[0]->name, NULL, line, a, b);
}

/* Path A a b is PathP (fun _ => A) a b. */
static const Core *rule_path(Call *k) {
  Checker *c = k->c;
  uint64_t level = 0;
  const Core *t = check_type(c, k->args[0], &level);
  const Value *tv = here(c, t);
  const Core *a = check(c, k->args[1], tv);
  const Core *b = a == NULL ? NULL : check(c, k->args[2], tv);
  k->type = val_univ(c->m, level);
  return core_ends(c, CORE_PATHP, "_", NULL, b == NULL ? NULL : quote_value(c->m, c->level + 1u, tv), a, b);
}

static const Core *rule_pair(Call *k) {
  Checker *c = k->c;
  const Value *ta = val_is(k->hint, OP_PROD) ? k->hint->args[0] : NULL;
  const Value *tb = val_is(k->hint, OP_PROD) ? k->hint->args[1] : NULL;
  const Core *a = ta != NULL ? check(c, k->args[0], ta) : infer(c, k->args[0], &ta);
  const Core *b;
  if (a == NULL || !reject_dim(c, ta, "a pair component"))
    return NULL;
  b = tb != NULL ? check(c, k->args[1], tb) : infer(c, k->args[1], &tb);
  if (b == NULL || !reject_dim(c, tb, "a pair component"))
    return NULL;
  k->type = tyop(c, OP_PROD, 2, ta, tb, NULL);
  return op3(c, OP_PAIR, 0, 2, a, b, NULL);
}

static const Core *rule_inj(Call *k) {
  if (!val_is(k->hint, OP_SUM))
    return need_type(k, "Sum A B");
  k->type = k->hint;
  return op3(k->c, k->b->op, 0, 1, check(k->c, k->args[0], k->hint->args[k->b->part]), NULL, NULL);
}

static const Core *rule_empty(Call *k) {
  if (!val_is(k->hint, k->b->result))
    return need_type(k, k->b->result == OP_OPTION ? "Option A" : "List A");
  k->type = k->hint;
  return op3(k->c, k->b->op, 0, 0, NULL, NULL, NULL);
}

static const Core *rule_some(Call *k) {
  Checker *c = k->c;
  const Value *a = val_is(k->hint, OP_OPTION) ? k->hint->args[0] : NULL;
  const Core *x = a != NULL ? check(c, k->args[0], a) : infer(c, k->args[0], &a);
  if (x == NULL || !reject_dim(c, a, "Option"))
    return NULL;
  k->type = tyop(c, OP_OPTION, 1, a, NULL, NULL);
  return op3(c, OP_SOME, 0, 1, x, NULL, NULL);
}

static const Core *rule_cons(Call *k) {
  Checker *c = k->c;
  const Value *a = val_is(k->hint, OP_LIST) ? k->hint->args[0] : NULL;
  const Core *x = a != NULL ? check(c, k->args[0], a) : infer(c, k->args[0], &a);
  const Value *list;
  const Core *xs;
  if (x == NULL || !reject_dim(c, a, "List"))
    return NULL;
  list = tyop(c, OP_LIST, 1, a, NULL, NULL);
  xs = check(c, k->args[1], list);
  k->type = list;
  return op3(c, OP_CONS, 0, 2, x, xs, NULL);
}

static const Core *rule_pack(Call *k) {
  Checker *c = k->c;
  const Value *s = k->hint;
  const Core *w;
  const Core *p;
  if (s == NULL || s->kind != VAL_SIGMA)
    return need_type(k, "Sigma (x : A) B");
  w = check(c, k->args[0], s->dom);
  p = w == NULL ? NULL : check(c, k->args[1], closure_apply(c->m, s, here(c, w)));
  k->type = s;
  return op3(c, OP_PACK, 0, 2, w, p, NULL);
}

/* refl against PathP L a b is fun _ => a. The line must be constant. */
static const Core *rule_refl(Call *k) {
  Checker *c = k->c;
  const Value *e = k->hint;
  if (e == NULL || e->kind != VAL_PATHP)
    return need_type(k, "PathP L a b");
  if (!conv_values(c->m, c->level + 1u, closure_apply(c->m, e, val_ivar(c->m, c->level)), closure_apply(c->m, e, val_iend(c->m, 0))))
    return nul(FAIL(c, "TYPE_MISMATCH", "refl needs a path type with a constant line, found %s", show(c, e)));
  if (!path_ends(c, e, e->args[0], e->args[0]))
    return NULL;
  k->type = e;
  return core_bind(c, CORE_PLAM, "_", NULL, quote_value(c->m, c->level + 1u, e->args[0]));
}


static int is_builtin_var(const Checker *c, const Term *t, const char *name) {
  return t != NULL && t->kind == TERM_VAR && strcmp(t->name, name) == 0 &&
         find_local(c, name) == NULL && find_def(c->m, name) == NO_DEF;
}

/* Bidirectional pair fallback for first/second when the outer expected type
   WANT supplies one component of a pair or flagIf of pairs. */
static const Core *check_pair_part(Checker *c, const Term *t, uint32_t part, const Value *want, const Value **pt) {
  if (t == NULL || want == NULL)
    return NULL;
  if (!reject_dim(c, want, "a pair component"))
    return NULL;
  if (t->kind == TERM_APP && t->left->kind == TERM_APP && is_builtin_var(c, t->left->left, "pair")) {
    const Term *ta = t->left->right;
    const Term *tb = t->right;
    const Value *at = NULL;
    const Value *bt = NULL;
    const Core *a = part == 0u ? check(c, ta, want) : infer(c, ta, &at);
    const Core *b;
    if (a == NULL)
      return NULL;
    if (part == 0u)
      at = want;
    if (!reject_dim(c, at, "a pair component"))
      return NULL;
    b = part == 1u ? check(c, tb, want) : infer(c, tb, &bt);
    if (b == NULL)
      return NULL;
    if (part == 1u)
      bt = want;
    if (!reject_dim(c, bt, "a pair component"))
      return NULL;
    *pt = tyop(c, OP_PROD, 2, at, bt, NULL);
    return op3(c, OP_PAIR, 0, 2, a, b, NULL);
  }
  if (t->kind == TERM_APP && t->left->kind == TERM_APP && t->left->left->kind == TERM_APP) {
    const Term *hd = t->left->left->left;
    if (is_builtin_var(c, hd, "flagIf")) {
      Op if_op = OP_FLAG_IF;
      const Core *cond = check(c, t->left->left->right, flag_type(c));
      const Value *bt = NULL;
      const Core *a;
      const Core *b;
      Diag saved;
      if (cond == NULL)
        return NULL;
      saved = *c->m->diag;
      a = check_pair_part(c, t->left->right, part, want, &bt);
      if (a != NULL && bt != NULL) {
        b = check(c, t->right, bt);
        if (b == NULL)
          return NULL;
        *pt = bt;
        return op3(c, if_op, 0, 3, cond, a, b);
      }
      restore_diag(c, &saved);
      b = check_pair_part(c, t->right, part, want, &bt);
      if (b != NULL && bt != NULL) {
        a = check(c, t->left->right, bt);
        if (a == NULL)
          return NULL;
        *pt = bt;
        return op3(c, if_op, 0, 3, cond, a, b);
      }
      restore_diag(c, &saved);
    }
  }
  return NULL;
}

static const Core *rule_part(Call *k) {
  Checker *c = k->c;
  const Value *pt = NULL;
  const Core *p;
  if (k->hint != NULL) {
    Diag saved = *c->m->diag;
    p = try_infer(c, k->args[0], &pt);
    if (p == NULL || (val_is(pt, OP_PROD) && !conv_values(c->m, c->level, pt->args[k->b->part], k->hint))) {
      const Value *pt2 = NULL;
      const Core *p2 = check_pair_part(c, k->args[0], k->b->part, k->hint, &pt2);
      if (p2 != NULL) {
        p = p2;
        pt = pt2;
      } else if (p == NULL) {
        restore_diag(c, &saved);
        p = infer(c, k->args[0], &pt);
      } else {
        restore_diag(c, &saved);
      }
    }
  } else {
    p = infer(c, k->args[0], &pt);
  }
  if (p == NULL)
    return NULL;
  if (!val_is(pt, OP_PROD))
    return nul(FAIL(c, "TYPE_MISMATCH", "%s needs a pair, found a term of type %s", k->b->name, show(c, pt)));
  k->type = pt->args[k->b->part];
  return op3(c, k->b->op, 0, 1, p, NULL, NULL);
}

static const Core *rule_sigma_part(Call *k) {
  Checker *c = k->c;
  const Value *st = NULL;
  const Core *s = infer(c, k->args[0], &st);
  const Core *w;
  if (s == NULL)
    return NULL;
  if (st == NULL || st->kind != VAL_SIGMA)
    return nul(FAIL(c, "TYPE_MISMATCH", "%s needs a Sigma value, found a term of type %s", k->b->name, show(c, st)));
  w = op3(c, OP_WITNESS, 0, 1, s, NULL, NULL);
  k->type = k->b->part == 0u ? st->dom : closure_apply(c->m, st, here(c, w));
  return k->b->part == 0u ? w : op3(c, OP_PAYLOAD, 0, 1, s, NULL, NULL);
}

/* either f g s */
static const Core *rule_either(Call *k) {
  Checker *c = k->c;
  const Value *st = NULL;
  const Value *res = NULL;
  const Core *s = try_infer(c, k->args[2], &st);
  const Core *f;
  const Core *g;
  if (s == NULL) {
    const Value *ft = NULL;
    const Value *gt = NULL;
    if (try_infer(c, k->args[0], &ft) != NULL && ft != NULL && ft->kind == VAL_PI &&
        try_infer(c, k->args[1], &gt) != NULL && gt != NULL && gt->kind == VAL_PI) {
      if (!reject_dim(c, ft->dom, "Sum") || !reject_dim(c, gt->dom, "Sum"))
        return NULL;
      st = tyop(c, OP_SUM, 2, ft->dom, gt->dom, NULL);
      s = check(c, k->args[2], st);
    } else {
      s = infer(c, k->args[2], &st);
    }
  }
  if (s == NULL)
    return NULL;
  if (!val_is(st, OP_SUM))
    return nul(FAIL(c, "TYPE_MISMATCH", "either needs a value of type Sum A B, found a term of type %s", show(c, st)));
  f = fn_into(c, k->args[0], st->args[0], k->hint, &res);
  if (f == NULL || !reject_dim(c, res, "either"))
    return NULL;
  g = check(c, k->args[1], val_arrow(c->m, st->args[1], res));
  k->type = res;
  return op3(c, OP_EITHER, 0, 3, f, g, s);
}

/* option z f o */
static const Core *rule_option(Call *k) {
  Checker *c = k->c;
  const Value *ot = NULL;
  const Value *res = k->hint;
  const Core *o = try_infer(c, k->args[2], &ot);
  const Core *z;
  const Core *f;
  if (o != NULL && val_is(ot, OP_OPTION)) {
    const Value *dom = lam_domain(c, k->args[1]);
    if (dom != NULL && !dim_sort(dom) && !conv_values(c->m, c->level, ot->args[0], dom)) {
      Diag saved = *c->m->diag;
      const Value *want = tyop(c, OP_OPTION, 1, dom, NULL, NULL);
      const Core *o2 = check(c, k->args[2], want);
      if (o2 != NULL) {
        o = o2;
        ot = want;
      } else {
        restore_diag(c, &saved);
      }
    }
  }
  if (o == NULL) {
    const Value *ft = NULL;
    if (try_infer(c, k->args[1], &ft) != NULL && ft != NULL && ft->kind == VAL_PI) {
      if (!reject_dim(c, ft->dom, "Option"))
        return NULL;
      ot = tyop(c, OP_OPTION, 1, ft->dom, NULL, NULL);
      o = check(c, k->args[2], ot);
    } else if (res != NULL && !dim_sort(res) && k->args[1]->kind == TERM_LAM && k->args[1]->left == NULL &&
               term_count(k->args[1]) == 1u &&
               k->args[1]->right != NULL && k->args[1]->right->kind == TERM_VAR &&
               strcmp(k->args[1]->right->name, term_name(k->args[1], 0)) == 0) {
      ot = tyop(c, OP_OPTION, 1, res, NULL, NULL);
      o = check(c, k->args[2], ot);
    } else {
      o = infer(c, k->args[2], &ot);
    }
  }
  if (o == NULL)
    return NULL;
  if (!val_is(ot, OP_OPTION))
    return nul(FAIL(c, "TYPE_MISMATCH", "option needs a value of type Option A, found a term of type %s", show(c, ot)));
  if (res != NULL) {
    if (!reject_dim(c, res, "option"))
      return NULL;
    z = check(c, k->args[0], res);
    f = z == NULL ? NULL : check(c, k->args[1], val_arrow(c->m, ot->args[0], res));
  } else {
    Diag saved = *c->m->diag;
    z = infer(c, k->args[0], &res);
    if (z != NULL && !reject_dim(c, res, "option"))
      return NULL;
    f = z == NULL ? NULL : check(c, k->args[1], val_arrow(c->m, ot->args[0], res));
    if (f == NULL) {
      Diag err1 = *c->m->diag;
      const Value *res2 = NULL;
      const Core *f2;
      const Core *z2;
      restore_diag(c, &saved);
      f2 = fn_into(c, k->args[1], ot->args[0], NULL, &res2);
      if (f2 != NULL && !reject_dim(c, res2, "option"))
        return NULL;
      z2 = f2 == NULL ? NULL : check(c, k->args[0], res2);
      if (z2 != NULL) {
        z = z2;
        f = f2;
        res = res2;
      } else {
        restore_diag(c, &err1);
      }
    }
  }
  if (f == NULL || !reject_dim(c, res, "option"))
    return NULL;
  k->type = res;
  return op3(c, OP_OPTION_ELIM, 0, 3, z, f, o);
}

/* The type of case I of elim with the motive PV on a value of type ST:
   (a : A) -> P (inl a), (b : B) -> P (inr b), or P unit. */
static const Value *elim_case(Checker *c, const Value *pv, const Value *st, uint32_t i) {
  const Value *x = val_var(c->m, c->level);
  if (val_is(st, OP_UNIT))
    return apply_value(c->m, pv, tyop(c, OP_UNIT_VAL, 0, NULL, NULL, NULL));
  return here(c, core_bind(c, CORE_PI, i == 0u ? "a" : "b", quote_value(c->m, c->level, st->args[i]),
                           quote_value(c->m, c->level + 1u, apply_value(c->m, pv, tyop(c, i == 0u ? OP_INL : OP_INR, 1, x, NULL, NULL)))));
}

/* A printed motive has no binder annotation. Its domain can instead come
   from the scrutinee at the Unit or Sum argument position. */
static const Value *elim_domain(Checker *c, const Term *const *args, uint32_t argc) {
  const Value *dom = lam_domain(c, args[0]);
  uint32_t i;
  if (dom != NULL || args[0]->kind != TERM_LAM || args[0]->left != NULL)
    return dom;
  /* A domain family outside a block: the scrutinee follows one
     case for each constructor. */
  for (i = 2u; i < argc; i++) {
    if (try_infer(c, args[i], &dom) != NULL && val_is(dom, OP_FAMILY) && c->m->families[dom->inst].block_count == 1u && i == c->m->families[dom->inst].ctor_count + 1u)
      return dom;
  }
  for (i = 2u; i < argc && i < 4u; i++) {
    if (try_infer(c, args[i], &dom) != NULL && val_is(dom, i == 2u ? OP_UNIT : OP_SUM))
      return dom;
  }
  return NULL;
}

/* The last domain S of the motive type PT = (x1 : X1) -> .. -> (s : S) ->
   Type k, with *D the number of domains before S. */
static const Value *motive_domain(Checker *c, const Value *pt, uint32_t *d) {
  const Value *v = pt;
  uint32_t n;
  for (n = 0; v != NULL && v->kind == VAL_PI; n++) {
    const Value *cod = closure_apply(c->m, v, val_fresh(c->m, c->level + n, v->dom));
    if (cod != NULL && cod->kind == VAL_UNIV) {
      *d = n;
      return v->dom;
    }
    v = cod;
  }
  return vnul(FAIL(c, "TYPE_MISMATCH", "elim needs a motive of type X -> Type k, found a term of type %s", show(c, pt)));
}

/* A printed motive over the domain family of ST: one bare binder
   for each index, then one for the value. VALS holds the parameters, then
   the index variables before J. *TYPE gets the core of the motive type. */
static const Core *bare_motive(Checker *c, const Term *t, const Value *st, const Value **vals, uint32_t j, const Core **type) {
  Machine *m = c->m;
  const FamilyInfo *f = &m->families[st->inst];
  uint32_t p = f->param_count;
  uint64_t level = 0;
  const Value *dom;
  const Core *domc;
  const Core *ann = NULL;
  const Core *body;
  const Core *cod = NULL;
  *type = NULL;
  if (t->kind != TERM_LAM)
    return nul(FAIL(c, "TYPE_MISMATCH", "the motive of elim on %s needs one binder for each of its %u indices, then one for the value", f->name, (unsigned)f->index_count));
  dom = j < f->index_count ? eval_core(m, env_of(c, vals, p + j), f->index_types[j]) : val_op(m, VAL_OP, OP_FAMILY, st->inst, 0, vals, p + j);
  if (t->left != NULL && (ann = checked_annotation(c, t->left, dom)) == NULL)
    return NULL;
  domc = quote_value(m, c->level, dom);
  if (domc == NULL || !push(c, term_name(t, 0), dom))
    return NULL;
  if (j < f->index_count)
    vals[p + j] = val_var(m, c->level - 1u);
  {
    const Term *rest = term_peel_lam(c, t);
    body = rest == NULL ? NULL : (j < f->index_count ? bare_motive(c, rest, st, vals, j + 1u, &cod) : check_type(c, rest, &level));
  }
  if (body != NULL && j == f->index_count)
    cod = quote_value(m, c->level, val_univ(m, level));
  pop(c);
  *type = cod == NULL ? NULL : core_bind(c, CORE_PI, term_name(t, 0), domc, cod);
  return body == NULL || *type == NULL ? NULL : core_bind(c, CORE_LAM, term_name(t, 0), ann, body);
}

static const Core *elim_on_family(Call *k, const Core *motive, const Value *pt, const Value *st, uint32_t d);

/* elim P c1 .. cn x: the dependent eliminator of Sum A B
   (two cases) and Unit (one case), with the motive P : X -> Type k and the
   type P x. A domain family outside a block goes to elim_on_family.
   Nat, List or a Path has no elim (no K). */
static const Core *rule_elim(Call *k) {
  Checker *c = k->c;
  const Value *st = elim_domain(c, k->args, k->argc);
  const Value *pt = NULL;
  const Value *pv;
  const Core *cores[4] = {NULL, NULL, NULL, NULL};
  const Core *s;
  uint32_t want;
  uint32_t d = 0;
  uint32_t i;
  if (st != NULL && val_is(st, OP_FAMILY) && k->args[0]->kind == TERM_LAM && k->args[0]->left == NULL) {
    const Value **vals = arena_alloc(c->m->arena, ((size_t)st->argc + 1u) * sizeof *vals);
    const Core *ty = NULL;
    for (i = 0; vals != NULL && i < st->argc; i++)
      vals[i] = st->args[i];
    cores[0] = vals == NULL ? nul(FAIL(c, "OOM", "out of memory")) : bare_motive(c, k->args[0], st, vals, 0, &ty);
    pt = here(c, ty);
  } else if (st != NULL && k->args[0]->kind == TERM_LAM && k->args[0]->left == NULL) {
    uint64_t level = 0;
    const Core *body;
    if (!push(c, k->args[0]->name, st))
      return NULL;
    body = check_type(c, k->args[0]->right, &level);
    pop(c);
    cores[0] = core_bind(c, CORE_LAM, k->args[0]->name, NULL, body);
    pt = val_arrow(c->m, st, val_univ(c->m, level));
  } else {
    cores[0] = infer(c, k->args[0], &pt);
  }
  if (cores[0] == NULL)
    return NULL;
  st = motive_domain(c, pt, &d);
  if (st == NULL)
    return NULL;
  if (val_is(st, OP_FAMILY) && c->m->families[st->inst].block_count == 1u)
    return elim_on_family(k, cores[0], pt, st, d);
  if (d != 0u || (!val_is(st, OP_SUM) && !val_is(st, OP_UNIT)))
    return nul(FAIL(c, "TYPE_MISMATCH", "elim needs a motive on Sum A B, Unit or a domain family outside a block, found a motive of type %s", show(c, pt)));
  want = val_is(st, OP_SUM) ? 2u : 1u;
  if (k->argc < want + 2u)
    return nul(FAIL(c, "TYPE_MISMATCH", "elim on %s needs a motive, %u cases and a scrutinee", show(c, st), want));
  s = check(c, k->args[want + 1u], st);
  if (s == NULL)
    return NULL;
  pv = here(c, cores[0]);
  for (i = 0; i < want && cores[i] != NULL; i++)
    cores[i + 1u] = check(c, k->args[i + 1u], elim_case(c, pv, st, i));
  if (cores[want] == NULL)
    return NULL;
  cores[want + 1u] = s;
  k->type = apply_value(c->m, pv, here(c, s));
  k->used = want + 2u;
  return core_op(c, OP_ELIM, want, 0, cores, want + 2u);
}

static const Core *rule_pure(Call *k) {
  Carrier carrier = CARRIER_OPTION;
  const Value *a = NULL;
  if (!carrier_of(k->hint, &carrier, &a))
    return need_type(k, "Option A, List A or Sum E A");
  k->type = k->hint;
  return op3(k->c, OP_PURE, carrier, 1, check(k->c, k->args[0], a), NULL, NULL);
}

/* map f m */
static const Core *rule_map(Call *k) {
  Checker *c = k->c;
  Carrier carrier = CARRIER_OPTION;
  Carrier hint_carrier = CARRIER_OPTION;
  const Value *mt = NULL;
  const Value *a = NULL;
  const Value *b = NULL;
  const Value *hint_elem = NULL;
  const Core *x = carried_arg(k, k->args[1], k->args[0], &mt);
  const Core *f;
  if (x == NULL)
    return NULL;
  if (!carrier_of(mt, &carrier, &a))
    return not_carrier(k, mt);
  f = fn_into(c, k->args[0], a, carrier_of(k->hint, &hint_carrier, &hint_elem) ? hint_elem : NULL, &b);
  k->type = carried(c, mt, b);
  return op3(c, OP_MAP, carrier, 2, f, x, NULL);
}

/* bind m f */
static const Core *rule_bind(Call *k) {
  Checker *c = k->c;
  Carrier carrier = CARRIER_OPTION;
  Carrier result_carrier = CARRIER_OPTION;
  const Value *mt = NULL;
  const Value *a = NULL;
  const Value *b = NULL;
  const Value *res = NULL;
  const Core *x = carried_arg(k, k->args[0], k->args[1], &mt);
  const Core *f;
  if (x == NULL)
    return NULL;
  if (!carrier_of(mt, &carrier, &a))
    return not_carrier(k, mt);
  f = fn_into(c, k->args[1], a, k->hint, &res);
  if (f == NULL)
    return NULL;
  if (!carrier_of(res, &result_carrier, &b) || result_carrier != carrier)
    return nul(FAIL(c, "TYPE_MISMATCH", "bind needs a function into the carrier of %s, found one into %s", show(c, mt), show(c, res)));
  if (carrier == CARRIER_SUM && !conv_values(c->m, c->level, mt->args[0], res->args[0]))
    return nul(FAIL(c, "TYPE_MISMATCH", "bind must preserve the Sum error type %s, found %s", show(c, mt->args[0]), show(c, res->args[0])));
  k->type = res;
  return op3(c, OP_BIND, carrier, 2, x, f, NULL);
}

/* filter p m */
static const Core *rule_filter(Call *k) {
  Checker *c = k->c;
  Carrier carrier = CARRIER_OPTION;
  const Value *mt = NULL;
  const Value *a = NULL;
  const Core *x = carried_arg(k, k->args[1], k->args[0], &mt);
  const Core *p;
  if (x == NULL)
    return NULL;
  if (!carrier_of(mt, &carrier, &a) || carrier == CARRIER_SUM)
    return nul(FAIL(c, "TYPE_MISMATCH", "filter needs a value of type Option A or List A, found a term of type %s", show(c, mt)));
  p = check(c, k->args[0], val_arrow(c->m, a, flag_type(c)));
  k->type = mt;
  return op3(c, OP_FILTER, carrier, 2, p, x, NULL);
}

/* The word language has no symbolic resource polynomials. Only a
   closed, bounded count can drive an iteration. */
static int checked_count(Checker *c, const Core *n) {
  const Value *v = here(c, n);
  if (v == NULL) return 0;
  if (v->kind != VAL_NAT || v->nat > FOLD_LIMIT)
    return FAIL(c, "REFUSE_BUDGET", "iteration needs a closed budget at most %u", FOLD_LIMIT);
  return 1;
}
static const Core *fold_simple(Call *k, const Core *s, const Value *st) {
  Checker *c = k->c;
  const Value *res = k->hint;
  const Core *z;
  int list = val_is(st, OP_LIST);
  const Value *step;
  const Core *f;
  if (res != NULL && !reject_dim(c, res, "fold"))
    return NULL;
  z = res != NULL ? check(c, k->args[1], res) : infer(c, k->args[1], &res);
  if (z == NULL || !reject_dim(c, res, "fold"))
    return NULL;
  step = list ? val_arrow(c->m, st->args[0], val_arrow(c->m, res, res)) : val_arrow(c->m, res, res);
  f = check(c, k->args[0], step);
  k->used = 3u;
  k->type = res;
  if (!list && !checked_count(c, s)) return NULL;
  return op3(c, list ? OP_FOLD_LIST : OP_FOLD_NAT, 0, 3, f, z, s);
}

/* The Pi telescope of the fold case of CTOR around BODY, a core at the
   level c->level + field_count: one argument for each field (a recursive
   field arrives folded, so its type is RES). Field k is the variable at
   level c->level + k, its type at the parameters ENV and the earlier
   fields. A path field `Path F x y` arrives folded, so its
   type is `Path RES x' y'`. */
/* The folded type of a recursive field of type T: the target of its sort
   in a block fold, else RES. */
static const Value *sort_res(const Checker *c, const Core *t, const Value *res) {
  return c->fold_targets != NULL && t != NULL && t->kind == CORE_QUOT && t->op == OP_FAMILY && t->inst >= c->fold_first && t->inst - c->fold_first < c->fold_count ? c->fold_targets[t->inst - c->fold_first] : res;
}

/* The binder position of the field I in a case. An elim case has
   the IH of each recursive, function or path field after the field. */
static uint32_t field_pos(const Checker *c, const CtorInfo *ctor, uint32_t i) {
  uint32_t pos = i;
  uint32_t j;
  for (j = 0; j < i && c->elim_motive != NULL; j++)
    pos += ctor->fields[j].recursive || ctor->fields[j].path || ctor->fields[j].fun ? 1u : 0u;
  return pos;
}

/* The folded type of a function field (b1 : B1) -> ... -> (bn : Bn) -> F ps
   idx in a non-dependent fold case at level AT: (b1 : B1) -> ... -> (bn : Bn)
   -> target. */
static const Core *fun_fold_type(Checker *c, const FieldInfo *field, const Env *env, uint32_t at, const Value *res) {
  Machine *m = c->m;
  uint32_t k = field->fun_arity;
  const Core **doms = arena_alloc(m->arena, (size_t)k * sizeof *doms);
  const char **names = arena_alloc(m->arena, (size_t)k * sizeof *names);
  const Core *cur = field->type;
  const Env *e = env;
  const Core *out;
  uint32_t j;
  int ok = 1;
  if (doms == NULL || names == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (j = 0; j < k && ok; ) {
    uint32_t g = cur->group > 1u ? cur->group : 1u;
    const Value *dv = eval_core(m, e, cur->a);
    uint32_t gi;
    if (dv == NULL)
      return NULL;
    for (gi = 0; gi < g && j < k && ok; gi++, j++) {
      doms[j] = quote_value(m, at + j, dv);
      if (doms[j] == NULL)
        return NULL;
      names[j] = cur->group > 1u && cur->names != NULL ? cur->names[gi] : cur->name;
      e = env_push(m, e, val_fresh(m, at + j, dv));
      ok = e != NULL;
    }
    cur = cur->b;
  }
  if (!ok)
    return NULL;
  out = quote_value(m, at + k, sort_res(c, cur, res));
  for (j = k; j > 0u && out != NULL; j--)
    out = core_bind(c, CORE_PI, names[j - 1u], doms[j - 1u], out);
  return out;
}

static const Value *motive_at(Checker *c, const Value *pv, const Value *t, const Value *x);

/* The IH type of a function field f : (b1 : B1) -> ... -> (bn : Bn) -> F ps
   idx at level AT, a core at AT + 1: (b1 : B1) -> ... -> (bn : Bn)
   -> P idx (f b1 .. bn). */
static const Core *fun_ih_type(Checker *c, const FieldInfo *field, const Env *env, uint32_t at) {
  Machine *m = c->m;
  uint32_t k = field->fun_arity;
  const Core **doms = arena_alloc(m->arena, (size_t)k * sizeof *doms);
  const char **names = arena_alloc(m->arena, (size_t)k * sizeof *names);
  const Core *cur = field->type;
  const Env *e = env;
  const Value *app = val_var(m, at);
  const Core *out;
  uint32_t j;
  int ok = app != NULL;
  if (doms == NULL || names == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (j = 0; j < k && ok; ) {
    uint32_t g = cur->group > 1u ? cur->group : 1u;
    const Value *dv = eval_core(m, e, cur->a);
    uint32_t gi;
    if (dv == NULL)
      return NULL;
    for (gi = 0; gi < g && j < k && ok; gi++, j++) {
      const Value *bv = val_fresh(m, at + 1u + j, dv);
      doms[j] = quote_value(m, at + 1u + j, dv);
      if (doms[j] == NULL)
        return NULL;
      names[j] = cur->group > 1u && cur->names != NULL ? cur->names[gi] : cur->name;
      e = env_push(m, e, bv);
      app = apply_value(m, app, bv);
      ok = e != NULL && app != NULL;
    }
    cur = cur->b;
  }
  if (!ok)
    return NULL;
  out = quote_value(m, at + 1u + k, motive_at(c, c->elim_motive, eval_core(m, e, cur), app));
  for (j = k; j > 0u && out != NULL; j--)
    out = core_bind(c, CORE_PI, names[j - 1u], doms[j - 1u], out);
  return out;
}

/* The motive PV at the indices of the family type T, then at X. */
static const Value *motive_at(Checker *c, const Value *pv, const Value *t, const Value *x) {
  const Value *acc = pv;
  uint32_t i;
  if (t == NULL || x == NULL || pv == NULL)
    return NULL;
  if (!val_is(t, OP_FAMILY))
    return vnul(FAIL(c, "TYPE_MISMATCH", "an elim case needs a value of a domain family here"));
  for (i = c->m->families[t->inst].param_count; i < t->argc && acc != NULL; i++)
    acc = apply_value(c->m, acc, t->args[i]);
  return acc == NULL ? NULL : apply_value(c->m, acc, x);
}

/* The IH of the end E of a path field in an elim case: the variable after
   E. */
static const Value *ih_end(Checker *c, const Value *e) {
  return e != NULL && e->kind == VAL_VAR && e->nat >= c->level ? val_var(c->m, e->nat + 1u) : NULL;
}

/* The IH type of the recursive or path field FIELD of CTOR at the level AT,
   a core at AT + 1: P idx x for a recursive field x, and PathP (fun
   i => P idx (x @ i)) ih0 ih1 for a path field, with ih0 and ih1 the IHs of
   its ends. ENV holds the parameters and the earlier fields. */
static const Core *ih_type(Checker *c, const CtorInfo *ctor, const FieldInfo *field, const Env *env, uint32_t at) {
  Machine *m = c->m;
  const Value *x;
  const Value *r;
  const Env *inner;
  uint32_t e0;
  uint32_t e1;
  const Value *line;
  if (field->fun)
    return fun_ih_type(c, field, env, at);
  x = val_var(m, at);
  if (!field->path)
    return quote_value(m, at + 1u, motive_at(c, c->elim_motive, eval_core(m, env, field->type), x));
  r = val_ivar(m, at + 1u);
  inner = env_push(m, env, r);
  e0 = c->level + field_pos(c, ctor, field->ends[0]);
  e1 = c->level + field_pos(c, ctor, field->ends[1]);
  line = inner == NULL ? NULL : motive_at(c, c->elim_motive, eval_core(m, inner, field->type->b), path_apply(m, x, r, val_var(m, e0), val_var(m, e1)));
  return line == NULL ? NULL : core_ends(c, CORE_PATHP, "_", NULL, quote_value(m, at + 2u, line), quote_value(m, at + 1u, val_var(m, e0 + 1u)), quote_value(m, at + 1u, val_var(m, e1 + 1u)));
}

/* The motive at the constructor INST at the parameters of ST, the field
   variables at their elim case positions and the interval values R0 and
   R1, at the result indices of INST. */
static const Value *elim_res(Checker *c, uint32_t inst, const Value *st, const Value *r0, const Value *r1) {
  Machine *m = c->m;
  const CtorInfo *ctor = &m->ctors[inst];
  const FamilyInfo *f = &m->families[ctor->family];
  uint32_t p = f->param_count;
  uint32_t n = ctor->field_count;
  uint32_t d = ctor->interval_count;
  uint32_t q = ctor->result == NULL ? p : p + f->index_count;
  const Value **a = arena_alloc(m->arena, ((size_t)p + n + d + 1u) * sizeof *a);
  const Value **t = arena_alloc(m->arena, ((size_t)q + 1u) * sizeof *t);
  const Env *env = env_of(c, st->args, p);
  uint32_t i;
  int ok = 1;
  if (a == NULL || t == NULL)
    return vnul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < p; i++) {
    a[i] = st->args[i];
    t[i] = st->args[i];
  }
  /* An empty ENV is NULL (a family without parameters), so only a failed
     push stops the loops. */
  for (i = 0; i < n && ok; i++) {
    a[p + i] = val_var(m, c->level + field_pos(c, ctor, i));
    env = env_push(m, env, a[p + i]);
    ok = env != NULL;
  }
  for (i = p; i < q && ok; i++) {
    t[i] = eval_core(m, env, ctor->result[i - p]);
    ok = t[i] != NULL;
  }
  if (!ok)
    return NULL;
  if (d > 0u)
    a[p + n] = r0;
  if (d > 1u)
    a[p + n + 1u] = r1;
  return motive_at(c, c->elim_motive, val_op(m, VAL_OP, OP_FAMILY, ctor->family, 0, t, q), val_ctor(m, inst, a, p + n + d));
}

/* The line of a path case at R0 and R1: RES in a fold, the motive at the
   constructor in an elim. */
static const Value *line_res(Checker *c, uint32_t inst, const Value *st, const Value *res, const Value *r0, const Value *r1) {
  return c->elim_motive == NULL ? res : elim_res(c, inst, st, r0, r1);
}

static const Core *case_fields(Checker *c, const CtorInfo *ctor, const Env *env, const Value *res, const Core *body) {
  Machine *m = c->m;
  uint32_t n = ctor->field_count;
  const Core **types = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *types);
  const Core **ihs = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *ihs);
  const Core *t = body;
  uint32_t i;
  if (body == NULL)
    return NULL;
  if (types == NULL || ihs == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < n; i++) {
    const FieldInfo *field = &ctor->fields[i];
    uint32_t at = c->level + field_pos(c, ctor, i);
    int ih = c->elim_motive != NULL && (field->recursive || field->path || field->fun);
    /* A recursive field at an index over an earlier recursive field
       arrives folded: the fold is not dependent, so the index goes. An
       elim case keeps the field. */
    if (c->elim_motive == NULL && field->over_recursive && !field->path && !field->recursive && !field->fun)
      return nul(FAIL(c, "HIT_BOUNDARY", "the fold of %s has no case type for the field %s: a field over an earlier recursive field must be Path F x y, with x and y earlier recursive fields", ctor->name, field->name));
    if (c->elim_motive != NULL)
      types[i] = quote_value(m, at, eval_core(m, env, field->type));
    else if (field->fun)
      types[i] = fun_fold_type(c, field, env, at, res);
    else
      types[i] = field->path ? core_ends(c, CORE_PATHP, "_", NULL, quote_value(m, at + 1u, sort_res(c, field->type->b, res)), quote_value(m, at, val_var(m, c->level + field->ends[0])), quote_value(m, at, val_var(m, c->level + field->ends[1]))) : quote_value(m, at, field->recursive ? sort_res(c, field->type, res) : eval_core(m, env, field->type));
    ihs[i] = ih ? ih_type(c, ctor, field, env, at) : NULL;
    env = env_push(m, env, val_var(m, at));
    if (types[i] == NULL || env == NULL || (ih && ihs[i] == NULL))
      return NULL;
  }
  for (i = n; i > 0u && t != NULL; i--) {
    t = ihs[i - 1u] == NULL ? t : core_bind(c, CORE_PI, "ih", ihs[i - 1u], t);
    t = t == NULL ? NULL : core_bind(c, CORE_PI, ctor->fields[i - 1u].name, types[i - 1u], t);
  }
  return t;
}

/* The type of the fold case of CTOR: the fields, then RES. */
static const Value *case_type(Checker *c, const CtorInfo *ctor, const Env *env, const Value *res) {
  return here(c, case_fields(c, ctor, env, res, quote_value(c->m, c->level + ctor->field_count, res)));
}

/* The fold image of V, a boundary value of a path constructor of FAM at the
   field variables. A field variable (a level from c->level up)
   is its folded variable; a point constructor is its case, one of the DONE
   cases in CORES, at the images of its fields. Path fields are mapped
   under a fresh interval binder. ENV and LEVEL include the boundary
   fields and surrounding interval binders to preserve captures. */
static const Value *fold_image(Checker *c, uint32_t fam, const Core *const *cores, uint32_t done, const Value *v, const Env *env, uint32_t level) {
  Machine *m = c->m;
  const FamilyInfo *f = &m->families[fam];
  /* The constructor slots of a block are contiguous. */
  uint32_t base = m->families[f->block_first].first_ctor;
  const CtorInfo *ci;
  const Value *acc;
  uint32_t i;
  if (v == NULL)
    return NULL;
  /* In an elim case the IH of the field at L is at L + 1. */
  if (v->kind == VAL_VAR && v->nat >= c->level)
    return c->elim_motive == NULL ? v : val_var(m, v->nat + 1u);
  /* f a1 .. ak for a function field f: in a fold it is f' a1 .. ak;
     in an elim case it is the IH of f applied to a1 .. ak. */
  if (v->kind == VAL_APP) {
    const Value *head = v;
    while (head != NULL && head->kind == VAL_APP)
      head = head->dom;
    if (head != NULL && head->kind == VAL_VAR && head->nat >= c->level) {
      if (c->elim_motive == NULL)
        return v;
      acc = fold_image(c, fam, cores, done, v->dom, env, level);
      return acc == NULL ? NULL : apply_value(m, acc, v->arg);
    }
  }
  /* p @ r for a path field p in a square: the folded p has
     the same level, and its ends are earlier recursive fields. In an elim
     case it is the IH path at r. */
  if (v->kind == VAL_PAPP && v->dom != NULL && v->dom->kind == VAL_VAR && v->dom->nat >= c->level)
    return c->elim_motive == NULL ? v : path_apply(m, val_var(m, v->dom->nat + 1u), v->arg, ih_end(c, v->argc == 2u ? v->args[0] : NULL), ih_end(c, v->argc == 2u ? v->args[1] : NULL));
  if (!val_is(v, OP_CTOR) || v->inst < base || v->inst - base >= done || m->ctors[v->inst].interval_count != 0u)
    return vnul(FAIL(c, "HIT_BOUNDARY", "the fold cannot map the boundary term %s: a boundary term must be a field, a path field at an interval, or an earlier point constructor", show(c, v)));
  ci = &m->ctors[v->inst];
  acc = here(c, cores[v->inst - base]);
  for (i = 0; i < ci->field_count && acc != NULL; i++) {
    const FieldInfo *field = &ci->fields[i];
    const Value *arg = v->args[f->param_count + i];
    /* An elim case takes the field, then its IH. */
    if (c->elim_motive != NULL && (field->recursive || field->path || field->fun))
      acc = apply_value(m, acc, arg);
    if (field->recursive)
      arg = fold_image(c, fam, cores, done, arg, env, level);
    else if (field->fun) {
      uint32_t k = field->fun_arity;
      const Env *inner = env;
      const Value *app = arg;
      const Core *ft = field->type;
      const char **names = arena_alloc(m->arena, (size_t)k * sizeof *names);
      const Value *image;
      const Core *body;
      uint32_t j;
      int ok = app != NULL;
      if (names == NULL)
        return vnul(FAIL(c, "OOM", "out of memory"));
      for (j = 0; j < k && ok; ) {
        if (ft != NULL && ft->kind == CORE_PI) {
          uint32_t g = ft->group > 1u ? ft->group : 1u;
          uint32_t gi;
          for (gi = 0; gi < g && j < k && ok; gi++, j++) {
            const Value *bv = val_var(m, level + j);
            names[j] = ft->group > 1u && ft->names != NULL && ft->names[gi] != NULL ? ft->names[gi] :
                       (ft->name != NULL ? ft->name : "e");
            inner = env_push(m, inner, bv);
            app = apply_value(m, app, bv);
            ok = inner != NULL && app != NULL;
          }
          ft = ft->b;
        } else {
          const Value *bv = val_var(m, level + j);
          names[j++] = "e";
          inner = env_push(m, inner, bv);
          app = apply_value(m, app, bv);
          ok = inner != NULL && app != NULL;
        }
      }
      image = !ok ? NULL : fold_image(c, fam, cores, done, app, inner, level + k);
      body = image == NULL ? NULL : quote_value(m, level + k, image);
      for (j = k; j > 1u && body != NULL; j--)
        body = core_bind(c, CORE_LAM, names[j - 1u], NULL, body);
      arg = body == NULL ? NULL : val_closure(m, VAL_LAM, names[0], NULL, env, body);
    } else if (field->path) {
      const Value *r = val_ivar(m, level);
      const Env *inner = env_push(m, env, r);
      const Value *at = inner == NULL ? NULL : path_apply(m, arg, r, v->args[f->param_count + field->ends[0]], v->args[f->param_count + field->ends[1]]);
      const Value *image = at == NULL ? NULL : fold_image(c, fam, cores, done, at, inner, level + 1u);
      arg = image == NULL ? NULL : val_closure(m, VAL_PLAM, "_", NULL, env, quote_value(m, level + 1u, image));
    }
    acc = arg == NULL || acc == NULL ? NULL : apply_value(m, acc, arg);
  }
  return acc;
}

/* The fold image of the constructor INST at the parameters of ST, the
   field variables (field k at level c->level + k) and the interval values
   R0 (and R1 at dimension 2). At an end it is the image of the boundary. */
static const Value *case_image(Checker *c, uint32_t inst, const Value *st, const Core *const *cores, uint32_t done, const Value *r0, const Value *r1, uint32_t level) {
  Machine *m = c->m;
  const CtorInfo *ctor = &m->ctors[inst];
  uint32_t p = m->families[ctor->family].param_count;
  uint32_t n = ctor->field_count;
  uint32_t d = ctor->interval_count;
  uint32_t b = field_pos(c, ctor, n);
  const Value **a = arena_alloc(m->arena, ((size_t)p + n + d) * sizeof *a);
  const Env *env = c->env;
  uint32_t i;
  if (a == NULL)
    return vnul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < p; i++)
    a[i] = st->args[i];
  /* An elim case has the IH binders between the fields. */
  for (i = 0; i < n; i++)
    a[p + i] = val_var(m, c->level + field_pos(c, ctor, i));
  for (i = 0; i < b; i++) {
    env = env_push(m, env, val_var(m, c->level + i));
    if (env == NULL)
      return NULL;
  }
  for (i = c->level + b; i < level; i++) {
    env = env_push(m, env, val_ivar(m, i));
    if (env == NULL)
      return NULL;
  }
  a[p + n] = r0;
  if (d == 2u)
    a[p + n + 1u] = r1;
  return fold_image(c, ctor->family, cores, done, val_ctor(m, inst, a, p + n + d), env, level);
}

/* The square type of the fold case of INST at dimension 2, a
   core at L = c->level + field_count:
   PathP (fun (i : I) => PathP (fun (_ : I) => RES) X(i) Y(i)) P Q,
   with X(i) and Y(i) the images at (i, i0) and (i, i1), and P and Q the
   paths fun (j : I) => the image at (i0, j) and (i1, j). For squash0 it is
   Path (Path RES x' y') p' q' (with path eta, R11), so the case type is
   isSet RES (R8 (a)). */
static const Core *square_type(Checker *c, uint32_t inst, const Value *st, const Value *res, const Core *const *cores, uint32_t done) {
  Machine *m = c->m;
  uint32_t l = c->level + field_pos(c, &m->ctors[inst], m->ctors[inst].field_count);
  const Value *i = val_ivar(m, l);
  const Core *x = quote_value(m, l + 1u, case_image(c, inst, st, cores, done, i, val_iend(m, 0), l + 1u));
  const Core *y = x == NULL ? NULL : quote_value(m, l + 1u, case_image(c, inst, st, cores, done, i, val_iend(m, 1), l + 1u));
  const Core *inner = y == NULL ? NULL : core_ends(c, CORE_PATHP, "_", NULL, quote_value(m, l + 2u, line_res(c, inst, st, res, i, val_ivar(m, l + 1u))), x, y);
  const Core *ends[2];
  int side;
  for (side = 0; side < 2; side++) {
    ends[side] = inner == NULL ? NULL : core_bind(c, CORE_PLAM, "_", NULL, quote_value(m, l + 1u, case_image(c, inst, st, cores, done, val_iend(m, side), i, l + 1u)));
    if (ends[side] == NULL)
      return NULL;
  }
  return core_ends(c, CORE_PATHP, "_", NULL, inner, ends[0], ends[1]);
}

/* The type of the fold case of the path constructor INST: (folded fields)
   -> PathP (fun (_ : I) => RES) B0 B1 at dimension 1, with B0 and B1 the
   fold images of the boundary at i0 and i1, or the square type at
   dimension 2. Field k is the variable at level c->level + k: the field in
   the boundary, its folded value in the image. */
static const Value *path_case_type(Checker *c, uint32_t inst, const Value *st, const Value *res, const Core *const *cores, uint32_t done) {
  Machine *m = c->m;
  const CtorInfo *ctor = &m->ctors[inst];
  const Env *env = env_of(c, st->args, m->families[ctor->family].param_count);
  uint32_t l = c->level + field_pos(c, ctor, ctor->field_count);
  const Core *ends[2];
  const Core *t;
  int side;
  if (ctor->interval_count != 1u && ctor->interval_count != 2u)
    return vnul(FAIL(c, "HIT_BOUNDARY", "%s has %u interval fields. A fold supports only paths and squares", ctor->name, (unsigned)ctor->interval_count));
  if (ctor->interval_count == 2u)
    return here(c, case_fields(c, ctor, env, res, square_type(c, inst, st, res, cores, done)));
  for (side = 0; side < 2; side++)
    ends[side] = quote_value(m, l, case_image(c, inst, st, cores, done, val_iend(m, side), NULL, l));
  t = ends[0] == NULL || ends[1] == NULL ? NULL : core_ends(c, CORE_PATHP, "_", NULL, quote_value(m, l + 1u, line_res(c, inst, st, res, val_ivar(m, l), NULL)), ends[0], ends[1]);
  return here(c, case_fields(c, ctor, env, res, t));
}

/* fold case... x over a domain family: one case for each constructor. */
static const Core *fold_family(Call *k, const Core *s, const Value *st) {
  Checker *c = k->c;
  Machine *m = c->m;
  const FamilyInfo *f = &m->families[st->inst];
  const Env *env = env_of(c, st->args, f->param_count);
  const Value *res = k->hint;
  const Core **cores = arena_alloc(m->arena, ((size_t)f->ctor_count + 2u) * sizeof *cores);
  uint32_t j;
  if (cores == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  const Value *ct;
  if (res == NULL && m->ctors[f->first_ctor].field_count == 0u && m->ctors[f->first_ctor].interval_count == 0u)
    cores[0] = infer(c, k->args[0], &res);
  if (res == NULL)
    return nul(FAIL(c, "TYPE_INFER", "fold over %s needs a declared result type here", f->name));
  if (!reject_dim(c, res, "fold"))
    return NULL;
  for (j = 0; j < f->ctor_count; j++) {
    ct = cores[j] != NULL ? NULL : m->ctors[f->first_ctor + j].interval_count == 0u ? case_type(c, &m->ctors[f->first_ctor + j], env, res) : path_case_type(c, f->first_ctor + j, st, res, cores, j);
    cores[j] = cores[j] != NULL ? cores[j] : ct == NULL ? NULL : check(c, k->args[j], ct);
    if (cores[j] == NULL)
      return NULL;
  }
  /* The result type RES goes before the scrutinee: the fold of a formal
     hcomp is an hcomp in RES. */
  cores[f->ctor_count] = quote_value(m, c->level, res);
  cores[f->ctor_count + 1u] = s;
  if (cores[f->ctor_count] == NULL)
    return NULL;
  k->used = f->ctor_count + 1u;
  k->type = res;
  return core_op(c, OP_FOLD_FAMILY, st->inst, 0, cores, f->ctor_count + 2u);
}

/* elim P c1 .. cn x over the domain family of ST outside a block:
   the motive type PT is (idx) -> F params idx -> Type k, with D the
   index count. Each case takes the fields, with the IH of a recursive or
   path field after it. The type is P idx' x. The motive goes in
   c->elim_motive only while a case type is built, not while a case is
   checked, so a fold or elim in a case is not in elim mode. */
static const Core *elim_on_family(Call *k, const Core *motive, const Value *pt, const Value *st, uint32_t d) {
  Checker *c = k->c;
  Machine *m = c->m;
  const FamilyInfo *f = &m->families[st->inst];
  uint32_t p = f->param_count;
  uint32_t want = f->ctor_count;
  const Core **cores = arena_alloc(m->arena, ((size_t)want + 2u) * sizeof *cores);
  const Value *xt = NULL;
  const Value *v = pt;
  const Value *pv;
  const Env *env;
  const Core *s;
  uint32_t j;
  int ok;
  if (cores == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  if (f->index_count != d)
    return nul(FAIL(c, "TYPE_MISMATCH", "elim on %s needs a motive over its %u indices, then a value, found a motive of type %s", f->name, (unsigned)f->index_count, show(c, pt)));
  if (k->argc < want + 2u)
    return nul(FAIL(c, "TYPE_MISMATCH", "elim on %s needs a motive, %u cases and a scrutinee", f->name, (unsigned)want));
  s = infer(c, k->args[want + 1u], &xt);
  if (s == NULL)
    return NULL;
  if (!val_is(xt, OP_FAMILY) || xt->inst != st->inst)
    return nul(FAIL(c, "TYPE_MISMATCH", "elim with a motive on %s needs a scrutinee of %s, found a term of type %s", f->name, f->name, show(c, xt)));
  /* The parameters of the motive domain are the scrutinee parameters; the
     motive takes the index types, then the family at its own indices. */
  env = env_of(c, xt->args, p);
  for (j = 0; j < p; j++) {
    if (!conv_values(m, c->level + d, st->args[j], xt->args[j]))
      return nul(FAIL(c, "TYPE_MISMATCH", "the motive of elim has the type %s, but the scrutinee has the type %s", show(c, pt), show(c, xt)));
  }
  for (j = 0; j < d && v != NULL; j++) {
    const Value *it = eval_core(m, env, f->index_types[j]);
    if (it == NULL || v->kind != VAL_PI || !conv_values(m, c->level + j, v->dom, it))
      return nul(FAIL(c, "TYPE_MISMATCH", "the motive of elim on %s must take its indices, then a value, found a motive of type %s", f->name, show(c, pt)));
    env = env_push(m, env, val_var(m, c->level + j));
    v = env == NULL ? NULL : closure_apply(m, v, val_var(m, c->level + j));
  }
  for (j = 0; j < d && v != NULL; j++) {
    if (!conv_values(m, c->level + d, st->args[p + j], val_var(m, c->level + j)))
      return nul(FAIL(c, "TYPE_MISMATCH", "the motive of elim on %s must take its indices, then a value at those indices, found a motive of type %s", f->name, show(c, pt)));
  }
  pv = v == NULL ? NULL : here(c, motive);
  cores[0] = motive;
  for (j = 0, ok = pv != NULL; ok && j < want; j++) {
    uint32_t inst = f->first_ctor + j;
    const CtorInfo *ctor = &m->ctors[inst];
    const Value *ct;
    c->elim_motive = pv;
    ct = ctor->interval_count != 0u ? path_case_type(c, inst, xt, NULL, cores + 1, j) : here(c, case_fields(c, ctor, env_of(c, xt->args, p), NULL, quote_value(m, c->level + field_pos(c, ctor, ctor->field_count), elim_res(c, inst, xt, NULL, NULL))));
    c->elim_motive = NULL;
    cores[j + 1u] = ct == NULL ? NULL : check(c, k->args[j + 1u], ct);
    ok = cores[j + 1u] != NULL;
  }
  if (!ok)
    return NULL;
  cores[want + 1u] = s;
  k->type = motive_at(c, pv, xt, here(c, s));
  k->used = want + 2u;
  return k->type == NULL ? NULL : core_op(c, OP_ELIM, want, st->inst + 1u, cores, want + 2u);
}

/* The case of the constructor slot J of the block fold of ST into the
   TARGETS of the sorts from FIRST. The constructor slots start at
   BASE; CORES holds the TOTAL cases. */
static int block_case(Call *k, const Value *st, const Value *const *targets, uint32_t first, uint32_t base, const Core **cores, uint32_t total, uint32_t j) {
  Checker *c = k->c;
  Machine *m = c->m;
  const CtorInfo *ctor = &m->ctors[base + j];
  const Value *res = targets[ctor->family - first];
  const Value *ct;
  c->fold_targets = targets;
  c->fold_first = first;
  c->fold_count = m->families[first].block_count;
  ct = ctor->interval_count == 0u ? case_type(c, ctor, env_of(c, st->args, m->families[first].param_count), res) : path_case_type(c, base + j, st, res, cores, total);
  c->fold_targets = NULL;
  cores[j] = ct == NULL ? NULL : check(c, k->args[c->fold_count + j], ct);
  return cores[j] != NULL;
}

/* fold T1 .. Tn case... x over a block of n sorts: one target type
   for each sort, then one case for each constructor of each sort in slot
   order, then x. A recursive field of a sort arrives folded at the target
   of that sort. The point cases are checked first, so a boundary can name
   a point constructor of a later sort. The core holds the cases, the n
   targets, the target of x and x. */
static const Core *fold_block(Call *k, const Core *s, const Value *st) {
  Checker *c = k->c;
  Machine *m = c->m;
  const FamilyInfo *f = &m->families[st->inst];
  uint32_t first = f->block_first;
  uint32_t n = f->block_count;
  const FamilyInfo *last = &m->families[first + n - 1u];
  uint32_t base = m->families[first].first_ctor;
  uint32_t total = last->first_ctor + last->ctor_count - base;
  const Value **targets = arena_alloc(m->arena, (size_t)n * sizeof *targets);
  const Core **cores = arena_alloc(m->arena, ((size_t)total + n + 2u) * sizeof *cores);
  uint32_t j;
  int pass;
  if (targets == NULL || cores == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  if (k->argc != n + total + 1u)
    return nul(FAIL(c, "TYPE_MISMATCH", "fold over the block of %s needs %u target types, one case for each of its %u constructors, and the value; found %u arguments", f->name, (unsigned)n, (unsigned)total, (unsigned)k->argc));
  /* Every case is instantiated with the scrutinee's parameters. Check
     that those parameters inhabit the telescope of every block sort. */
  for (j = 0; j < n; j++) {
    const FamilyInfo *sort = &m->families[first + j];
    uint32_t p;
    if (sort->param_count != f->param_count)
      return nul(FAIL(c, "TYPE_MISMATCH", "fold over the block of %s needs the same parameter telescope for every sort", f->name));
    for (p = 0; p < f->param_count; p++) {
      const Env *env = env_of(c, st->args, p);
      if (!expect(c, eval_core(m, env, f->param_types[p]), eval_core(m, env, sort->param_types[p])))
        return NULL;
    }
  }
  memset(cores, 0, ((size_t)total + n + 2u) * sizeof *cores);
  for (j = 0; j < n; j++) {
    uint64_t level = 0;
    cores[total + j] = check_type(c, k->args[j], &level);
    targets[j] = cores[total + j] == NULL ? NULL : here(c, cores[total + j]);
    if (targets[j] == NULL)
      return NULL;
  }
  for (pass = 0; pass < 2; pass++)
    for (j = 0; j < total; j++)
      if ((m->ctors[base + j].interval_count != 0u) == (pass == 1) && !block_case(k, st, targets, first, base, cores, total, j))
        return NULL;
  cores[total + n] = cores[total + (st->inst - first)];
  cores[total + n + 1u] = s;
  k->used = n + total + 1u;
  k->type = targets[st->inst - first];
  return core_op(c, OP_FOLD_FAMILY, st->inst, 0, cores, total + n + 2u);
}

static int simple_scrutinee(const Value *t) {
  return val_is(t, OP_NAT) || val_is(t, OP_LIST);
}

/* FAM is a sort of the block whose fields are checked. */
static int in_block(const Checker *c, uint32_t fam) {
  return c->self != NO_FAMILY && fam >= c->self && fam - c->self < c->self_count;
}

/* fold takes its scrutinee last, so the scrutinee type sets the arity. */
static const Core *rule_fold(Call *k) {
  Checker *c = k->c;
  const Value *st = NULL;
  const Core *s = try_infer(c, k->args[k->argc - 1u], &st);
  uint32_t fam = val_is(st, OP_FAMILY) ? st->inst : NO_FAMILY;
  if (s != NULL && fam != NO_FAMILY) {
    /* The constructor slots of a block are reserved before its
       constructors are checked, so the test is the block. */
    if (in_block(c, fam))
      return nul(FAIL(c, "HIT_BOUNDARY", "a constructor boundary cannot fold %s before all of its constructors are checked", c->m->families[fam].name));
    if (c->m->families[fam].block_count > 1u) {
      k->hint = k->outer;
      return fold_block(k, s, st);
    }
  }
  if (s != NULL && fam != NO_FAMILY && c->m->families[fam].ctor_count + 1u == k->argc) {
    k->hint = k->outer;
    return fold_family(k, s, st);
  }
  if (s != NULL && k->argc == 3u && simple_scrutinee(st)) {
    k->hint = k->outer;
    return fold_simple(k, s, st);
  }
  s = k->argc > 3u ? try_infer(c, k->args[2], &st) : NULL;
  if (s != NULL && simple_scrutinee(st)) {
    k->hint = NULL;
    return fold_simple(k, s, st);
  }
  s = infer(c, k->args[k->argc - 1u], &st);
  return s == NULL ? NULL : nul(FAIL(c, "TYPE_MISMATCH", "fold needs a case per constructor of %s", show(c, st)));
}

/* unfold g limit seed, with g : S -> Option (Prod A S). */
static const Core *rule_unfold(Call *k) {
  Checker *c = k->c;
  const Value *st = NULL;
  const Value *a;
  const Core *seed;
  const Core *limit;
  const Core *g;
  if (!val_is(k->hint, OP_LIST))
    return need_type(k, "List A");
  a = k->hint->args[0];
  st = lam_domain(c, k->args[0]);
  if (st != NULL && !reject_dim(c, st, "unfold state"))
    return NULL;
  seed = st != NULL ? check(c, k->args[2], st) : infer(c, k->args[2], &st);
  if (seed == NULL || !reject_dim(c, st, "unfold state"))
    return NULL;
  limit = check(c, k->args[1], nat_type(c));
  g = limit == NULL ? NULL : check(c, k->args[0], val_arrow(c->m, st, tyop(c, OP_OPTION, 1, tyop(c, OP_PROD, 2, a, st, NULL), NULL, NULL)));
  k->type = k->hint;
  if (!checked_count(c, limit)) return NULL;
  return op3(c, OP_UNFOLD, 0, 3, g, limit, seed);
}

/* The binder name of a path abstraction made from a path type: the name of
   its line, or `i` for the constant line `_` of Path. The printed term must
   name the variable that its body uses. */
static const char *path_binder(const char *name) {
  return name == NULL || strcmp(name, "_") == 0 ? "i" : name;
}

/* 1 when the type value V contains Type 1 (or higher), which cannot
   support composition in this two-universe kernel. Fails closed at
   EVAL_DEPTH_LIMIT so deep folded types cannot bypass HCOMP_UNIVERSE. */
#define LARGE_UNIV_SLOTS 512u

typedef struct {
  const Value *v;
  uint32_t lvl;
} UnivMemo;

static int has_large_univ_rec(Checker *c, const Value *v, uint32_t lvl, unsigned depth, UnivMemo *memo) {
  uint32_t i, slot;
  if (v == NULL || c->m->diag->set)
    return 0;
  if (c->m->fuel == 0u) {
    FAIL(c, "EVAL_FUEL", "the evaluation takes more than %u steps", EVAL_FUEL_STEPS);
    return 0;
  }
  c->m->fuel--;
  if (depth >= EVAL_DEPTH_LIMIT)
    return 1;
  switch (v->kind) {
  case VAL_NAT:
  case VAL_VAR:
  case VAL_IVAL:
  case VAL_DVAL:
  case VAL_FACE:
    return 0;
  case VAL_UNIV:
    return v->nat >= 1u;
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
    if (v->op == OP_GLUE || v->op == OP_FIN || v->op == OP_NONZERO ||
        v->op == OP_ADD_FITS || v->op == OP_MUL_FITS)
      return 0;
    if (v->op == OP_FAMILY && v->inst < c->m->family_count &&
        c->m->families[v->inst].universe >= UNIVERSE_MAX)
      return 1;
    break;
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_LAM:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_APP:
  case VAL_PAPP:
    break;
  }
  slot = (v->serial ^ (lvl * 2654435761u)) & (LARGE_UNIV_SLOTS - 1u);
  if (memo[slot].v == v && memo[slot].lvl == lvl)
    return 0;
  switch (v->kind) {
  case VAL_PI:
  case VAL_SIGMA: {
    uint32_t rem = v->group > 1u ? v->group - v->group_pos : 1u;
    const Value *cur = v;
    if (has_large_univ_rec(c, v->dom, lvl, depth + 1u, memo))
      return 1;
    if (c->m->diag->set)
      return 0;
    for (i = 0; i < rem && cur != NULL; i++)
      cur = closure_apply(c->m, cur, val_fresh(c->m, lvl + i, v->dom));
    if (c->m->diag->set)
      return 0;
    if (has_large_univ_rec(c, cur, lvl + rem, depth + 1u, memo))
      return 1;
    break;
  }
  case VAL_LAM: {
    uint32_t rem = v->group > 1u ? v->group - v->group_pos : 1u;
    const Value *cur = v;
    if (v->dom != NULL && has_large_univ_rec(c, v->dom, lvl, depth + 1u, memo))
      return 1;
    if (c->m->diag->set)
      return 0;
    for (i = 0; i < rem && cur != NULL; i++)
      cur = closure_apply(c->m, cur, val_fresh(c->m, lvl + i, v->dom));
    if (c->m->diag->set)
      return 0;
    if (has_large_univ_rec(c, cur, lvl + rem, depth + 1u, memo))
      return 1;
    break;
  }
  case VAL_PLAM:
  case VAL_PATHP: {
    const Value *body = closure_apply(c->m, v, val_ivar(c->m, lvl));
    if (c->m->diag->set)
      return 0;
    if (has_large_univ_rec(c, body, lvl + 1u, depth + 1u, memo))
      return 1;
    break;
  }
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
    if (val_is(v, OP_SYSTEM)) {
      for (i = 0; i + 1u < v->argc; i += 2u) {
        const Value *br = val_sys_branch_at(c->m, v->args[i + 1u], v->args[i], val_ivar(c->m, lvl));
        if (c->m->diag->set)
          return 0;
        if (has_large_univ_rec(c, br, lvl + 1u, depth + 1u, memo))
          return 1;
        if (c->m->diag->set)
          return 0;
      }
      break;
    }
    for (i = 0; i < v->argc; i++) {
      if (has_large_univ_rec(c, v->args[i], lvl, depth + 1u, memo))
        return 1;
      if (c->m->diag->set)
        return 0;
    }
    break;
  case VAL_APP:
  case VAL_PAPP:
    if (has_large_univ_rec(c, v->dom, lvl, depth + 1u, memo))
      return 1;
    if (c->m->diag->set)
      return 0;
    if (has_large_univ_rec(c, v->arg, lvl, depth + 1u, memo))
      return 1;
    break;
  case VAL_NAT:
  case VAL_VAR:
  case VAL_IVAL:
  case VAL_DVAL:
  case VAL_FACE:
  case VAL_UNIV:
    break;
  }
  if (!c->m->diag->set) {
    memo[slot].v = v;
    memo[slot].lvl = lvl;
  }
  return 0;
}

static int has_large_univ(Checker *c, const Value *v, uint32_t lvl, unsigned depth) {
  UnivMemo memo[LARGE_UNIV_SLOTS];
  memset(memo, 0, sizeof memo);
  return has_large_univ_rec(c, v, lvl, depth, memo);
}

/* Inversion is the lid of a square. It requires a constant family.
   The path and its two verified endpoints are weakened under both
   binders, with the tube coordinate innermost. */
static const Core *rule_sym(Call *k) {
  Checker *c = k->c;
  const Value *pt = NULL;
  const Core *p = infer_path(k, 0, &pt);
  const Value *a, *pv;
  const Core *i, *left, *right, *walls[4], *box[4];
  uint32_t l = c->level;
  if (!p) return NULL;
  pv = here(c, p);
  a = closure_apply(c->m, pt, val_iend(c->m, 0));
  if (!conv_values(c->m, l + 1u, a, closure_apply(c->m, pt, val_ivar(c->m, l))))
    return nul(FAIL(c, "TYPE_MISMATCH", "sym needs a fixed family"));
  if (has_large_univ(c, a, l, 0))
    return nul(FAIL(c, "HCOMP_UNIVERSE", "composition in a universe requires Type 0"));
  if (c->m->diag->set)
    return NULL;
  i = core_index(c, CORE_VAR, 0);
  left = op3(c, OP_IS_END, 0, 1, i, NULL, NULL);
  right = op3(c, OP_IS_END, 1, 1, i, NULL, NULL);
  walls[0] = left;
  walls[1] = core_bind(c, CORE_PLAM, "j", NULL,
    core_ends(c, CORE_PAPP, NULL, quote_value(c->m, l + 2u, pv), i,
      quote_value(c->m, l + 2u, pt->args[0]), quote_value(c->m, l + 2u, pt->args[1])));
  walls[2] = right;
  walls[3] = core_bind(c, CORE_PLAM, "j", NULL, quote_value(c->m, l + 2u, pt->args[0]));
  box[0] = quote_value(c->m, l + 1u, a);
  box[1] = op3(c, OP_FACE_JOIN, 0, 2, left, right, NULL);
  box[2] = core_op(c, OP_SYSTEM, 0, 0, walls, 4);
  box[3] = quote_value(c->m, l + 1u, pt->args[0]);
  k->type = here(c, core_ends(c, CORE_PATHP, "_", NULL, box[0],
    quote_value(c->m, l, pt->args[1]), quote_value(c->m, l, pt->args[0])));
  return core_bind(c, CORE_PLAM, "i", NULL, core_op(c, OP_HCOMP, 0, 0, box, 4));
}

static const Core *rule_dim(Call *k) {
  Checker *c = k->c;
  Op op = k->b->op;
  uint32_t n = k->b->arity;
  const Value *dom = tyop(c, op == OP_IS_END || op == OP_INTERVAL ? OP_INTERVAL : OP_DIRECTED,
                          0, NULL, NULL, NULL);
  const Core *x = n ? check(c, k->args[0], dom) : NULL;
  const Core *y = n == 2 && x ? check(c, k->args[1], dom) : NULL;
  k->type = tyop(c, k->b->result, 0, NULL, NULL, NULL);
  if (op == OP_INTERVAL)
    return core_iop(c, k->b->part ? CORE_IJOIN : CORE_IMEET, x, y);
  return op3(c, op, k->b->part, n, x, y, NULL);
}

/* The legacy closed flags i0/i1 mean empty/full. An open position
   must be explicitly tested, and a face can never be used as a value. */
static const Core *check_face(Checker *c, const Term *t) {
  const Value *type = NULL;
  const Core *v = infer(c, t, &type);
  if (!v) return NULL;
  if (val_is(type, OP_INTERVAL) && (v->kind == CORE_IZERO || v->kind == CORE_IONE))
    return op3(c, OP_IS_END, 1, 1, v, NULL, NULL);
  if (!val_is(type, OP_FACE))
    return nul(FAIL(c, "DIM_KIND", "a system needs an endpoint test"));
  return v;
}

static const Core *rule_coe(Call *k) {
  Checker *c = k->c;
  uint64_t level = 0;
  const Core *args[4];
  const Core *line = check_line(c, k->args[0], &level);
  if (!line) return NULL;
  args[0] = core_bind(c, CORE_PLAM, path_binder(k->args[0]->name), NULL, line);
  args[1] = check(c, k->args[1], interval_type(c));
  args[2] = args[1] ? check(c, k->args[2], interval_type(c)) : NULL;
  if (!args[2]) return NULL;
  args[3] = check(c, k->args[3], at(c, line, here(c, args[1])));
  k->type = at(c, line, here(c, args[2]));
  return core_op(c, OP_COE, 0, 0, args, 4);
}

static const Core *rule_cong(Call *k) {
  Checker *c = k->c;
  const Value *pt = NULL;
  const Value *ft = NULL;
  const Value *i = val_ivar(c->m, c->level);
  const Core *p = infer_path(k, 1, &pt);
  const Core *f = p == NULL ? NULL : try_infer(c, k->args[0], &ft);
  const Value *fv;
  const Value *pv;
  const Core *line;
  const Core *body;
  if (p == NULL)
    return NULL;
  if (f == NULL) {
    ft = k->hint != NULL && k->hint->kind == VAL_PATHP ? val_arrow(c->m, closure_apply(c->m, pt, val_iend(c->m, 0)), closure_apply(c->m, k->hint, val_iend(c->m, 0))) : NULL;
    f = ft != NULL ? check(c, k->args[0], ft) : infer(c, k->args[0], &ft);
  }
  if (f == NULL)
    return NULL;
  if (ft == NULL || ft->kind != VAL_PI)
    return nul(FAIL(c, "TYPE_NOT_FUNCTION", "cong needs a function, found a term of type %s", show(c, ft)));
  if (!conv_values(c->m, c->level + 1u, closure_apply(c->m, pt, i), ft->dom))
    return nul(FAIL(c, "TYPE_MISMATCH", "cong needs a path in %s, found a term of type %s", show(c, ft->dom), show(c, pt)));
  fv = here(c, f);
  pv = here(c, p);
  line = quote_value(c->m, c->level + 1u, closure_apply(c->m, ft, path_apply(c->m, pv, i, pt->args[0], pt->args[1])));
  k->type = here(c, core_ends(c, CORE_PATHP, pt->name, NULL, line, quote_value(c->m, c->level, apply_value(c->m, fv, pt->args[0])), quote_value(c->m, c->level, apply_value(c->m, fv, pt->args[1]))));
  body = core_app(c, core_index(c, CORE_VAR, 2), core_ends(c, CORE_PAPP, NULL, core_index(c, CORE_VAR, 1), core_index(c, CORE_VAR, 0), quote_value(c->m, c->level + 3u, pt->args[0]), quote_value(c->m, c->level + 3u, pt->args[1])));
  return core_app(c, core_app(c, core_bind(c, CORE_LAM, "g", NULL, core_bind(c, CORE_LAM, "q", NULL, core_bind(c, CORE_PLAM, path_binder(pt->name), NULL, body))), f), p);
}

/* funExt h is (fun g => fun i => fun x => g x @ i) h, for
   h : (x : A) -> PathP L a b, of type
   PathP (fun i => (x : A) -> L[i]) (fun x => a) (fun x => b). */
static const Core *rule_funext(Call *k) {
  Checker *c = k->c;
  const Value *ht = NULL;
  const Core *h = infer(c, k->args[0], &ht);
  const char *x;
  const Value *cod;
  const Value *at_x;
  const Value *inner;
  const Core *sort = NULL;
  const Core *line;
  const Core *body;
  if (h == NULL)
    return NULL;
  cod = ht != NULL && ht->kind == VAL_PI ? closure_apply(c->m, ht, val_fresh(c->m, c->level, ht->dom)) : NULL;
  if (cod == NULL || cod->kind != VAL_PATHP)
    return nul(FAIL(c, "TYPE_MISMATCH", "funExt needs a function into paths (x : A) -> PathP L a b, found a term of type %s", show(c, ht)));
  x = ht->name != NULL ? ht->name : "x";
  if (val_is(ht->dom, OP_INTERVAL) || val_is(ht->dom, OP_DIRECTED)) {
    sort = op3(c, ht->dom->op, 0, 0, NULL, NULL, NULL);
    if (sort == NULL)
      return NULL;
  }
  /* The line: i at LEVEL, x at LEVEL + 1. */
  at_x = closure_apply(c->m, ht, val_fresh(c->m, c->level + 1u, ht->dom));
  /* The body: h at LEVEL, i at LEVEL + 1, x at LEVEL + 2. */
  inner = closure_apply(c->m, ht, val_fresh(c->m, c->level + 2u, ht->dom));
  if (at_x == NULL || inner == NULL || at_x->kind != VAL_PATHP || inner->kind != VAL_PATHP)
    return nul(FAIL(c, "INTERNAL", "funExt: the codomain of %s is not a path type at each argument", show(c, ht)));
  line = core_bind(c, CORE_PI, x, quote_value(c->m, c->level + 1u, ht->dom), quote_value(c->m, c->level + 2u, closure_apply(c->m, at_x, val_ivar(c->m, c->level))));
  k->type = here(c, core_ends(c, CORE_PATHP, cod->name, NULL, line,
    core_bind(c, CORE_LAM, x, sort, quote_value(c->m, c->level + 1u, cod->args[0])),
    core_bind(c, CORE_LAM, x, sort, quote_value(c->m, c->level + 1u, cod->args[1]))));
  body = core_ends(c, CORE_PAPP, NULL, core_app(c, core_index(c, CORE_VAR, 2), core_index(c, CORE_VAR, 0)), core_index(c, CORE_VAR, 1), quote_value(c->m, c->level + 3u, inner->args[0]), quote_value(c->m, c->level + 3u, inner->args[1]));
  return core_app(c, core_bind(c, CORE_LAM, "g", NULL, core_bind(c, CORE_PLAM, path_binder(cod->name), NULL, core_bind(c, CORE_LAM, x, sort, body))), h);
}

/* TRANSP_LINE: the line names its interval variable in the message. */
static const Core *transp_line_fail(Checker *c, const char *name, const Value *face, const Core *line) {
  const Value *v = at(c, line, val_ivar(c->m, c->level));
  const char *f = show(c, face);
  const char *zero = show(c, at(c, line, val_iend(c->m, 0)));
  const char *bound;
  if (!push_interval(c, path_binder(name)))
    return NULL;
  bound = show(c, v);
  pop(c);
  return nul(FAIL(c, "TRANSP_LINE", "the line of transp must be constant where %s holds, but it is %s at %s and %s at i0", f, bound, path_binder(name), zero));
}

/* transp (fun i => A) phi a takes a : A[i0] to A[i1]. For each
   conjunction in the face phi, the type at a fresh position must
   agree with A[i0] after applying the face map. */
static const Core *rule_transp(Call *k) {
  Checker *c = k->c;
  uint64_t level = 0;
  const Core *line = check_line(c, k->args[0], &level);
  const Core *phi = line == NULL ? NULL : check_face(c, k->args[1]);
  const Core *a = phi == NULL ? NULL : check(c, k->args[2], at(c, line, val_iend(c->m, 0)));
  const Value *face = a == NULL ? NULL : face_norm(c->m, here(c, phi));
  const Env *e = NULL;
  uint32_t j;
  if (face == NULL)
    return NULL;
  for (j = 0; j < face->conj_count; j++) {
    if (!env_face(c->m, c->env, &face->conj[j], &e))
      return NULL;
    if (!conv_values(c->m, c->level + 1u, eval_core(c->m, env_push(c->m, e, val_ivar(c->m, c->level)), line), eval_core(c->m, env_push(c->m, e, val_iend(c->m, 0)), line)))
      return transp_line_fail(c, k->args[0]->name, face, line);
  }
  k->type = at(c, line, val_iend(c->m, 1));
  return op3(c, OP_TRANSP, 0, 3, core_bind(c, CORE_PLAM, path_binder(k->args[0]->name), NULL, line), phi, a);
}

/* A branch `k -> t` of a system: the core of its key, the face normal
   form of the key and the core of its body (under the tube binder). */
typedef struct {
  const Term *term;
  const Core *key;
  const Value *face;
  const Core *body;
} Branch;

static uint32_t system_size(const Term *sys) {
  uint32_t n = 0;
  for (; sys != NULL && sys->left != NULL; sys = sys->right)
    n++;
  return n;
}

/* The body core BODY at the interval value R, in the env E. */
static const Value *branch_at(Checker *c, const Env *e, const Core *body, const Value *r) {
  const Env *with = env_push(c->m, e, r);
  return with == NULL ? NULL : eval_core(c->m, with, body);
}

/* Split disjunctive keys before elaboration: inferred arguments can be
   different on each conjunction, so each one needs its own body core. */
static Branch *split_branches(Checker *c, const Branch *bs, uint32_t n, uint32_t *count) {
  Branch *out;
  Value *face;
  uint32_t i;
  uint32_t j;
  uint32_t k = 0;
  *count = 0;
  for (i = 0; i < n; i++) {
    uint32_t pieces = bs[i].face->conj_count ? bs[i].face->conj_count : 1u;
    if (pieces > FACE_LIMIT - *count) {
      FAIL(c, "FACE_LIMIT", "too many face restrictions");
      return NULL;
    }
    *count += pieces;
  }
  out = arena_alloc(c->m->arena, ((size_t)*count + 1u) * sizeof *out);
  if (out == NULL) {
    FAIL(c, "OOM", "out of memory");
    return NULL;
  }
  for (i = 0; i < n; i++) {
    if (bs[i].face->conj_count <= 1u) {
      out[k++] = bs[i];
      continue;
    }
    for (j = 0; j < bs[i].face->conj_count; j++) {
      face = arena_alloc(c->m->arena, sizeof *face);
      if (face == NULL) {
        FAIL(c, "OOM", "out of memory");
        return NULL;
      }
      *face = *bs[i].face;
      face->conj = &bs[i].face->conj[j];
      face->conj_count = 1;
      out[k] = bs[i];
      out[k].face = face;
      out[k].key = quote_value(c->m, c->level, face);
      if (out[k].key == NULL)
        return NULL;
      k++;
    }
  }
  return out;
}

/* The body of B against A, with the tube binder NAME, under its single
   conjunction. A key with no conjunction checks in the plain context.
   NAME is NULL for a binder that no term can use (Glue and glue). */
static const Core *check_wall(Checker *c, const char *name, const Core *a, const Branch *b, int dependent) {
  const Env *saved = c->env;
  const Scope *scope = c->scope;
  const Scope *s;
  Scope *copy;
  const Scope **tail;
  const Scope *acted;
  const Core *type;
  const Env *e;
  const Core *core = NULL;
  const Core *one;
  uint32_t n = b->face->conj_count > 0 ? b->face->conj_count : 1u;
  uint32_t j;
  for (j = 0; j < n; j++) {
    e = saved;
    if (b->face->conj_count > 0 && !env_face(c->m, saved, &b->face->conj[j], &e))
      return NULL;
    acted = NULL;
    tail = &acted;
    for (s = scope; s != NULL; s = s->next) {
      type = quote_value(c->m, c->level, s->type);
      copy = arena_alloc(c->m->arena, sizeof *copy);
      if (type == NULL || copy == NULL)
        return nul(c->m->diag->set ? 0 : FAIL(c, "OOM", "out of memory"));
      *copy = *s;
      copy->type = eval_core(c->m, e, type);
      if (copy->type == NULL)
        return NULL;
      *tail = copy;
      tail = &copy->next;
    }
    *tail = NULL;
    c->scope = acted;
    c->env = e;
    if (!push_interval(c, name)) {
      c->env = saved;
      c->scope = scope;
      return NULL;
    }
    one = check(c, b->term->right, eval_core(c->m, dependent ? c->env : e, a));
    pop(c);
    c->env = saved;
    c->scope = scope;
    if (one == NULL)
      return NULL;
    core = core == NULL ? one : core;
  }
  return core;
}

/* SYSTEM_OVERLAP: the branches X and Y agree at a fresh i on each
   conjunction of JOINT, the meet of their faces. */
static int hcomp_overlap(Checker *c, const char *name, const Value *joint, const Branch *x, const Branch *y) {
  const Value *i = val_ivar(c->m, c->level);
  const Env *e = NULL;
  const Value *vx;
  const Value *vy;
  const char *sx;
  const char *sy;
  uint32_t j;
  if (joint == NULL)
    return 0;
  for (j = 0; j < joint->conj_count; j++) {
    if (!env_face(c->m, c->env, &joint->conj[j], &e))
      return 0;
    vx = branch_at(c, e, x->body, i);
    vy = branch_at(c, e, y->body, i);
    if (vx == NULL || vy == NULL)
      return 0;
    if (!conv_values(c->m, c->level + 1u, vx, vy)) {
      if (!push_interval(c, path_binder(name)))
        return 0;
      sx = show(c, vx);
      sy = show(c, vy);
      pop(c);
      return FAIL(c, "SYSTEM_OVERLAP", "the branches for %s and %s must agree where both keys hold, but they are %s and %s", show(c, here(c, x->key)), show(c, here(c, y->key)), sx, sy);
    }
  }
  return 1;
}

static const Core *hcomp_branch(Checker *c, const char *name, const Core *a, const Branch *b) {
  return check_wall(c, name, a, b, 0);
}

/* Each wall starts at the cap, including a fill from the upper end. */
static int hcomp_cap(Checker *c, const Core *u0, const Branch *b, const Core *start) {
  const Env *e = NULL;
  const Value *at0;
  const Value *base;
  uint32_t j;
  for (j = 0; j < b->face->conj_count; j++) {
    if (!env_face(c->m, c->env, &b->face->conj[j], &e))
      return 0;
    at0 = branch_at(c, e, b->body, eval_core(c->m, e, start));
    base = eval_core(c->m, e, u0);
    if (at0 == NULL || base == NULL)
      return 0;
    if (!conv_values(c->m, c->level, at0, base))
      return FAIL(c, "HCOMP_CAP", "the wall for %s starts at %s, expected %s", show(c, here(c, b->key)), show(c, at0), show(c, base));
  }
  return 1;
}

/* The branches of the system body of TUBE. Each key is a face
   and face-normalized. The join of the keys must be the face PHI
   (SYSTEM_COVER). A disjunctive key gives a branch for each conjunction
   (split_branches). *COUNT gets the number of branches. hcomp, Glue and
   glue use this. */
static Branch *system_branches(Checker *c, const Term *tube, const Value *phi, uint32_t *count) {
  uint32_t n = system_size(tube->right);
  Branch *bs = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *bs);
  const Value *join = face_norm(c->m, val_iend(c->m, 0));
  const Value *pf;
  const Term *cell;
  uint32_t i;
  if (bs == NULL) {
    FAIL(c, "OOM", "out of memory");
    return NULL;
  }
  for (cell = tube->right, i = 0; i < n; cell = cell->right, i++) {
    bs[i].term = cell->left;
    bs[i].key = check_face(c, cell->left->left);
    bs[i].face = face_norm(c->m, here(c, bs[i].key));
    if (bs[i].face == NULL)
      return NULL;
    join = face_join(c->m, join, bs[i].face);
  }
  pf = face_norm(c->m, phi);
  if (join == NULL || pf == NULL)
    return NULL;
  if (!conv_values(c->m, c->level, join, pf)) {
    FAIL(c, "SYSTEM_COVER", "the keys of the system must cover %s, but their join is %s", show(c, pf), show(c, join));
    return NULL;
  }
  return split_branches(c, bs, n, count);
}

/* SYSTEM_OVERLAP for each pair of the N checked branches BS. */
static int system_overlaps(Checker *c, const char *name, const Branch *bs, uint32_t n) {
  uint32_t i;
  uint32_t j;
  for (i = 0; i < n; i++)
    for (j = i + 1u; j < n; j++)
      if (!hcomp_overlap(c, name, face_meet(c->m, bs[i].face, bs[j].face), &bs[i], &bs[j]))
        return 0;
  return 1;
}

/* The OP_SYSTEM core of the N checked branches BS: each key, then its body
   under the path binder NAME. */
static const Core *system_core(Checker *c, const char *name, const Branch *bs, uint32_t n) {
  const Core **sys = arena_alloc(c->m->arena, (2u * (size_t)n + 1u) * sizeof *sys);
  uint32_t i;
  if (sys == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < n; i++) {
    sys[2u * i] = bs[i].key;
    sys[2u * i + 1u] = core_bind(c, CORE_PLAM, name, NULL, bs[i].body);
  }
  return core_op(c, OP_SYSTEM, 0, 0, sys, 2u * n);
}

/* hcomp and comp go from zero to one. hfill names both positions.
   In comp, the wall lives in the moving fiber at the tube binder. */
static const Core *rule_hcomp(Call *k) {
  Checker *c = k->c;
  int dep = k->b->op == OP_COMP;
  uint32_t off = k->b->op == OP_HFILL ? 2u : 0u;
  const Term *tube = k->args[2u + off];
  uint64_t level = 0;
  const Core *a = dep ? check_line(c, k->args[0], &level) : check_type(c, k->args[0], &level);
  const Core *start, *end, *phi, *base, *args[6];
  const Value *av;
  Branch *bs;
  uint32_t i, n = 0;
  if (!a) return NULL;
  start = off ? check(c, k->args[1], interval_type(c)) : new_core(c, CORE_IZERO);
  end = off ? check(c, k->args[2], interval_type(c)) : new_core(c, CORE_IONE);
  if (!start || !end) return NULL;
  av = dep ? at(c, a, here(c, start)) : here(c, a);
  if (!av) return NULL;
  if (level >= UNIVERSE_MAX)
    return nul(FAIL(c, "HCOMP_UNIVERSE", "composition in a universe requires Type 0"));
  phi = check_face(c, k->args[1u + off]);
  if (!phi) return NULL;
  if (tube->kind != TERM_LAM || term_count(tube) != 1u || (tube->left != NULL && !is_interval(c, tube->left))
      || tube->right == NULL || tube->right->kind != TERM_SYSTEM)
    return nul(FAIL(c, "DIM_KIND", "a tube needs a system over an equality dimension"));
  bs = system_branches(c, tube, here(c, phi), &n);
  if (!bs) return NULL;
  for (i = 0; i < n; i++) {
    bs[i].body = check_wall(c, tube->name, a, &bs[i], dep);
    if (!bs[i].body) return NULL;
  }
  if (!system_overlaps(c, tube->name, bs, n)) return NULL;
  base = check(c, k->args[3u + off], av);
  if (!base) return NULL;
  for (i = 0; i < n; i++)
    if (!hcomp_cap(c, base, &bs[i], start)) return NULL;
  args[0] = dep ? core_bind(c, CORE_PLAM, path_binder(k->args[0]->name), NULL, a) : a;
  args[1] = phi;
  args[2] = system_core(c, path_binder(tube->name), bs, n);
  args[3] = base;
  args[4] = start;
  args[5] = end;
  k->type = dep ? at(c, a, here(c, end)) : av;
  return core_op(c, k->b->op, 0, 0, args, 4u + off);
}

/* GLUE_BINDER: the tube of Glue and glue is fun (_ : I) => [ k -> t, ... ].
   The binder must be _, so a branch cannot use it and an outer i stays
   visible. The branches check under a binder with no name (see
   glue_branch), so a branch cannot use the name _ for it. */
static int glue_tube(Call *k, const Term *tube) {
  Checker *c = k->c;
  if (tube->kind != TERM_LAM || term_count(tube) != 1u || (tube->left != NULL && !is_interval(c, tube->left)) || tube->right == NULL || tube->right->kind != TERM_SYSTEM)
    return FAIL(c, "TYPE_MISMATCH", "the tube of %s must be a system abstraction fun (_ : I) => [ phi -> t, ... ]", k->b->name);
  if (tube->name != NULL && strcmp(tube->name, "_") != 0)
    return FAIL(c, "GLUE_BINDER", "the tube binder of %s must be _, found %s; a branch of %s cannot use the tube variable", k->b->name, tube->name, k->b->name);
  return 1;
}

/* Sigma (T : Type 0) (Equiv T A), the type of a Glue branch, for the type
   AV in the current context. Equiv is the domain definition. */
static const Core *equiv_sigma(Checker *c, const Value *av) {
  uint32_t d = find_def(c->m, "Equiv");
  const Core *equiv;
  if (d == NO_DEF)
    return nul(FAIL(c, "NAME_UNKNOWN", "Glue needs the domain definition Equiv, which is not declared"));
  equiv = core_app(c, core_app(c, core_index(c, CORE_GLOBAL, d), core_index(c, CORE_VAR, 0)), quote_value(c->m, c->level + 1u, av));
  return core_bind(c, CORE_QUOT, "T", core_leaf(c, CORE_UNIV, 0), equiv);
}

/* GLUE_EQUIV: the branch B of Glue A phi sys is pack T e of type SIGMA,
   that is Sigma (T : Type 0) (Equiv T A), where its key holds. A failure
   of this check becomes GLUE_EQUIV, with the first code and message. */
static const Core *glue_branch(Checker *c, const Core *sigma, const Value *av, const Branch *b) {
  char inner[sizeof c->m->diag->msg];
  const char *code;
  Diag clean = *c->m->diag;
  const Core *body = hcomp_branch(c, NULL, sigma, b);
  if (body != NULL || !c->m->diag->set)
    return body;
  code = c->m->diag->code != NULL ? c->m->diag->code : "-";
  if (kept_failure(code))
    return NULL;
  snprintf(inner, sizeof inner, "%s", c->m->diag->msg);
  *c->m->diag = clean;
  return nul(FAIL(c, "GLUE_EQUIV", "the branch for %s must be pack T e with T : Type 0 and e : Equiv T %s: %s: %s", show(c, here(c, b->key)), show(c, av), code, inner));
}

/* Glue A phi (fun (_ : I) => [ k0 -> pack T0 e0, ... ]), with A : Type 0,
   phi : I, each key k : I in the outer context and each branch of type
   Sigma (T : Type 0) (Equiv T A) where its key holds, of type
   Type 0. The keys cover phi (SYSTEM_COVER), each branch is an
   equivalence into A (GLUE_EQUIV) and two branches agree where both keys
   hold (SYSTEM_OVERLAP). The core is OP_GLUE (A, phi, sys), with sys as
   hcomp keeps it. */
static const Core *rule_glue(Call *k) {
  Checker *c = k->c;
  const Term *tube = k->args[2];
  const Core *a = check(c, k->args[0], val_univ(c->m, 0));
  const Value *av = here(c, a);
  const Core *phi = av == NULL ? NULL : check_face(c, k->args[1]);
  const Core *sigma;
  const Core *args[3];
  Branch *bs;
  uint32_t n = 0;
  uint32_t i;
  if (phi == NULL || !glue_tube(k, tube))
    return NULL;
  sigma = equiv_sigma(c, av);
  bs = sigma == NULL ? NULL : system_branches(c, tube, here(c, phi), &n);
  if (bs == NULL)
    return NULL;
  for (i = 0; i < n; i++) {
    bs[i].body = glue_branch(c, sigma, av, &bs[i]);
    if (bs[i].body == NULL)
      return NULL;
  }
  if (!system_overlaps(c, "_", bs, n))
    return NULL;
  args[0] = a;
  args[1] = phi;
  args[2] = system_core(c, "_", bs, n);
  k->type = val_univ(c->m, 0);
  return core_op(c, OP_GLUE, 0, 0, args, 3);
}

/* GLUE_BOUNDARY: on each conjunction of the face of B, unglue of the
   branch t of glue is the base A0. G is the expected Glue type. A key of G
   holds there, so unglue t is witness e t. */
static int glue_boundary(Checker *c, const Value *g, const Core *a0, const Branch *b) {
  const Core *args[4];
  const Core *un;
  const Env *e = NULL;
  const Value *vu;
  const Value *va;
  uint32_t j;
  for (j = 0; j < 3u; j++)
    args[j] = quote_value(c->m, c->level + 1u, g->args[j]);
  args[3] = b->body;
  un = core_op(c, OP_UNGLUE, 0, 0, args, 4);
  if (un == NULL)
    return 0;
  for (j = 0; j < b->face->conj_count; j++) {
    if (!env_face(c->m, c->env, &b->face->conj[j], &e))
      return 0;
    vu = branch_at(c, e, un, val_iend(c->m, 1));
    va = eval_core(c->m, e, a0);
    if (vu == NULL || va == NULL)
      return 0;
    if (!conv_values(c->m, c->level, vu, va))
      return FAIL(c, "GLUE_BOUNDARY", "unglue of the branch for %s must be the base of glue where its key holds, but it is %s and the base is %s", show(c, here(c, b->key)), show(c, vu), show(c, va));
  }
  return 1;
}

/* A total or empty face has already reduced the type to the active
   branch or base. Only the checked presentation that produced this
   particular value can justify glue or unglue. A convertible type from
   another declaration need not carry the same equivalence. */
static const Value *glue_presentation(const Value *type) {
  if (type == NULL)
    return NULL;
  return type->glue != NULL ? type->glue->raw : type;
}

/* glue (fun (_ : I) => [ k0 -> t0, ... ]) a against Glue A phi sys,
   in check mode only. The keys cover phi (SYSTEM_COVER), each branch t is
   a term of the Glue type where its key holds, that is of T, two branches
   agree where both keys hold (SYSTEM_OVERLAP), a : A and unglue t is a
   where the key of t holds (GLUE_BOUNDARY). The core is OP_GLUE_ELEM (phi,
   sys, a). */
/* Return the branch type T of Glue type G on single-conjunction FACE,
   without re-evaluating the outer Glue (so outer GlueRec does not leak
   onto T and any nested Glue on T keeps its own presentation). */
static const Value *glue_branch_type(Checker *c, const Value *g, const Value *face) {
  const Value *sys = g->args[2];
  uint32_t m;
  if (face->conj_count == 0u)
    return g->args[0];
  for (m = 0; m + 1u < sys->argc; m += 2u) {
    if (face_implies_val(c->m, face, sys->args[m])) {
      const Value *b = val_sys_branch_at(c->m, sys->args[m + 1u], face, val_iend(c->m, 1));
      return val_sigma_part(c->m, b, 0);
    }
  }
  return g->args[0];
}

static const Core *rule_glue_elem(Call *k) {
  Checker *c = k->c;
  const Value *g = glue_presentation(k->hint);
  const Term *tube = k->args[0];
  const Core *a;
  const Core *args[3];
  Branch *bs;
  uint32_t n = 0;
  uint32_t i;
  if (!val_is(g, OP_GLUE) || g->argc != 3u)
    return need_type(k, "Glue A phi sys");
  if (!glue_tube(k, tube))
    return NULL;
  bs = system_branches(c, tube, g->args[1], &n);
  if (bs == NULL)
    return NULL;
  for (i = 0; i < n; i++) {
    const Value *bt = glue_branch_type(c, g, bs[i].face);
    const Core *tc = bt == NULL ? NULL : quote_value(c->m, c->level, glue_presentation(bt));
    bs[i].body = tc == NULL ? NULL : hcomp_branch(c, NULL, tc, &bs[i]);
    if (bs[i].body == NULL)
      return NULL;
  }
  if (!system_overlaps(c, "_", bs, n))
    return NULL;
  a = check(c, k->args[1], g->args[0]);
  if (a == NULL)
    return NULL;
  for (i = 0; i < n; i++)
    if (!glue_boundary(c, g, a, &bs[i]))
      return NULL;
  args[0] = quote_value(c->m, c->level, g->args[1]);
  args[1] = system_core(c, "_", bs, n);
  args[2] = a;
  k->type = k->hint;
  return core_op(c, OP_GLUE_ELEM, 0, 0, args, 3);
}

/* unglue g, with g of the type Glue A phi sys, of type A. The core
   keeps A, phi and sys, as p @ r keeps its ends, because a neutral
   carries no type. The type of g must be a Glue type (UNGLUE_TYPE). The
   core is OP_UNGLUE (A, phi, sys, g). */
static const Core *rule_unglue(Call *k) {
  Checker *c = k->c;
  const Value *gt = NULL;
  const Core *g = infer(c, k->args[0], &gt);
  const Core *args[4];
  uint32_t i;
  if (g == NULL)
    return NULL;
  gt = glue_presentation(gt);
  if (!val_is(gt, OP_GLUE) || gt->argc != 3u)
    return nul(FAIL(c, "UNGLUE_TYPE", "unglue needs a term of a type Glue A phi sys, found a term of type %s", show(c, gt)));
  for (i = 0; i < 3u; i++)
    args[i] = quote_value(c->m, c->level, gt->args[i]);
  args[3] = g;
  k->type = gt->args[0];
  return core_op(c, OP_UNGLUE, 0, 0, args, 4);
}

/* natSub, natEq and the like: each argument has the type
   former ARG. */
static const Core *rule_prim(Call *k, Op arg) {
  Checker *c = k->c;
  const Value *t = tyop(c, arg, 0, NULL, NULL, NULL);
  const Core *x = check(c, k->args[0], t);
  const Core *y = x == NULL || k->b->arity < 2u ? NULL : check(c, k->args[1], t);
  k->type = k->b->result == OP_OPTION ? tyop(c, OP_OPTION, 1, t, NULL, NULL) : tyop(c, k->b->result, 0, NULL, NULL, NULL);
  return k->b->arity < 2u ? op3(c, k->b->op, 0, 1, x, NULL, NULL) : op3(c, k->b->op, 0, 2, x, y, NULL);
}

static const Core *rule_fin(Call *k) {
  const Core *n = check(k->c, k->args[0], nat_type(k->c));
  k->type = val_univ(k->c->m, 0);
  return op3(k->c, OP_FIN, 0, 1, n, NULL, NULL);
}

/* finAdd n a b, finNeg n a: n : Nat, each other argument : Fin n, the
   result : Fin n. */
static const Core *rule_fin_op(Call *k) {
  Checker *c = k->c;
  const Core *n = check(c, k->args[0], nat_type(c));
  const Value *fin = n == NULL ? NULL : tyop(c, OP_FIN, 1, here(c, n), NULL, NULL);
  const Core *x = fin == NULL ? NULL : check(c, k->args[1], fin);
  const Core *y = x == NULL || k->b->arity < 3u ? NULL : check(c, k->args[2], fin);
  k->type = k->b->rule == RULE_FIN_VALUE ? nat_type(c) : fin;
  return op3(c, k->b->op, 0, k->b->arity, n, x, y);
}

/* NonZero refines Nat. */
static int nonzero_base(const Value *t) {
  return val_is(t, OP_NAT);
}

/* NonZero Nat lives in Type 0. */
static const Core *rule_nonzero(Call *k) {
  const Core *t = rule_type1(k);
  const Value *v = here(k->c, t);
  if (v == NULL)
    return NULL;
  if (!nonzero_base(v->args[0]))
    return nul(FAIL(k->c, "TYPE_MISMATCH", "NonZero takes Nat, found %s", show(k->c, v->args[0])));
  return t;
}

/* nonZero tests a word and returns Option (NonZero Nat). */
static const Core *rule_nonzero_of(Call *k) {
  Checker *c = k->c;
  const Value *a = val_is(k->hint, OP_OPTION) && val_is(k->hint->args[0], OP_NONZERO) ? k->hint->args[0]->args[0] : NULL;
  const Core *x = a != NULL ? check(c, k->args[0], a) : infer(c, k->args[0], &a);
  if (x == NULL)
    return NULL;
  if (!nonzero_base(a))
    return nul(FAIL(c, "TYPE_MISMATCH", "nonZero needs a Nat, found a term of type %s", show(c, a)));
  k->type = tyop(c, OP_OPTION, 1, tyop(c, OP_NONZERO, 1, a, NULL, NULL), NULL, NULL);
  return op3(c, OP_NONZERO_OF, 0, 1, x, NULL, NULL);
}

/* nonZeroValue x: x : NonZero A, the result A. */
static const Core *rule_nonzero_value(Call *k) {
  Checker *c = k->c;
  const Value *t = nonzero_base(k->hint) ? tyop(c, OP_NONZERO, 1, k->hint, NULL, NULL) : NULL;
  const Core *x = t != NULL ? check(c, k->args[0], t) : infer(c, k->args[0], &t);
  if (x == NULL)
    return NULL;
  if (!val_is(t, OP_NONZERO))
    return nul(FAIL(c, "TYPE_MISMATCH", "nonZeroValue needs a term of type NonZero Nat or NonZero Int, found a term of type %s", show(c, t)));
  k->type = t->args[0];
  return op3(c, OP_NONZERO_VALUE, 0, 1, x, NULL, NULL);
}

/* natDiv a d and natMod a d: d : NonZero Nat, the
   result Nat. The divisor type makes each one total. */
static const Core *rule_div(Call *k) {
  Checker *c = k->c;
  const Value *base = tyop(c, OP_NAT, 0, NULL, NULL, NULL);
  const Core *x = check(c, k->args[0], base);
  const Core *d = x == NULL ? NULL : check(c, k->args[1], tyop(c, OP_NONZERO, 1, base, NULL, NULL));
  k->type = base;
  return op3(c, k->b->op, 0, 2, x, d, NULL);
}

/* AddFits a b and MulFits a b take two naturals. The
   result : Type 0. A value is the evidence that a + b (a * b) is at most
   2^64 - 1. */
static const Core *rule_fits_type(Call *k) {
  Checker *c = k->c;
  const Core *a = check(c, k->args[0], nat_type(c));
  const Core *b = a == NULL ? NULL : check(c, k->args[1], nat_type(c));
  k->type = val_univ(c->m, 0);
  return op3(c, k->b->op, 0, 2, a, b, NULL);
}

/* The evidence type of the kit word of K at the values of the checked
   operands A and B. NULL when an operand did not check. */
static const Value *fits_type(Call *k, const Core *a, const Core *b) {
  const Value *x = b == NULL ? NULL : here(k->c, a);
  const Value *y = x == NULL ? NULL : here(k->c, b);
  return y == NULL ? NULL : tyop(k->c, k->b->result, 2, x, y, NULL);
}

/* addFits a b and mulFits a b: a b : Nat, the result Option (AddFits a b).
   This is the test at run time. */
static const Core *rule_fits_of(Call *k) {
  Checker *c = k->c;
  const Core *a = check(c, k->args[0], nat_type(c));
  const Core *b = a == NULL ? NULL : check(c, k->args[1], nat_type(c));
  const Value *t = fits_type(k, a, b);
  if (t == NULL)
    return NULL;
  k->type = tyop(c, OP_OPTION, 1, t, NULL, NULL);
  return op3(c, k->b->op, 0, 2, a, b, NULL);
}

/* natAdd a b w and natMul a b w: a b : Nat, w : AddFits a b (MulFits a b),
   the result Nat. The evidence type makes each one total. */
static const Core *rule_nat_fits(Call *k) {
  Checker *c = k->c;
  const Core *a = check(c, k->args[0], nat_type(c));
  const Core *b = a == NULL ? NULL : check(c, k->args[1], nat_type(c));
  const Value *t = fits_type(k, a, b);
  const Core *w = t == NULL ? NULL : check(c, k->args[2], t);
  k->type = nat_type(c);
  return op3(c, k->b->op, 0, 3, a, b, w);
}

/* The literal proof fits checks only where the
   type AddFits a b or MulFits a b is wanted, a and b are literals after
   evaluation, and the result is at most 2^64 - 1. */
static const Core *rule_fits(Call *k) {
  Checker *c = k->c;
  const Value *h = k->hint;
  int add = val_is(h, OP_ADD_FITS);
  const char *test = add ? "addFits" : "mulFits";
  if (!add && !val_is(h, OP_MUL_FITS))
    return need_type(k, "AddFits a b or MulFits a b");
  if (h->args[0]->kind != VAL_NAT || h->args[1]->kind != VAL_NAT)
    return nul(FAIL(c, "REFUSE_TRAP", "fits is not a value of %s: an operand is not a literal: use %s a b, which gives an Option", show(c, h), test));
  if (add ? h->args[1]->nat > UINT64_MAX - h->args[0]->nat
          : h->args[0]->nat != 0u && h->args[1]->nat > UINT64_MAX / h->args[0]->nat)
    return nul(FAIL(c, "REFUSE_TRAP", "fits is not a value of %s: the %s is above 18446744073709551615: use %s a b, which gives an Option", show(c, h), add ? "sum" : "product", test));
  k->type = h;
  return op3(c, OP_FITS, 0, 0, NULL, NULL, NULL);
}

/* flagIf / boolIf b yes no */
static const Core *rule_cond_if(Call *k, Op cond_op, Op if_op) {
  Checker *c = k->c;
  const Value *res = k->hint;
  const Core *b = check(c, k->args[0], tyop(c, cond_op, 0, NULL, NULL, NULL));
  const Core *yes;
  const Core *no;
  if (b == NULL)
    return NULL;
  if (res != NULL) {
    if (!reject_dim(c, res, k->b->name))
      return NULL;
    yes = check(c, k->args[1], res);
    no = yes == NULL ? NULL : check(c, k->args[2], res);
  } else {
    Diag saved = *c->m->diag;
    yes = infer(c, k->args[1], &res);
    if (yes != NULL && !reject_dim(c, res, k->b->name))
      return NULL;
    no = yes == NULL ? NULL : check(c, k->args[2], res);
    if (no == NULL) {
      Diag err1 = *c->m->diag;
      const Value *res2 = NULL;
      const Core *no2;
      const Core *yes2;
      restore_diag(c, &saved);
      no2 = infer(c, k->args[2], &res2);
      if (no2 != NULL && !reject_dim(c, res2, k->b->name))
        return NULL;
      yes2 = no2 == NULL ? NULL : check(c, k->args[1], res2);
      if (yes2 != NULL) {
        yes = yes2;
        no = no2;
        res = res2;
      } else {
        restore_diag(c, &err1);
      }
    }
  }
  if (no == NULL || !reject_dim(c, res, k->b->name))
    return NULL;
  k->type = res;
  return op3(c, if_op, 0, 3, b, yes, no);
}

static const Core *rule_flag_if(Call *k) {
  return rule_cond_if(k, OP_FLAG, OP_FLAG_IF);
}

/* The fiber is checked before erasing the mark. Even an open cell
   must have this exact telescope, including the indices of evidence. */
static const Core *rule_realize(Call *k) {
  Checker *c = k->c;
  uint64_t level = 0;
  const Core *type = check_type(c, k->args[0], &level);
  const Value *fiber = here(c, type);
  const Value *marks, *cell;
  const Core *qtype, *rep;
  if (fiber == NULL)
    return NULL;
  if (!quotient_type(c->m, fiber))
    return nul(FAIL(c, "REFUSE_QUOTIENT", "realize needs a known data presentation"));
  marks = tyop(c, OP_FIN, 1, val_nat(c->m, 2), NULL, NULL);
  cell = tyop(c, OP_PROD, 2, marks, fiber, NULL);
  if (cell == NULL)
    return NULL;
  rep = check(c, k->args[1], cell);
  if (rep == NULL)
    return NULL;
  qtype = quote_value(c->m, c->level, fiber);
  if (qtype == NULL)
    return NULL;
  k->type = fiber;
  return op3(c, OP_REALIZE, 0, 2, qtype, rep, NULL);
}

static const Core *rule(Call *k) {
  switch (k->b->rule) {
  case RULE_REALIZE:
    return rule_realize(k);
  case RULE_TYPE0:
    k->type = val_univ(k->c->m, 0);
    return op3(k->c, k->b->op, 0, 0, NULL, NULL, NULL);
  case RULE_VALUE0:
    k->type = tyop(k->c, k->b->result, 0, NULL, NULL, NULL);
    return op3(k->c, k->b->op, 0, 0, NULL, NULL, NULL);
  case RULE_TYPE1:
    return rule_type1(k);
  case RULE_TYPE2:
    return rule_type2(k);
  case RULE_INTERVAL:
    return nul(FAIL(k->c, "DIM_KIND", "I and D are binder sorts, not data types"));
  case RULE_DIM:
    return rule_dim(k);
  case RULE_COE:
    return rule_coe(k);
  case RULE_FIN_VALUE:
    return rule_fin_op(k);
  case RULE_IEND:
    k->type = interval_type(k->c);
    return new_core(k->c, k->b->part == 0u ? CORE_IZERO : CORE_IONE);
  case RULE_PATHP:
    return rule_pathp(k);
  case RULE_PATH:
    return rule_path(k);
  case RULE_PAIR:
    return rule_pair(k);
  case RULE_INJ:
    return rule_inj(k);
  case RULE_EMPTY:
    return rule_empty(k);
  case RULE_SOME:
    return rule_some(k);
  case RULE_CONS:
    return rule_cons(k);
  case RULE_PACK:
    return rule_pack(k);
  case RULE_REFL:
    return rule_refl(k);
  case RULE_PART:
    return rule_part(k);
  case RULE_SIGMA_PART:
    return rule_sigma_part(k);
  case RULE_EITHER:
    return rule_either(k);
  case RULE_ELIM:
    return rule_elim(k);
  case RULE_OPTION:
    return rule_option(k);
  case RULE_PURE:
    return rule_pure(k);
  case RULE_MAP:
    return rule_map(k);
  case RULE_BIND:
    return rule_bind(k);
  case RULE_FILTER:
    return rule_filter(k);
  case RULE_FOLD:
    return rule_fold(k);
  case RULE_UNFOLD:
    return rule_unfold(k);
  case RULE_SYM:
    return rule_sym(k);
  case RULE_CONG:
    return rule_cong(k);
  case RULE_FUNEXT:
    return rule_funext(k);
  case RULE_TRANSP:
    return rule_transp(k);
  case RULE_HCOMP:
    return rule_hcomp(k);
  case RULE_GLUE:
    return rule_glue(k);
  case RULE_GLUE_ELEM:
    return rule_glue_elem(k);
  case RULE_UNGLUE:
    return rule_unglue(k);
  case RULE_NAT2:
    return rule_prim(k, OP_NAT);
  case RULE_FIN_OP:
    return rule_fin_op(k);
  case RULE_FIN:
    return rule_fin(k);
  case RULE_FLAG_IF:
    return rule_flag_if(k);
  case RULE_NONZERO:
    return rule_nonzero(k);
  case RULE_NONZERO_OF:
    return rule_nonzero_of(k);
  case RULE_NONZERO_VALUE:
    return rule_nonzero_value(k);
  case RULE_DIV:
    return rule_div(k);
  case RULE_FITS_TYPE:
    return rule_fits_type(k);
  case RULE_FITS:
    return rule_fits(k);
  case RULE_FITS_OF:
    return rule_fits_of(k);
  case RULE_NAT_FITS:
    return rule_nat_fits(k);
  }
  return NULL;
}

/* Checks the first N family arguments ARGS: the parameters, then the
   indices, each at the values of the arguments before it. VALS gets
   their values. */
static int check_params(Checker *c, const FamilyInfo *f, uint32_t n, const Term *const *args, const Core **cores, const Value **vals) {
  uint32_t i;
  for (i = 0; i < n; i++) {
    const Core *t = i < f->param_count ? f->param_types[i] : f->index_types[i - f->param_count];
    cores[i] = check(c, args[i], eval_core(c->m, env_of(c, vals, i), t));
    vals[i] = here(c, cores[i]);
    if (vals[i] == NULL)
      return 0;
  }
  return 1;
}

static const Core *family_app(Call *k, uint32_t fam) {
  Checker *c = k->c;
  const FamilyInfo *f = &c->m->families[fam];
  uint32_t n = f->param_count + f->index_count;
  const Core **cores = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *cores);
  const Value **vals = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *vals);
  if (cores == NULL || vals == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  if (!check_params(c, f, n, k->args, cores, vals))
    return NULL;
  k->type = val_univ(c->m, f->universe);
  return core_op(c, OP_FAMILY, fam, 0, cores, n);
}

/* A constructor takes the family parameters (the indices), then its fields,
   then its interval arguments (a path constructor). */
static const Core *ctor_app(Call *k, uint32_t ctor) {
  Checker *c = k->c;
  const CtorInfo *ci = &c->m->ctors[ctor];
  const FamilyInfo *f = &c->m->families[ci->family];
  uint32_t p = f->param_count;
  uint32_t q = p + ci->field_count;
  uint32_t n = q + ci->interval_count;
  const Core **cores = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *cores);
  const Value **vals = arena_alloc(c->m->arena, ((size_t)p + f->index_count + 1u) * sizeof *vals);
  const Env *env;
  uint32_t j;
  if (cores == NULL || vals == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  if (!check_params(c, f, p, k->args, cores, vals))
    return NULL;
  env = env_of(c, vals, p);
  /* Field j is checked at the parameters and the earlier field values. */
  for (j = 0; j < ci->field_count; j++) {
    const Value *fv;
    cores[p + j] = check(c, k->args[p + j], eval_core(c->m, env, ci->fields[j].type));
    fv = here(c, cores[p + j]);
    env = fv == NULL ? NULL : env_push(c->m, env, fv);
    if (env == NULL)
      return NULL;
  }
  for (j = q; j < n; j++) {
    cores[j] = check(c, k->args[j], interval_type(c));
    if (cores[j] == NULL)
      return NULL;
  }
  /* The result indices at the parameters and the field values. */
  for (j = 0; ci->result != NULL && j < f->index_count; j++) {
    vals[p + j] = eval_core(c->m, env, ci->result[j]);
    if (vals[p + j] == NULL)
      return NULL;
  }
  k->type = val_op(c->m, VAL_OP, OP_FAMILY, ci->family, 0, vals, ci->result == NULL ? p : p + f->index_count);
  return core_op(c, OP_CTOR, ctor, 0, cores, n);
}

/* A field of a one-constructor family is a projection. */
static const Core *proj_app(Call *k, uint32_t ctor, uint32_t field) {
  Checker *c = k->c;
  const CtorInfo *ci = &c->m->ctors[ctor];
  const Value *xt = NULL;
  const Core *x = infer(c, k->args[0], &xt);
  const Env *env;
  uint32_t i;
  if (x == NULL)
    return NULL;
  if (!val_is(xt, OP_FAMILY) || xt->inst != ci->family)
    return nul(FAIL(c, "TYPE_MISMATCH", "%s needs a value of the family %s, found a term of type %s", ci->fields[field].name, c->m->families[ci->family].name, show(c, xt)));
  /* The field type at the parameters and the projections of the earlier
     fields of X, as the second part of a Sigma. */
  env = env_of(c, xt->args, c->m->families[ci->family].param_count);
  for (i = 0; i < field; i++) {
    const Value *fv = here(c, core_op(c, OP_PROJ, ctor, i, &x, 1));
    env = fv == NULL ? NULL : env_push(c->m, env, fv);
    if (env == NULL)
      return NULL;
  }
  k->type = eval_core(c->m, env, ci->fields[field].type);
  return core_op(c, OP_PROJ, ctor, field, &x, 1);
}

static int find_known(Checker *c, const char *name, Head *h) {
  const Machine *m = c->m;
  uint32_t i;
  uint32_t j;
  for (i = 0; i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0) {
      h->kind = HEAD_FAMILY;
      h->index = i;
      c->self_uses += in_block(c, i);
      return 1;
    }
  }
  for (i = 0; i < m->ctor_count; i++) {
    /* A reserved slot of a block has no name yet. */
    if (m->ctors[i].name != NULL && strcmp(m->ctors[i].name, name) == 0) {
      h->kind = HEAD_CTOR;
      h->index = i;
      return 1;
    }
  }
  for (i = 0; i < m->ctor_count; i++) {
    /* Record projections require a point constructor. A path constructor
       can reduce to its boundary before a projection can select a field. */
    for (j = 0; m->families[m->ctors[i].family].ctor_count == 1u && m->ctors[i].interval_count == 0u && j < m->ctors[i].field_count; j++) {
      if (strcmp(m->ctors[i].fields[j].name, name) == 0) {
        h->kind = HEAD_PROJ;
        h->index = i;
        h->field = j;
        return 1;
      }
    }
  }
  for (i = 0; i < BUILTIN_COUNT; i++) {
    if (strcmp(BUILTINS[i].name, name) == 0) {
      h->kind = HEAD_BUILTIN;
      h->builtin = &BUILTINS[i];
      return 1;
    }
  }
  return 0;
}
static int unknown_name(Checker *c, const char *name) {
  size_t i;
  for (i = c->decl_index; i < c->decls->count; i++) {
    if (strcmp(c->decls->items[i].name, name) == 0)
      return FAIL(c, "REFUSE_REC", "%s refers to this or a later definition. Only earlier definitions are in scope", name);
  }
  return FAIL(c, "NAME_UNKNOWN", "unknown name %s", name);
}

static int resolve_head(Checker *c, const Term *head, Head *h) {
  memset(h, 0, sizeof *h);
  h->kind = HEAD_TERM;
  if (head->kind != TERM_VAR || find_local(c, head->name) != NULL || find_def(c->m, head->name) != NO_DEF)
    return 1;
  if (!find_known(c, head->name, h))
    return unknown_name(c, head->name);
  return 1;
}

static uint32_t known_arity(const Checker *c, const Head *h) {
  const CtorInfo *ci = h->kind == HEAD_CTOR ? &c->m->ctors[h->index] : NULL;
  switch (h->kind) {
  case HEAD_TERM:
    return 0u;
  case HEAD_FAMILY:
    return c->m->families[h->index].param_count + c->m->families[h->index].index_count;
  case HEAD_CTOR:
    return ci == NULL ? 0u : c->m->families[ci->family].param_count + ci->field_count + ci->interval_count;
  case HEAD_PROJ:
    return 1u;
  case HEAD_BUILTIN:
    return h->builtin->arity;
  }
  return 0u;
}

static const char *known_name(const Checker *c, const Head *h) {
  switch (h->kind) {
  case HEAD_TERM:
    return "?";
  case HEAD_FAMILY:
    return c->m->families[h->index].name;
  case HEAD_CTOR:
    return c->m->ctors[h->index].name;
  case HEAD_PROJ:
    return c->m->ctors[h->index].fields[h->field].name;
  case HEAD_BUILTIN:
    return h->builtin->name;
  }
  return "?";
}

static const Core *known_core(Call *k, const Head *h) {
  switch (h->kind) {
  case HEAD_TERM:
    return nul(FAIL(k->c, "INTERNAL", "a plain term reached the core name rules"));
  case HEAD_FAMILY:
    return family_app(k, h->index);
  case HEAD_CTOR:
    return ctor_app(k, h->index);
  case HEAD_PROJ:
    return proj_app(k, h->index, h->field);
  case HEAD_BUILTIN:
    return rule(k);
  }
  return NULL;
}

/* An under-applied core name checked against a function type: WHOLE becomes
   `fun x => WHOLE x`, with a name that the lexer cannot make. */
static const Core *eta(Checker *c, const Term *whole, const Value *hint, const Value **type) {
  char *name = arena_alloc(c->m->arena, 24);
  Term *x = arena_alloc(c->m->arena, sizeof *x);
  Term *app = arena_alloc(c->m->arena, sizeof *app);
  Term *lam = arena_alloc(c->m->arena, sizeof *lam);
  if (name == NULL || x == NULL || app == NULL || lam == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  c->eta_count++;
  snprintf(name, 24, "%%eta%u", c->eta_count);
  x->kind = TERM_VAR;
  x->name = name;
  app->kind = TERM_APP;
  app->left = whole;
  app->right = x;
  lam->kind = TERM_LAM;
  lam->name = name;
  lam->right = app;
  return check_lam(c, lam, hint, type);
}

/* Applies K of type TY to ARGS, one by one. */
static const Core *apply_rest(Checker *c, const Core *k, const Value *ty, const Term *const *args, uint32_t argc, const Value *hint, const Value **type) {
  uint32_t i;
  for (i = 0; i < argc && k != NULL; i++) {
    const Core *a;
    if (ty == NULL || ty->kind != VAL_PI)
      return nul(FAIL(c, "TYPE_NOT_FUNCTION", "a term of type %s is applied to an argument", show(c, ty)));
    a = check(c, args[i], ty->dom);
    ty = closure_apply(c->m, ty, here(c, a));
    k = core_app(c, k, a);
  }
  *type = ty;
  return finish(c, k, hint, type);
}

static const Core *var_core(Checker *c, const char *name, const Value **type) {
  const Scope *s = find_local(c, name);
  uint32_t d = find_def(c->m, name);
  if (s != NULL) {
    *type = s->type;
    if (s->level >= c->field_base && s->level < c->field_top) {
      uint32_t fi = s->level - c->field_base;
      c->field_dep = 1;
      c->field_rec |= val_is(s->type, OP_FAMILY) && in_block(c, s->type->inst);
      if (c->ctor_fields != NULL && c->ctor_fields[fi].fun) {
        c->field_rec = 1;
        c->field_fun = 1;
      }
    }
    return core_index(c, CORE_VAR, c->level - 1u - s->level);
  }
  if (d != NO_DEF) {
    *type = c->m->defs[d].type;
    return core_index(c, CORE_GLOBAL, d);
  }
  return nul(FAIL(c, "NAME_UNKNOWN", "unknown name %s", name));
}

static const Core *apply_term(Checker *c, const Term *head, const Term *const *args, uint32_t argc, const Value *hint, const Value **type) {
  const Value *ty = NULL;
  const Core *k = head->kind == TERM_VAR ? var_core(c, head->name, &ty) : infer(c, head, &ty);
  return apply_rest(c, k, ty, args, argc, hint, type);
}

/* A checked operation returning Option must be handled. */
static int partial_result_ok(Checker *c, const Head *h, const Value *found, const Value *want) {
  if (h->kind != HEAD_BUILTIN || (h->builtin->result != OP_OPTION && h->builtin->rule != RULE_FITS_OF))
    return 1;
  if (found == NULL || want == NULL || !val_is(found, OP_OPTION) || val_is(want, OP_OPTION))
    return 1;
  if (!conv_values(c->m, c->level, found->args[0], want))
    return 1;
  return FAIL(c, "REFUSE_PARTIAL", "%s gives an Option, not a value of type %s: take it apart with option or bind", known_name(c, h), show(c, want));
}

/* The ordinary compiler has the closed model. The separate M1 host omits
   that model and loads only its own parser-derived, closed input records.
   No guest, store, query or partial application can grant authority.
   Neither branch can construct a Step or a Satisfies value. */
static int model_input(const Checker *c, const FamilyInfo *f) {
  const Decl *d;
  if (c->decls == NULL || c->decl_index >= c->decls->count)
    return 0;
  d = &c->decls->items[c->decl_index];
  if (d->origin != ORIGIN_DOMAIN || f->origin != ORIGIN_DOMAIN)
    return 0;
#ifdef REPAIR_M1_HOST
  return (strcmp(d->name, "m1ParsedHole") == 0 && strcmp(f->name, "Location") == 0) ||
         (strcmp(d->name, "m1ParsedTerm") == 0 && strcmp(f->name, "Expression") == 0);
#else
  if (strcmp(d->name, "m0Inputs") == 0)
    return strcmp(f->name, "Location") == 0 || strcmp(f->name, "Expression") == 0;
  return strcmp(d->name, "compareBound") == 0 && strcmp(f->name, "Expression") == 0;
#endif
}

static const Core *apply_known(Checker *c, const Term *whole, const Head *h, const Term *const *args, uint32_t argc, const Value *hint, const Value **type) {
  uint32_t arity = known_arity(c, h);
  Call k;
  const Core *core;
  /* Check the input boundary before any partial application or eta. */
  if (h->kind == HEAD_CTOR) {
    const FamilyInfo *f = &c->m->families[c->m->ctors[h->index].family];
    if (f->private_inputs && (argc != arity || !model_input(c, f)))
      return nul(FAIL(c, "REFUSE_AUTHORITY", "%s requires checked adapter evidence", f->name));
  }
  if (h->kind == HEAD_BUILTIN && h->builtin->rule == RULE_ELIM && argc >= 3u &&
      hint != NULL && hint->kind == VAL_PI) {
    const Value *pt = NULL;
    const Value *dom = NULL;
    uint32_t d = 0;
    /* An indexed motive starts with its indices, so its first binder
       does not determine the number of constructor cases. */
    if (try_infer(c, args[0], &pt) != NULL) {
      Diag saved = *c->m->diag;
      dom = motive_domain(c, pt, &d);
      restore_diag(c, &saved);
    }
    if (dom == NULL)
      dom = elim_domain(c, args, argc);
    /* A bare motive can acquire its domain from the scrutinee after eta. */
    if (dom == NULL)
      return eta(c, whole, hint, type);
    if (val_is(dom, OP_SUM))
      arity = 4u;
    else if (val_is(dom, OP_FAMILY))
      arity = c->m->families[dom->inst].ctor_count + 2u;
  }
  if (argc < arity && hint != NULL && hint->kind == VAL_PI)
    return eta(c, whole, hint, type);
  if (argc < arity) {
    if (h->kind == HEAD_BUILTIN && h->builtin->rule == RULE_NAT_FITS && argc == 2)
      return nul(FAIL(c, "REFUSE_TRAP", "%s needs evidence that the result fits", known_name(c, h)));
    return nul(FAIL(c, "TYPE_ARITY", "%s needs %u arguments, found %u", known_name(c, h), arity, argc));
  }
  memset(&k, 0, sizeof k);
  k.c = c;
  k.b = h->builtin;
  k.args = args;
  k.argc = argc;
  k.hint = argc == arity ? hint : NULL;
  k.outer = hint;
  k.used = arity;
  core = known_core(&k, h);
  if (core != NULL && argc == k.used && !partial_result_ok(c, h, k.type, hint))
    return NULL;
  return apply_rest(c, core, k.type, args + k.used, argc - k.used, hint, type);
}

static const Core *elab_spine(Checker *c, const Term *t, const Value *hint, const Value **type) {
  const Term **args;
  const Term *head = t;
  uint32_t argc = 0;
  uint32_t i;
  Head h;
  while (head->kind == TERM_APP) {
    argc++;
    head = head->left;
  }
  if (argc > SPINE_MAX)
    return nul(FAIL(c, "TYPE_ARITY", "an application has more than %u arguments", SPINE_MAX));
  args = arena_alloc(c->m->arena, ((size_t)argc + 1u) * sizeof *args);
  if (args == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (head = t, i = argc; head->kind == TERM_APP; head = head->left)
    args[--i] = head->right;
  if (!resolve_head(c, head, &h))
    return NULL;
  return h.kind == HEAD_TERM ? apply_term(c, head, args, argc, hint, type) : apply_known(c, t, &h, args, argc, hint, type);
}

static const Core *binder_domain(Checker *c, const Term *t, uint64_t *level) {
  if (is_interval(c, t)) return op3(c, OP_INTERVAL, 0, 0, NULL, NULL, NULL);
  if (t && t->kind == TERM_VAR && strcmp(t->name, "D") == 0)
    return op3(c, OP_DIRECTED, 0, 0, NULL, NULL, NULL);
  return check_type(c, t, level);
}

static const Core *checked_annotation(Checker *c, const Term *ann, const Value *dom) {
  uint64_t level = 0;
  const Core *a = binder_domain(c, ann, &level);
  const Value *v = here(c, a);
  if (v == NULL)
    return NULL;
  return conv_values(c->m, c->level, v, dom) ? a : nul(FAIL(c, "TYPE_MISMATCH", "the binder type %s differs from the expected type %s", show(c, v), show(c, dom)));
}

static const Core *check_lam_ann(Checker *c, const Term *t, const Value *hint, const Value *pre_ann, const Core *pre_ann_core, const Value **type);

/* A path abstraction against the path type HINT: the body at the interval
   variable, then the ends at i0 and i1. PRE_ANN carries an already-elaborated
   outer group annotation when peeling a multi-name binder. */
static const Core *check_plam_ann(Checker *c, const Term *t, const Value *hint, const Value *pre_ann, const Core *pre_ann_core, const Value **type) {
  const Core *body;
  size_t k = term_count(t);
  const Value *next_ann = pre_ann;
  const Core *next_ann_core = pre_ann_core;
  if (pre_ann != NULL) {
    if (!val_is(pre_ann, OP_INTERVAL))
      return nul(FAIL(c, "DIM_KIND", "a path abstraction binds an equality dimension"));
  } else if (t->left != NULL) {
    if (!is_interval(c, t->left))
      return nul(FAIL(c, "DIM_KIND", "a path abstraction binds an equality dimension"));
    next_ann = interval_type(c);
    next_ann_core = op3(c, OP_INTERVAL, 0, 0, NULL, NULL, NULL);
    if (next_ann == NULL || next_ann_core == NULL)
      return NULL;
  }
  if (!push_interval(c, term_name(t, 0)))
    return NULL;
  if (k > 1u) {
    Term peeled = *t;
    const Value *dummy = NULL;
    peeled.names = t->names + 1u;
    peeled.name_count = k - 1u;
    peeled.name = peeled.names[0];
    peeled.left = NULL;
    body = check_lam_ann(c, &peeled, closure_apply(c->m, hint, c->env->value), next_ann, next_ann_core, &dummy);
  } else {
    body = check(c, t->right, closure_apply(c->m, hint, c->env->value));
  }
  pop(c);
  if (body == NULL || !path_ends(c, hint, at(c, body, val_iend(c->m, 0)), at(c, body, val_iend(c->m, 1))))
    return NULL;
  *type = hint;
  return core_bind(c, CORE_PLAM, term_name(t, 0), NULL, body);
}

/* fun (i : I) => t with no expected type: PathP (fun i => T) t[i0] t[i1]. */
static const Core *infer_plam(Checker *c, const Term *t, const Value **type) {
  const Value *bt = NULL;
  const Core *body;
  const Term *rest = term_peel_lam(c, t);
  if (rest == NULL || !push_interval(c, term_name(t, 0)))
    return NULL;
  body = infer(c, rest, &bt);
  pop(c);
  if (body == NULL)
    return NULL;
  if (bt == NULL || dim_sort(bt))
    return nul(FAIL(c, "INTERVAL_TYPE", "the path fun (%s : I) => ... needs a family of types. I is a dimension sort", term_name(t, 0)));
  *type = here(c, core_ends(c, CORE_PATHP, term_name(t, 0), NULL, quote_value(c->m, c->level + 1u, bt), quote_value(c->m, c->level, at(c, body, val_iend(c->m, 0))), quote_value(c->m, c->level, at(c, body, val_iend(c->m, 1)))));
  return core_bind(c, CORE_PLAM, term_name(t, 0), NULL, body);
}

/* The literal bound of a Fin n domain, or 0 when there is no finAll: the
   bound must leave room for the k argument in the uint32_t arity. */
static uint64_t fin_cases(const Value *dom) {
  if (!val_is(dom, OP_FIN) || dom->args[0]->kind != VAL_NAT || dom->args[0]->nat > 256u)
    return 0;
  return dom->args[0]->nat;
}

/* Substitute the finAll case variable at DEPTH with its literal word NAT,
   keeping inner (< DEPTH) and outer (> DEPTH) de Bruijn indices intact so
   evaluating OP_FIN_CASE under a neutral scrutinee evaluates each branch at
   its checked literal specialization. */
static const Core *core_subst_word(Checker *c, const Core *t, uint32_t depth, uint64_t nat, unsigned rec) {
  uint32_t i, j, next = depth;
  Core *out;
  const Core *na = NULL, *nb = NULL;
  const Core **args = NULL;
  if (t == NULL)
    return NULL;
  if (c->m->fuel == 0u)
    return nul(FAIL(c, "EVAL_FUEL", "the evaluation takes more than %u steps", EVAL_FUEL_STEPS));
  c->m->fuel--;
  if (rec >= EVAL_DEPTH_LIMIT)
    return nul(FAIL(c, "EVAL_DEPTH", "specialization exceeded the nesting limit"));
  if (t->kind == CORE_VAR) {
    if (t->index != depth)
      return t;
    if (c->m->fuel < 3u) {
      c->m->fuel = 0u;
      return nul(FAIL(c, "EVAL_FUEL", "the evaluation takes more than %u steps", EVAL_FUEL_STEPS));
    }
    c->m->fuel -= 3u;
    return core_leaf(c, CORE_CELL, nat);
  }
  if (t->a == NULL && t->b == NULL && t->argc == 0u)
    return t;
  if (t->kind == CORE_LAM || t->kind == CORE_PI || core_sigma(t))
    next += t->group > 1u ? t->group : 1u;
  else if (t->kind == CORE_PLAM || t->kind == CORE_PATHP)
    next++;
  if (t->a != NULL) {
    na = core_subst_word(c, t->a, depth, nat, rec + 1u);
    if (na == NULL)
      return NULL;
  }
  if (t->b != NULL) {
    nb = core_subst_word(c, t->b, next, nat, rec + 1u);
    if (nb == NULL)
      return NULL;
  }
  for (i = 0; i < t->argc; i++) {
    const Core *sub = core_subst_word(c, t->args[i], depth, nat, rec + 1u);
    if (sub == NULL)
      return NULL;
    if (args == NULL && sub != t->args[i]) {
      uint64_t cost = 1u + ((uint64_t)t->argc + 1u) / 2u;
      if (c->m->fuel < cost) {
        c->m->fuel = 0u;
        return nul(FAIL(c, "EVAL_FUEL", "the evaluation takes more than %u steps", EVAL_FUEL_STEPS));
      }
      c->m->fuel -= cost;
      args = arena_alloc(c->m->arena, (size_t)t->argc * sizeof *args);
      if (args == NULL)
        return nul(FAIL(c, "OOM", "out of memory"));
      for (j = 0; j < i; j++)
        args[j] = t->args[j];
    }
    if (args != NULL)
      args[i] = sub;
  }
  if (na == t->a && nb == t->b && args == NULL)
    return t;
  if (c->m->fuel < 3u) {
    c->m->fuel = 0u;
    return nul(FAIL(c, "EVAL_FUEL", "the evaluation takes more than %u steps", EVAL_FUEL_STEPS));
  }
  c->m->fuel -= 3u;
  out = new_core(c, t->kind);
  if (out == NULL)
    return NULL;
  *out = *t;
  out->a = na;
  out->b = nb;
  if (args != NULL)
    out->args = args;
  return out;
}

/* finAll: the body at each literal j below n, with the binder bound
   to j. The core is OP_FIN_CASE (k, body0, ..., body(n-1)). When
   PRE_ANN is non-NULL, BODY_TERM is the remaining peeled grouped lambda
   checked against PRE_ANN without re-elaborating the outer annotation. */
static const Core *check_fin_all(Checker *c, const char *name, const Term *body_term,
                                 const Value *pre_ann, const Core *pre_ann_core,
                                 const Value *hint, uint64_t n) {
  const Core **args = arena_alloc(c->m->arena, ((size_t)n + 1u) * sizeof *args);
  char inner[sizeof c->m->diag->msg];
  const char *code;
  Diag clean = *c->m->diag;
  uint64_t j;
  if (args == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  args[0] = core_index(c, CORE_VAR, 0);
  for (j = 0; j < n; j++) {
    const Value *x = val_nat(c->m, j);
    const Value *cod = closure_apply(c->m, hint, x);
    if (!push_value(c, name, hint->dom, x))
      return NULL;
    if (pre_ann != NULL) {
      const Value *dummy = NULL;
      args[j + 1u] = check_lam_ann(c, body_term, cod, pre_ann, pre_ann_core, &dummy);
    } else {
      args[j + 1u] = check(c, body_term, cod);
    }
    pop(c);
    if (args[j + 1u] == NULL) {
      code = c->m->diag->code != NULL ? c->m->diag->code : "-";
      if (kept_failure(code))
        return NULL;
      snprintf(inner, sizeof inner, "%s", c->m->diag->msg);
      *c->m->diag = clean;
      return nul(FAIL(c, "FIN_CASE", "the case %llu of Fin %llu fails: %s: %s", (unsigned long long)j, (unsigned long long)n, code, inner));
    }
    args[j + 1u] = core_subst_word(c, args[j + 1u], 0u, j, 0u);
    if (args[j + 1u] == NULL)
      return NULL;
  }
  return core_op(c, OP_FIN_CASE, 0, 0, args, (uint32_t)n + 1u);
}

static const Core *check_lam_ann(Checker *c, const Term *t, const Value *hint,
                                 const Value *pre_ann, const Core *pre_ann_core,
                                 const Value **type) {
  size_t k = term_count(t);
  size_t i, pushed = 0;
  size_t lam_count = k;
  int first_ok = 0;
  const Core *body = NULL;
  const Core *ann = pre_ann_core;
  const Value *ann_val = pre_ann;
  const Value *cur = hint;
  const Core **anns = NULL;
  Diag clean;
  if (hint == NULL)
    return NULL;
  if (hint->kind == VAL_PATHP)
    return check_plam_ann(c, t, hint, pre_ann, pre_ann_core, type);
  if (hint->kind != VAL_PI)
    return nul(FAIL(c, "TYPE_MISMATCH", "a function is not a term of type %s", show(c, hint)));
  /* Elaborate any group annotation ONCE in the outer scope before pushing
     any binder of the group, preventing self-capture and exponential blowup. */
  if (ann_val == NULL && t->left != NULL) {
    uint64_t level = 0;
    ann = binder_domain(c, t->left, &level);
    ann_val = here(c, ann);
    if (ann_val == NULL)
      return NULL;
  }
  if (k > 1u) {
    anns = arena_alloc(c->m->arena, k * sizeof *anns);
    if (anns == NULL)
      return nul(FAIL(c, "OOM", "out of memory"));
  }
  clean = *c->m->diag;
  for (i = 0; i < k; i++) {
    const Value *dom;
    const Core *one_ann = ann;
    if (cur == NULL)
      break;
    if (cur->kind == VAL_PATHP && i > 0) {
      Term rest = *t;
      rest.names = t->names + i;
      rest.name_count = k - i;
      rest.name = rest.names[0];
      rest.left = NULL;
      lam_count = i;
      body = check_plam_ann(c, &rest, cur, ann_val, ann, &cur);
      goto done_group;
    }
    if (cur->kind != VAL_PI) {
      FAIL(c, "TYPE_MISMATCH", "a function is not a term of type %s", show(c, cur));
      break;
    }
    dom = cur->dom;
    if (val_is(dom, OP_FACE)) {
      FAIL(c, "DIM_KIND", "a function cannot bind a face");
      break;
    }
    if (ann_val != NULL && !conv_values(c->m, c->level, ann_val, dom)) {
      FAIL(c, "TYPE_MISMATCH", "the binder type %s differs from the expected type %s", show(c, ann_val), show(c, dom));
      break;
    }
    if (dim_sort(dom))
      one_ann = op3(c, dom->op, 0, 0, NULL, NULL, NULL);
    if (anns != NULL)
      anns[i] = one_ann;
    else
      ann = one_ann;
    if (!push(c, term_name(t, i), dom))
      break;
    pushed++;
    if (i == 0)
      first_ok = 1;
    cur = closure_apply(c->m, cur, c->env->value);
  }
  if (pushed == k && cur != NULL) {
    if (dim_sort(cur))
      FAIL(c, "DIM_KIND", "a function cannot return a dimension or a face");
    else
      body = check(c, t->right, cur);
  }
done_group:
  while (pushed > 0) {
    pop(c);
    pushed--;
  }
  /* finAll: the ordinary check failed on a Fin n domain (literal n), so
     check each case. The ordinary core stays when the ordinary check passes. */
  if (body == NULL && first_ok && fin_cases(hint->dom) > 0 && !kept_failure(c->m->diag->code)) {
    Term peeled;
    const Term *inner_body = t->right;
    const Value *peel_ann = NULL;
    const Core *peel_ann_core = NULL;
    *c->m->diag = clean;
    if (k > 1u) {
      peeled = *t;
      peeled.names = t->names + 1u;
      peeled.name_count = k - 1u;
      peeled.name = peeled.names[0];
      peeled.left = NULL;
      inner_body = &peeled;
      peel_ann = ann_val;
      if (ann != NULL) {
        peel_ann_core = core_shift(c->m, ann, 0, 1);
        if (peel_ann_core == NULL)
          return NULL;
      }
    }
    body = check_fin_all(c, term_name(t, 0), inner_body, peel_ann, peel_ann_core, hint, fin_cases(hint->dom));
    *type = hint;
    return core_bind(c, CORE_LAM, term_name(t, 0), anns != NULL ? anns[0] : ann, body);
  }
  *type = hint;
  if (body == NULL)
    return NULL;
  if (lam_count == 1u)
    return core_bind(c, CORE_LAM, term_name(t, 0), anns != NULL ? anns[0] : ann, body);
  /* When all group binders share identical dim-sort annotation, keep one
     grouped CORE_LAM node; otherwise wrap per binder. */
  {
    int same = 1;
    for (i = 1u; i < lam_count; i++)
      if ((anns[i] == NULL) != (anns[0] == NULL) ||
          (anns[i] != NULL && anns[0] != NULL && anns[i]->op != anns[0]->op))
        same = 0;
    if (same)
      return core_bind_group(c, CORE_LAM, t->names, lam_count, anns[0], body);
    for (i = lam_count; i > 0 && body != NULL; i--)
      body = core_bind(c, CORE_LAM, term_name(t, i - 1u), anns[i - 1u], body);
    return body;
  }
}

static const Core *check_lam(Checker *c, const Term *t, const Value *hint, const Value **type) {
  return check_lam_ann(c, t, hint, NULL, NULL, type);
}

static const Core *infer_lam(Checker *c, const Term *t, const Value **type) {
  size_t k = term_count(t);
  size_t i, pushed = 0;
  uint64_t level = 0;
  const Value *dom;
  const Value *bt = NULL;
  const Core *body = NULL;
  const Core *quoted = NULL;
  const Core *ann;
  if (t->left == NULL)
    return nul(FAIL(c, "TYPE_INFER", "fun %s => ... needs a binder type here", term_name(t, 0)));
  ann = binder_domain(c, t->left, &level);
  dom = here(c, ann);
  if (dom == NULL)
    return NULL;
  for (i = 0; i < k; i++) {
    if (!push(c, term_name(t, i), dom))
      break;
    pushed++;
  }
  if (pushed == k) {
    body = infer(c, t->right, &bt);
    if (body != NULL && dim_sort(bt))
      body = nul(FAIL(c, "DIM_KIND", "a function cannot return a dimension or a face"));
    quoted = body == NULL ? NULL : quote_value(c->m, c->level, bt);
  }
  while (pushed > 0) {
    pop(c);
    pushed--;
  }
  if (body == NULL || quoted == NULL)
    return NULL;
  *type = k > 1u ? val_closure_group(c->m, VAL_PI, t->names, (uint32_t)k, dom, c->env, quoted)
                 : val_closure(c->m, VAL_PI, term_name(t, 0), dom, c->env, quoted);
  return core_bind_group(c, CORE_LAM, t->names, k, ann, body);
}

/* (x y : A) -> B and Sigma (x y : A) B. Elaborates A once in the outer scope. */
static const Core *elab_binder(Checker *c, const Term *t, CoreKind kind, const Value *hint, const Value **type) {
  size_t k = term_count(t);
  size_t i, pushed = 0;
  uint64_t la = 0;
  uint64_t lb = 0;
  const Core *a = kind == CORE_PI && term_name(t, 0) != NULL ?
    binder_domain(c, t->left, &la) : check_type(c, t->left, &la);
  const Value *av = here(c, a);
  const Core *b = NULL;
  if (av == NULL)
    return NULL;
  for (i = 0; i < k; i++) {
    if (!push(c, term_name(t, i), av))
      break;
    pushed++;
  }
  if (pushed == k)
    b = check_type(c, t->right, &lb);
  while (pushed > 0) {
    pop(c);
    pushed--;
  }
  if (b == NULL)
    return NULL;
  *type = val_univ(c->m, la > lb ? la : lb);
  return finish(c, core_bind_group(c, kind, t->names, k, a, b), hint, type);
}

/* p @ r: p : PathP L a b and r : I give L[r]. The core keeps a and b. */
static const Core *elab_papp(Checker *c, const Term *t, const Value *hint, const Value **type) {
  const Value *pt = NULL;
  const Core *p = t->left->kind == TERM_LAM && is_interval(c, t->left->left) ?
    infer_plam(c, t->left, &pt) : infer(c, t->left, &pt);
  const Core *r;
  if (p == NULL)
    return NULL;
  if (pt == NULL || pt->kind != VAL_PATHP)
    return nul(FAIL(c, "TYPE_MISMATCH", "@ needs a path of type PathP L a b, found a term of type %s", show(c, pt)));
  r = check(c, t->right, interval_type(c));
  *type = r == NULL ? NULL : closure_apply(c->m, pt, here(c, r));
  return finish(c, core_ends(c, CORE_PAPP, NULL, p, r, quote_value(c->m, c->level, pt->args[0]), quote_value(c->m, c->level, pt->args[1])), hint, type);
}

/* Meet and join are overloaded on faces, with no coercion between
   a position and its face. Walk left-associated chains iteratively so
   flat faces up to FACE_LIMIT (256) do not exhaust CHECK_DEPTH_LIMIT. */
static const Core *elab_ival(Checker *c, const Term *t, CoreKind kind, const Value *hint, const Value **type) {
  const Term *cur = t;
  const Term **items;
  size_t count = 1u;
  size_t i;
  const Value *sort = NULL;
  const Core *acc;
  while (cur->kind == t->kind) {
    count++;
    cur = cur->left;
  }
  items = arena_alloc(c->m->arena, count * sizeof *items);
  if (items == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  items[0] = cur;
  for (cur = t, i = count - 1u; cur->kind == t->kind; cur = cur->left, i--)
    items[i] = cur->right;
  acc = infer(c, items[0], &sort);
  if (acc == NULL)
    return NULL;
  if (!val_is(sort, OP_INTERVAL) && !val_is(sort, OP_FACE))
    return nul(FAIL(c, "DIM_KIND", "expected equality dimensions or faces"));
  for (i = 1u; i < count; i++) {
    const Core *rhs = check(c, items[i], sort);
    if (rhs == NULL)
      return NULL;
    acc = val_is(sort, OP_FACE)
      ? op3(c, kind == CORE_IMEET ? OP_FACE_MEET : OP_FACE_JOIN, 0, 2, acc, rhs, NULL)
      : core_iop(c, kind, acc, rhs);
    if (acc == NULL)
      return NULL;
  }
  *type = sort;
  return finish(c, acc, hint, type);
}

static const Core *elab_inner(Checker *c, const Term *t, const Value *hint, const Value **type) {
  switch (t->kind) {
  case TERM_VAR:
  case TERM_APP:
    return elab_spine(c, t, hint, type);
  case TERM_NAT: {
    if (val_is(hint, OP_FIN)) {
      if (hint->args[0]->kind != VAL_NAT || t->nat >= hint->args[0]->nat)
        return nul(FAIL(c, "FIN_RANGE", "the index must be below its checked bound"));
      *type = hint;
    } else if (val_is(hint, OP_NONZERO)) {
      if (!t->nat) return nul(FAIL(c, "REFUSE_PARTIAL", "a divisor cannot be zero"));
      *type = hint;
    } else {
      *type = nat_type(c);
    }
    return finish(c, core_leaf(c, CORE_CELL, t->nat), hint, type);
  }
  case TERM_LAM:
    return hint != NULL ? check_lam(c, t, hint, type) : infer_lam(c, t, type);
  case TERM_PI:
    return elab_binder(c, t, CORE_PI, hint, type);
  case TERM_SIGMA:
    return elab_binder(c, t, CORE_QUOT, hint, type);
  case TERM_UNIV:
    if (t->nat >= UNIVERSE_MAX)
      return nul(FAIL(c, "TYPE_UNIVERSE", "Type %llu is above the largest universe Type %u", (unsigned long long)t->nat, UNIVERSE_MAX - 1u));
    *type = val_univ(c->m, t->nat + 1u);
    return finish(c, core_leaf(c, CORE_UNIV, t->nat), hint, type);
  case TERM_PAPP:
    return elab_papp(c, t, hint, type);
  case TERM_IMEET:
    return elab_ival(c, t, CORE_IMEET, hint, type);
  case TERM_IJOIN:
    return elab_ival(c, t, CORE_IJOIN, hint, type);
  case TERM_SYSTEM:
  case TERM_BRANCH:
    return nul(FAIL(c, "TYPE_MISMATCH", "a system [ phi -> t, ... ] is only the tube of hcomp, fun (i : I) => [ ... ]"));
  }
  return NULL;
}

static const Core *elab(Checker *c, const Term *t, const Value *hint, const Value **type) {
  const Core *k;
  if (c->m->diag->set && kept_failure(c->m->diag->code))
    return NULL;
  if (c->depth >= CHECK_DEPTH_LIMIT)
    return nul(FAIL(c, "CHECK_DEPTH", "the term is nested deeper than %u levels", CHECK_DEPTH_LIMIT));
  c->depth++;
  k = elab_inner(c, t, hint, type);
  c->depth--;
  return k;
}

/* NULL when NAME is free, else the reason it is taken. */
static const char *name_owner(const Checker *c, const char *name) {
  const Machine *m = c->m;
  uint32_t i;
  uint32_t j;
  for (i = 0; i < sizeof RESERVED / sizeof RESERVED[0]; i++) {
    if (strcmp(RESERVED[i], name) == 0)
      return "a reserved name";
  }
  for (i = 0; i < BUILTIN_COUNT; i++) {
    if (strcmp(BUILTINS[i].name, name) == 0)
      return "a core name";
  }
  for (i = 0; i < m->family_count; i++) {
    if (strcmp(m->families[i].name, name) == 0)
      return "a domain family";
  }
  for (i = 0; i < m->ctor_count; i++) {
    for (j = 0; j < m->ctors[i].field_count; j++) {
      if (strcmp(m->ctors[i].fields[j].name, name) == 0)
        return "a domain field";
    }
    if (m->ctors[i].name != NULL && strcmp(m->ctors[i].name, name) == 0)
      return "a domain constructor";
  }
  i = find_def(m, name);
  if (i == NO_DEF)
    return NULL;
  return m->defs[i].origin != ORIGIN_PROGRAM ? "a domain definition" : "already defined";
}

static int name_free(Checker *c, const char *name) {
  const char *why;
  why = name_owner(c, name);
  return why == NULL ? 1 : FAIL(c, "REFUSE_NAME", "%s is %s", name, why);
}

/* 1 if any family of the current block occurs in the Core term T. */
static int mentions_block(const Checker *c, const Core *t) {
  uint32_t i;
  if (t == NULL)
    return 0;
  switch (t->kind) {
  case CORE_VAR:
  case CORE_GLOBAL:
  case CORE_UNIV:
  case CORE_IZERO:
  case CORE_IONE:
    return 0;
  case CORE_LAM:
  case CORE_PI:
  case CORE_APP:
  case CORE_PLAM:
  case CORE_IMEET:
  case CORE_IJOIN:
    return mentions_block(c, t->a) || mentions_block(c, t->b);
  case CORE_PAPP:
  case CORE_PATHP:
    return mentions_block(c, t->a) || mentions_block(c, t->b)
        || (t->argc >= 1u && mentions_block(c, t->args[0]))
        || (t->argc >= 2u && mentions_block(c, t->args[1]));
  case CORE_CELL:
  case CORE_QUOT:
  case CORE_OP:
    if (core_sigma(t))
      return mentions_block(c, t->a) || mentions_block(c, t->b);
    if ((t->op == OP_FAMILY || t->op == OP_FOLD_FAMILY) && in_block(c, t->inst))
      return 1;
    if ((t->op == OP_CTOR || t->op == OP_PROJ) && t->inst < c->m->ctor_count && in_block(c, c->m->ctors[t->inst].family))
      return 1;
    if (t->op == OP_ELIM && t->field > 0u && in_block(c, t->field - 1u))
      return 1;
    for (i = 0; i < t->argc; i++)
      if (mentions_block(c, t->args[i]))
        return 1;
    return 0;
  }
  return 0;
}

/* T is a sort of the block of FAM at the parameter variables of FAM
   `F p1 .. pn`, then any index arguments, in the context of the
   parameters and SHIFT earlier fields. */
static int own_family(const Machine *m, uint32_t fam, const Core *t, uint32_t shift) {
  const FamilyInfo *f = &m->families[fam];
  uint32_t p = f->param_count;
  uint32_t k;
  if (t->kind != CORE_QUOT || t->op != OP_FAMILY || t->inst < f->block_first || t->inst - f->block_first >= f->block_count)
    return 0;
  if (m->families[t->inst].param_count != p || t->argc != p + m->families[t->inst].index_count)
    return 0;
  for (k = 0; k < p; k++)
    if (t->args[k]->kind != CORE_VAR || t->args[k]->index != p - 1u - k + shift)
      return 0;
  return 1;
}

/* 1 when no index argument of the block family head COD mentions the block. */
static int cod_indices_ok(const Checker *c, uint32_t fam, const Core *cod) {
  uint32_t p = c->m->families[fam].param_count;
  uint32_t k;
  for (k = p; k < cod->argc; k++)
    if (mentions_block(c, cod->args[k]))
      return 0;
  return 1;
}

/* Peels leading Pi binders of T. Returns 1 when T has the strict W function
   field shape `(b1 : B1) -> ... -> (bn : Bn) -> F params idx` (n >= 1) with
   no block family in any Bi or in idx. */
static int fun_pi_shape(const Checker *c, uint32_t fam, const Core *t, uint32_t shift, uint32_t *arity_out, int *dom_block_out, const Core **cod_out) {
  const Core *cod = t;
  uint32_t arity = 0;
  int dom_block = 0;
  while (cod->kind == CORE_PI) {
    dom_block |= mentions_block(c, cod->a);
    arity += cod->group > 1u ? cod->group : 1u;
    cod = cod->b;
  }
  *arity_out = arity;
  *dom_block_out = dom_block;
  *cod_out = cod;
  return arity >= 1u && !dom_block && own_family(c->m, fam, cod, shift + arity) && cod_indices_ok(c, fam, cod);
}

/* A family with a type parameter is a type constructor, so it must be a
   cell signature: only type parameters, no and block, each
   type parameter the one field of exactly one generator constructor, and
   every other point field closed data, the family at its own parameters
   or a path in it. REFUSE_CELL comes before DOMAIN_FAMILY. */
static int cell_type_argument(const Core *t) {
  while (t->kind == CORE_PI)
    t = t->b;
  return t->kind == CORE_UNIV;
}

static int has_type_param(const FamilyInfo *f) {
  uint32_t k;
  for (k = 0; k < f->param_count; k++)
    if (cell_type_argument(f->param_types[k]))
      return 1;
  return 0;
}

/* The type parameter that T is, in the context of the parameters and
   EARLIER fields, or the parameter count when T is not one. */
static uint32_t cell_param(const FamilyInfo *f, const Core *t, uint32_t earlier) {
  uint32_t p = f->param_count;
  uint32_t k = t->kind == CORE_VAR && t->index >= earlier && t->index - earlier < p ? p - 1u - (t->index - earlier) : p;
  return k < p && f->param_types[k]->kind == CORE_UNIV ? k : p;
}

static int cell_header(Checker *c, const Decl *d, uint32_t first, uint32_t count) {
  uint32_t s, k;
  for (s = 0; s < count; s++) {
    const FamilyInfo *f = &c->m->families[first + s];
    for (k = 0; k < f->index_count; k++)
      if (cell_type_argument(f->index_types[k]))
        return FAIL(c, "REFUSE_CELL", "%s has a type index. Use uniform type parameters for a cell signature", f->name);
    for (k = 0; has_type_param(f) && k < f->param_count; k++) {
      if (count > 1u && f->param_types[k]->kind == CORE_UNIV)
        return FAIL(c, "REFUSE_CELL", "%s binds type parameter %s in a mutual block. A type constructor needs its own cell signature", f->name, d[s].params[k].name);
      if (f->param_types[k]->kind != CORE_UNIV)
        return FAIL(c, "REFUSE_CELL", "%s has a non-type parameter %s. A cell signature accepts only type parameters", f->name, d[s].params[k].name);
    }
  }
  return 1;
}

/* Closed operation labels cannot depend on a type parameter or an earlier
   field. Binders inside the label type still bind their own variables. */
static int cell_closed(const Core *t, uint32_t depth) {
  uint32_t i;
  uint32_t step = 0;
  if (t == NULL)
    return 1;
  if (t->kind == CORE_VAR)
    return t->index < depth;
  if (t->kind == CORE_PI || core_sigma(t) || t->kind == CORE_LAM)
    step = t->group > 1u ? t->group : 1u;
  else if (t->kind == CORE_PLAM || t->kind == CORE_PATHP)
    step = 1u;
  if (!cell_closed(t->a, depth) || !cell_closed(t->b, depth + step))
    return 0;
  for (i = 0; i < t->argc; i++)
    if (!cell_closed(t->args[i], depth))
      return 0;
  return 1;
}

static int cell_field(Checker *c, uint32_t fam, const FieldInfo *out, uint32_t earlier, size_t field_count) {
  const FamilyInfo *f = &c->m->families[fam];
  const Core *t = out->type;
  if (cell_param(f, t, earlier) < f->param_count)
    return field_count == 1u ? 1 : FAIL(c, "REFUSE_CELL", "in %s the parameter field %s must be the only field of its constructor", f->name, out->name);
  if (out->fun || own_family(c->m, fam, t, earlier) || (t->kind == CORE_PATHP && own_family(c->m, fam, t->b, earlier + 1u)))
    return 1;
  if (!mentions_block(c, t) && !c->field_rec && cell_closed(t, earlier))
    return 1;
  return FAIL(c, "REFUSE_CELL", "in %s the field %s must be a type parameter, closed data, %s at its own parameters, a strictly positive function field into %s, or a path in %s", f->name, out->name, f->name, f->name, f->name);
}

/* Each type parameter has exactly one generator.
   A second generator for the same parameter is an error. */
static int cell_generators(Checker *c, const Decl *d, uint32_t fam) {
  const Machine *m = c->m;
  const FamilyInfo *f = &m->families[fam];
  uint32_t k, i;
  for (k = 0; k < f->param_count; k++) {
    uint32_t gens = 0;
    for (i = 0; i < f->ctor_count; i++)
      gens += m->ctors[f->first_ctor + i].field_count == 1u && cell_param(f, m->ctors[f->first_ctor + i].fields[0].type, 0u) == k;
    if (gens == 0u)
      return FAIL(c, "REFUSE_CELL", "in %s no constructor uses the type parameter %s", f->name, d->params[k].name);
    if (gens > 1u)
      return FAIL(c, "REFUSE_CELL", "in %s the type parameter %s has %u generators. Expected one", f->name, d->params[k].name, (unsigned)gens);
  }
  return 1;
}

/* A recursive field is either the family at its own parameters, a strictly
   positive function field `(b1 : B1) -> ... -> (bn : Bn) -> F params idx`
   with no block family in any Bi, or a path between earlier
   first-order recursive fields. The EARLIER point fields are locals. */
static int check_field(Checker *c, uint32_t fam, const Field *field, const FieldInfo *fields, FieldInfo *out, uint32_t earlier, size_t field_count) {
  uint64_t level = 0;
  const Core *t;
  const Value *tv;
  const Core *cod = NULL;
  uint32_t arity = 0;
  int dom_block = 0;
  int has_self;
  int is_fun;
  if (!name_free(c, field->name))
    return 0;
  c->self_uses = 0;
  c->field_base = c->level - earlier;
  c->field_top = c->level;
  c->field_dep = 0;
  c->field_rec = 0;
  c->field_fun = 0;
  c->ctor_fields = fields;
  t = check_type(c, field->type, &level);
  c->field_top = c->field_base;
  c->ctor_fields = NULL;
  if (t == NULL)
    return 0;
  tv = here(c, t);
  t = tv == NULL ? NULL : quote_value(c->m, c->level, tv);
  if (t == NULL)
    return c->m->diag->set ? 0 : FAIL(c, "OOM", "out of memory");
  if (level > c->m->families[fam].universe)
    c->m->families[fam].universe = level;
  has_self = mentions_block(c, t);
  is_fun = fun_pi_shape(c, fam, t, earlier, &arity, &dom_block, &cod);
  out->name = field->name;
  out->type = t;
  out->fun = is_fun;
  out->fun_arity = is_fun ? arity : 0u;
  /* A path type over earlier recursive fields names the family, but it is
     a path field, not a recursive field. A function field keeps
     recursive = 0 so existing first-order paths stay intact. */
  out->recursive = has_self && !is_fun && !(t->kind == CORE_PATHP && (c->field_rec || c->field_fun));
  out->dependent = c->field_dep;
  out->over_recursive = c->field_rec;
  out->path = 0;
  out->ends[0] = 0u;
  out->ends[1] = 0u;
  /* N-5: a path field cannot refer to an earlier function field or take a
     function-field type as its line. */
  if (t->kind == CORE_PATHP && c->field_fun)
    return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the path field %s refers to a function field; path field ends must be first-order recursive fields of %s", c->m->families[fam].name, field->name, c->m->families[fam].name);
  if (t->kind == CORE_PATHP && has_self) {
    uint32_t pa = 0;
    int pdom = 0;
    const Core *pcod = NULL;
    if (fun_pi_shape(c, fam, t->b, earlier + 1u, &pa, &pdom, &pcod))
      return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the path field %s is over a function field; path field ends must be first-order recursive fields of %s", c->m->families[fam].name, field->name, c->m->families[fam].name);
  }
  if (has_type_param(&c->m->families[fam]) && !cell_field(c, fam, out, earlier, field_count))
    return 0;
  if (out->recursive) {
    if (arity >= 1u) {
      if (dom_block)
        return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the field %s mentions a family of the block in a function domain; use (b1 : B1) -> ... -> %s with no block family in any domain", c->m->families[fam].name, field->name, c->m->families[fam].name);
      if (cod->kind == CORE_QUOT && cod->op == OP_FAMILY && in_block(c, cod->inst))
        return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the function field %s must return %s at its own parameters with no block family in its indices", c->m->families[fam].name, field->name, c->m->families[fam].name);
      return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the function field %s returns a nested occurrence of the family; return %s directly instead of wrapping under List, Option or Prod", c->m->families[fam].name, field->name, c->m->families[fam].name);
    }
    if (t->kind == CORE_QUOT && t->op == OP_FAMILY && in_block(c, t->inst)) {
      if (!own_family(c->m, fam, t, earlier))
        return FAIL(c, "DOMAIN_FAMILY", "the recursive field %s must have the type %s at its own parameters", field->name, c->m->families[fam].name);
      if (!cod_indices_ok(c, fam, t))
        return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the field %s mentions a family of the block inside an index of %s", c->m->families[fam].name, field->name, c->m->families[fam].name);
      return 1;
    }
    return FAIL(c, "REFUSE_CELL", "%s is not a strict W-type: the field %s nests a block family inside another type former; use %s directly or (b1 : B1) -> ... -> %s instead of List, Option or Prod", c->m->families[fam].name, field->name, c->m->families[fam].name, c->m->families[fam].name);
  }
  return 1;
}

/* The field EARLIER of FIELDS is a path field when it uses an earlier
   recursive field and its type is `Path F x y`: F the family at its own
   parameters, x and y earlier recursive fields. An other
   field over a recursive field has no fold case type. */
static void path_field(const Machine *m, uint32_t fam, FieldInfo *fields, uint32_t earlier) {
  FieldInfo *f = &fields[earlier];
  const Core *t = f->type;
  int side;
  f->path = f->over_recursive && t->kind == CORE_PATHP && own_family(m, fam, t->b, earlier + 1u);
  for (side = 0; side < 2; side++) {
    const Core *e = f->path ? t->args[side] : NULL;
    f->path = f->path && e != NULL && e->kind == CORE_VAR && e->index < earlier && fields[earlier - 1u - e->index].recursive;
    f->ends[side] = f->path ? earlier - 1u - e->index : 0u;
  }
}

/* A term that the checker makes, at the place of CTOR. */
static Term *made_term(Checker *c, const Ctor *ctor, TermKind kind, const char *name, const Term *left, const Term *right) {
  Term *t = arena_alloc(c->m->arena, sizeof *t);
  if (t == NULL) {
    FAIL(c, "OOM", "out of memory");
    return NULL;
  }
  t->kind = kind;
  t->line = ctor->line;
  t->col = ctor->col;
  t->name = name;
  t->nat = 0;
  t->left = left;
  t->right = right;
  return t;
}

/* The boundary contains exactly the two endpoint faces per binder. */
static const Term *cover_term(Checker *c, const Ctor *ctor, const Term *cover, const char *name) {
  const Term *v = made_term(c, ctor, TERM_VAR, name, NULL, NULL);
  const Term *lo = made_term(c, ctor, TERM_VAR, "is0", NULL, NULL);
  const Term *hi = made_term(c, ctor, TERM_VAR, "is1", NULL, NULL);
  const Term *ends;
  if (!v || !lo || !hi) return NULL;
  lo = made_term(c, ctor, TERM_APP, NULL, lo, v);
  hi = made_term(c, ctor, TERM_APP, NULL, hi, v);
  if (!lo || !hi) return NULL;
  ends = made_term(c, ctor, TERM_IJOIN, NULL, lo, hi);
  return cover == NULL || ends == NULL ? ends : made_term(c, ctor, TERM_IJOIN, NULL, cover, ends);
}

/* A branch of a path constructor of the indexed sort FAM failed. A
   body of the type FAM at another index is HIT_INDEX (the gate row "a
   wrong index in a path constructor"), not the TYPE_MISMATCH of the
   branch check. */
static int branch_index(Checker *c, uint32_t fam, const Branch *b) {
  Diag saved = *c->m->diag;
  const Value *t = NULL;
  if (c->m->families[fam].index_count == 0u || saved.code == NULL || strcmp(saved.code, "TYPE_MISMATCH") != 0 || b->term == NULL || b->term->right == NULL)
    return 0;
  c->m->diag->set = 0;
  if (infer(c, b->term->right, &t) != NULL && val_is(t, OP_FAMILY) && t->inst == fam) {
    *c->m->diag = saved;
    c->m->diag->set = 0;
    return FAIL(c, "HIT_INDEX", "a boundary term of a path constructor of %s has the type %s, the family at another index", c->m->families[fam].name, show(c, t));
  }
  restore_diag(c, &saved);
  return 0;
}

/* The boundary of CTOR under its fields: the first POINTS fields of CTOR
   (with FIELDS their checked types) and then its interval fields are
   locals. The family parameters are already locals (check_family). Each
   branch has the family at the parameters and RESULT, the result indices
   of CTOR, NULL for a uniform family. */
static const Core *boundary_core(Checker *c, uint32_t fam, const Ctor *ctor, const FieldInfo *fields, size_t points, const Core *const *result) {
  Machine *m = c->m;
  uint32_t p = m->families[fam].param_count;
  uint32_t q = result == NULL ? p : p + m->families[fam].index_count;
  const Value **params = arena_alloc(m->arena, ((size_t)q + 1u) * sizeof *params);
  Term *tube = arena_alloc(m->arena, sizeof *tube);
  const Term *cover = NULL;
  const Core *phi;
  const Core *a;
  Branch *bs;
  uint32_t n = 0;
  uint32_t i;
  size_t j;
  if (params == NULL || tube == NULL)
    return nul(FAIL(c, "OOM", "out of memory"));
  for (i = 0; i < p; i++)
    params[i] = val_var(m, c->level - p + i);
  /* Field j is over the earlier fields: evaluate it after they are pushed. */
  for (j = 0; j < points; j++)
    if (!push(c, fields[j].name, here(c, fields[j].type)))
      return NULL;
  /* The result indices at the parameters and the point fields. */
  for (i = p; i < q; i++) {
    params[i] = here(c, result[i - p]);
    if (params[i] == NULL)
      return NULL;
  }
  for (j = points; j < ctor->field_count; j++) {
    cover = cover_term(c, ctor, cover, ctor->fields[j].name);
    if (cover == NULL || !push_interval(c, ctor->fields[j].name))
      return NULL;
  }
  phi = check_face(c, cover);
  a = quote_value(m, c->level, val_op(m, VAL_OP, OP_FAMILY, fam, 0, params, q));
  if (phi == NULL || a == NULL)
    return NULL;
  tube->kind = TERM_LAM;
  tube->line = ctor->line;
  tube->col = ctor->col;
  tube->name = NULL;
  tube->nat = 0;
  tube->left = NULL;
  tube->right = ctor->boundary;
  bs = system_branches(c, tube, here(c, phi), &n);
  if (bs == NULL)
    return NULL;
  for (i = 0; i < n; i++) {
    bs[i].body = hcomp_branch(c, NULL, a, &bs[i]);
    if (bs[i].body == NULL)
      return nul(branch_index(c, fam, &bs[i]));
  }
  if (!system_overlaps(c, "_", bs, n))
    return NULL;
  return system_core(c, "_", bs, n);
}

/* The boundary `[ k1 -> t1, ... ]` of a path constructor,
   checked as the tube of an hcomp at the family: each branch has the
   family type at the parameters, the keys cover both endpoints of i (and j)
   (SYSTEM_COVER) and two branches agree where both keys hold
   (SYSTEM_OVERLAP). The core is OP_SYSTEM, each body under a path binder
   that no term can use, as an hcomp tube. The context comes back as it
   was. */
static const Core *check_boundary(Checker *c, uint32_t fam, const Ctor *ctor, const FieldInfo *fields, size_t points, const Core *const *result) {
  const Scope *scope = c->scope;
  const Env *env = c->env;
  uint32_t level = c->level;
  const Core *sys = boundary_core(c, fam, ctor, fields, points, result);
  c->scope = scope;
  c->env = env;
  c->level = level;
  return sys;
}

/* The result `: F params indices` of CTOR under its POINTS point fields
   is explicit for an indexed sort. Its head is the sort
   at its own parameters, and its index arguments check against the index
   telescope. A constructor of a uniform sort can state the sort at its
   parameters. RESULT gets the index cores, or NULL. */
static int ctor_result(Checker *c, uint32_t fam, const Ctor *ctor, uint32_t points, const Core *const **result) {
  const FamilyInfo *f = &c->m->families[fam];
  uint64_t level = 0;
  const Core *t;
  *result = NULL;
  if (ctor->result == NULL)
    return f->index_count == 0u ? 1 : FAIL(c, "HIT_INDEX", "the constructor %s of the indexed family %s needs a result `: %s ...` after its fields", ctor->name, f->name, f->name);
  t = check_type(c, ctor->result, &level);
  if (t == NULL)
    return 0;
  if (!own_family(c->m, fam, t, points) || t->inst != fam)
    return FAIL(c, "HIT_INDEX", "the result of %s must be %s at its own parameters", ctor->name, f->name);
  *result = f->index_count == 0u ? NULL : t->args + f->param_count;
  return 1;
}

/* A constructor takes point fields, then (a path constructor) 1 or 2
   interval fields `(i : I)` and a boundary. It fills the reserved slot
   SLOT. */
static int check_ctor(Checker *c, uint32_t fam, const Ctor *ctor, uint32_t slot) {
  Machine *m = c->m;
  FieldInfo *fields = arena_alloc(m->arena, (ctor->field_count + 1u) * sizeof *fields);
  CtorInfo *ci = &m->ctors[slot];
  const Core *const *result = NULL;
  const Scope *scope = c->scope;
  const Env *env = c->env;
  uint32_t level = c->level;
  const Core *boundary = NULL;
  size_t points = 0;
  size_t j;
  if (fields == NULL)
    return FAIL(c, "OOM", "out of memory");
  if (!name_free(c, ctor->name))
    return 0;
  for (j = 0; j < ctor->field_count; ) {
    size_t g = ctor->fields[j].group_count > 0 ? ctor->fields[j].group_count : 1u;
    size_t gi;
    int interval = is_interval(c, ctor->fields[j].type);
    if (j + g > ctor->field_count)
      g = ctor->field_count - j;
    for (gi = 0; gi < g; gi++) {
      size_t idx = j + gi;
      if (strcmp(ctor->fields[idx].name, ctor->name) == 0)
        return FAIL(c, "REFUSE_NAME", "%s is this domain constructor", ctor->name);
      for (size_t k = 0; k < idx; k++)
        if (strcmp(ctor->fields[idx].name, ctor->fields[k].name) == 0)
          return FAIL(c, "REFUSE_NAME", "%s is already a field of this domain constructor", ctor->fields[idx].name);
      if (interval && !name_free(c, ctor->fields[idx].name))
        return 0;
    }
    if (interval) {
      j += g;
      continue;
    }
    if (points < j)
      return FAIL(c, "HIT_BOUNDARY", "the point field %s of %s must come before the interval fields", ctor->fields[j].name, ctor->name);
    for (gi = 1u; gi < g; gi++)
      if (!name_free(c, ctor->fields[j + gi].name))
        return 0;
    if (!check_field(c, fam, &ctor->fields[j], fields, &fields[j], (uint32_t)points, ctor->field_count))
      return 0;
    {
      const Value *ftv = here(c, fields[j].type);
      const Core *base_core = fields[j].type;
      if (ftv == NULL)
        return 0;
      for (gi = 1u; gi < g; gi++) {
        fields[j + gi] = fields[j];
        fields[j + gi].name = ctor->fields[j + gi].name;
        fields[j + gi].type = core_shift(m, base_core, 0, (uint32_t)gi);
        if (fields[j + gi].type == NULL)
          return 0;
      }
      for (gi = 0; gi < g; gi++) {
        size_t idx = j + gi;
        path_field(m, fam, fields, (uint32_t)points);
        if (mentions_block(c, fields[idx].type) && !fields[idx].recursive && !fields[idx].path && !fields[idx].fun)
          return FAIL(c, "DOMAIN_FAMILY", "the field %s must be a direct recursive field, a strictly positive function field, or a path between earlier recursive fields", fields[idx].name);
        if (!push(c, fields[idx].name, ftv))
          return 0;
        points++;
      }
    }
    j += g;
  }
  if (!ctor_result(c, fam, ctor, (uint32_t)points, &result))
    return 0;
  c->scope = scope;
  c->env = env;
  c->level = level;
  if (ctor->field_count - points > 2u)
    return FAIL(c, "HIT_BOUNDARY", "%s has %u interval fields; a path constructor has 1 or 2", ctor->name, (unsigned)(ctor->field_count - points));
  if (points < ctor->field_count && ctor->boundary == NULL)
    return FAIL(c, "HIT_BOUNDARY", "the path constructor %s needs endpoint faces", ctor->name);
  /* A boundary with no interval field (a point constructor or a state)
     gives DOMAIN_FAMILY, as the USER guard of cdfc751 did. */
  if (points == ctor->field_count && ctor->boundary != NULL)
    return FAIL(c, "DOMAIN_FAMILY", "%s has a boundary but no interval field; only a path constructor has a boundary", ctor->name);
  if (ctor->boundary != NULL) {
    boundary = check_boundary(c, fam, ctor, fields, points, result);
    if (boundary == NULL)
      return 0;
  }
  ci->name = ctor->name;
  ci->family = fam;
  ci->fields = fields;
  ci->field_count = (uint32_t)points;
  ci->interval_count = (uint32_t)(ctor->field_count - points);
  ci->boundary = boundary;
  ci->result = result;
  return 1;
}


/* T has a free variable NAME. A local binder can shadow a block sort. */
static int names_var(const Term *t, const char *name) {
  if (t == NULL)
    return 0;
  if (t->kind == TERM_VAR && t->name != NULL && strcmp(t->name, name) == 0)
    return 1;
  if (names_var(t->left, name))
    return 1;
  if (t->kind == TERM_PI || t->kind == TERM_LAM || t->kind == TERM_SIGMA) {
    size_t k = term_count(t);
    for (size_t i = 0; i < k; i++) {
      const char *bn = term_name(t, i);
      if (bn != NULL && strcmp(bn, name) == 0)
        return 0;
    }
  }
  return names_var(t->right, name);
}

/* The header of the sort S of the block FIRST of COUNT sorts names no
   sort from S on: its parameters and its index telescope can name
   only the earlier sorts (BLOCK_ORDER). */
static int header_order(Checker *c, const Decl *first, uint32_t s, uint32_t count) {
  const Decl *d = &first[s];
  uint32_t t;
  size_t i;
  for (t = s; t < count; t++) {
    int named = 0;
    int shadowed = 0;
    for (i = 0; i < d->param_count && !shadowed; ) {
      size_t g = d->params[i].group_count > 0 ? d->params[i].group_count : 1u;
      if (i + g > d->param_count)
        g = d->param_count - i;
      named |= names_var(d->params[i].type, first[t].name);
      for (size_t gi = 0; gi < g; gi++)
        if (strcmp(d->params[i + gi].name, first[t].name) == 0)
          shadowed = 1;
      i += g;
    }
    if (!shadowed)
      named |= names_var(d->index, first[t].name);
    if (named)
      return FAIL(c, "BLOCK_ORDER", "the header of %s names the block sort %s; a header can name only the earlier sorts of its block", d->name, first[t].name);
  }
  return 1;
}

/* The header of the block sort D as the family FAM of the block FIRST of
   COUNT sorts: the parameters, then the index telescope `T1 -> ...
   -> Type 0`, in an empty context. Prop and SProp are not types there
   (NAME_UNKNOWN). The constructor slots of D are reserved here,
   so the constructors of a sort stay contiguous. */
static int check_header(Checker *c, const Decl *d, uint32_t fam, uint32_t first, uint32_t count, uint64_t universe) {
  Machine *m = c->m;
  FamilyInfo *f = &m->families[fam];
  const Core **params = arena_alloc(m->arena, (d->param_count + 1u) * sizeof *params);
  const Core **indices;
  const Term *t;
  uint32_t n = 0;
  size_t i;
  for (t = d->index; t != NULL && t->kind == TERM_PI; t = t->right)
    n += (uint32_t)term_count(t);
  indices = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *indices);
  if (params == NULL || indices == NULL)
    return FAIL(c, "OOM", "out of memory");
  c->scope = NULL;
  c->env = NULL;
  c->level = 0;
  for (i = 0; i < d->param_count; ) {
    size_t g = d->params[i].group_count > 0 ? d->params[i].group_count : 1u;
    size_t gi;
    uint64_t level = 0;
    const Core *base_core;
    const Value *pv;
    if (i + g > d->param_count)
      g = d->param_count - i;
    base_core = check_type(c, d->params[i].type, &level);
    pv = here(c, base_core);
    /* Expose universe and higher-kind aliases before the cell check. */
    if (pv != NULL)
      base_core = quote_value(m, c->level, pv);
    if (base_core == NULL || pv == NULL)
      return 0;
    for (gi = 0; gi < g; gi++) {
      params[i + gi] = core_shift(m, base_core, 0, (uint32_t)gi);
      if (params[i + gi] == NULL || !push(c, d->params[i + gi].name, pv))
        return 0;
    }
    i += g;
  }
  for (t = d->index, i = 0; t != NULL && t->kind == TERM_PI; t = t->right) {
    size_t g = term_count(t);
    size_t gi;
    uint64_t level = 0;
    const Core *base_core = check_type(c, t->left, &level);
    const Value *iv = here(c, base_core);
    if (iv != NULL)
      base_core = quote_value(m, c->level, iv);
    if (base_core == NULL || iv == NULL)
      return 0;
    for (gi = 0; gi < g; gi++, i++) {
      const char *bn = term_name(t, gi);
      indices[i] = core_shift(m, base_core, 0, (uint32_t)gi);
      if (indices[i] == NULL || !push(c, bn == NULL ? "_" : bn, iv))
        return 0;
    }
  }
  if (t != NULL && (t->kind != TERM_UNIV || t->nat != 0u))
    return FAIL(c, "TYPE_MISMATCH", "the index telescope of %s must end in Type 0", d->name);
  f->name = d->name;
  f->param_types = params;
  f->param_count = (uint32_t)d->param_count;
  f->index_types = indices;
  f->index_count = n;
  f->block_first = first;
  f->block_count = count;
  f->first_ctor = m->ctor_count;
  f->ctor_count = (uint32_t)d->ctor_count;
  f->universe = universe;
  f->origin = d->origin;
  f->complete = 0;
  f->local_truncation = strcmp(d->name, "Trunc1") == 0;
  f->private_inputs = strcmp(d->name, "Location") == 0 || strcmp(d->name, "Expression") == 0 ||
                      strcmp(d->name, "Step") == 0 || strcmp(d->name, "Satisfies") == 0;
  for (i = 0; i < d->ctor_count; i++) {
    memset(&m->ctors[m->ctor_count + i], 0, sizeof m->ctors[0]);
    m->ctors[m->ctor_count + i].family = fam;
  }
  m->ctor_count += (uint32_t)d->ctor_count;
  m->family_count++;
  return 1;
}

/* A block of sorts D[0 .. block_count); a family outside a block is a
   block of one. All headers bind first, then the point constructors of
   all sorts, then the path constructors of all sorts, so a boundary can
   name a point constructor of a later sort. The sorts of the block are in
   scope in the fields, so a field can be recursive. */
static int check_family(Checker *c, const Decl *d) {
  Machine *m = c->m;
  uint32_t first = m->family_count;
  uint32_t count = 1u;
  uint32_t first_ctor = m->ctor_count;
  uint64_t *universes = arena_alloc(m->arena, (size_t)count * sizeof *universes);
  uint32_t s;
  int pass;
  if (universes == NULL)
    return FAIL(c, "OOM", "out of memory");
  memset(universes, 0, (size_t)count * sizeof *universes);
  c->self = first;
  c->self_count = count;
  /* A later sort can raise the universe of an earlier sort. Recheck
     headers and constructors until these monotone universe bounds settle,
     so no core retains an elaboration made at a provisional lower level. */
  for (;;) {
    int changed = 0;
    m->family_count = first;
    m->ctor_count = first_ctor;
    for (s = 0; s < count; s++) {
      m->def = d[s].name;
      if (s > 0u && !name_free(c, d[s].name))
        return 0;
      if (!header_order(c, d, s, count) || !check_header(c, &d[s], first + s, first, count, universes[s]))
        return 0;
    }
    if (!cell_header(c, d, first, count))
      return 0;
    for (pass = 0; pass < 2; pass++) {
      for (s = 0; s < count; s++) {
        const FamilyInfo *f = &m->families[first + s];
        size_t i;
        m->def = d[s].name;
        c->scope = NULL;
        c->env = NULL;
        c->level = 0;
        for (i = 0; i < d[s].param_count; i++)
          if (!push(c, d[s].params[i].name, here(c, f->param_types[i])))
            return 0;
        for (i = 0; i < d[s].ctor_count; i++)
          if ((d[s].ctors[i].boundary != NULL) == (pass == 1) && !check_ctor(c, first + s, &d[s].ctors[i], f->first_ctor + (uint32_t)i))
            return 0;
      }
    }
    for (s = 0; s < count; s++) {
      changed |= universes[s] != m->families[first + s].universe;
      universes[s] = m->families[first + s].universe;
    }
    if (!changed)
      break;
  }
  if (count == 1u && has_type_param(&m->families[first]) && !cell_generators(c, d, first))
    return 0;
  /* Each point operation contributes its tag and every field in order.
     A path boundary needs a different eliminator, local to Trunc1. */
  for (s = 0; s < count; s++) {
    FamilyInfo *f = &m->families[first + s];
    uint32_t j;
    if (!f->ctor_count || f->origin != ORIGIN_DOMAIN)
      return FAIL(c, "REFUSE_QUOTIENT", "a data signature must come from the closed domain");
    for (j = 0; j < f->ctor_count; j++) {
      const CtorInfo *op = &m->ctors[f->first_ctor + j];
      if (op->name == NULL || (op->interval_count && !f->local_truncation))
        return FAIL(c, "REFUSE_QUOTIENT", "a data observer needs a complete point operation");
    }
    f->complete = 1;
  }
  return 1;
}

const Core *check_signature(Machine *m, const Term *term, uint64_t *level) {
  Checker c;
  DeclList empty = {0};
  memset(&c, 0, sizeof c);
  c.m = m;
  c.decls = &empty;
  c.self = NO_FAMILY;
  m->def = "signature";
  return check_type(&c, term, level);
}

int check_available(Machine *m, const char *name) {
  Checker c;
  memset(&c, 0, sizeof c);
  c.m = m;
  m->def = name;
  return name_free(&c, name);
}

static int path_conclusion(Machine *m, const Value *type, uint32_t limit) {
  uint32_t depth = 0;
  /* One telescope node may introduce many binders. Refuse an unknown
     conclusion instead of losing a proof. */
  while (type && type->kind == VAL_PI) {
    const Value *arg;
    if (depth >= limit)
      return diag_fail(m->diag, "SCOPE_LIMIT", m->def, "proof telescope exceeds the scope bound");
    arg = val_fresh(m, depth, type->dom);
    if (!arg) return 0;
    type = closure_apply(m, type, arg);
    depth++;
  }
  return type && type->kind == VAL_PATHP;
}

int check_proposition(Machine *m, const Value *type) {
  return path_conclusion(m, type, EVAL_DEPTH_LIMIT);
}

int report_checked_path(Machine *m, const Value *type) {
  /* A checked ordinary definition may cross several scopes through
     aliases. Walk iteratively in a separate reporting arena. Bound
     levels below the evaluator's reserved range for fresh variables. */
  return path_conclusion(m, type, KAN_FRESH_BASE);
}

static int check_def(Checker *c, const Decl *d, const CheckReuse *reuse) {
  Machine *m = c->m;
  const DefInfo *old = reuse && d->origin == ORIGIN_PROGRAM ? reuse->prior : NULL;
  uint64_t level = old ? old->universe : 0;
  const Core *t = old ? old->checked_type : check_type(c, d->type, &level);
  const Value *tv = here(c, t);
  const Core *body = old && reuse->use_body ? old->body : check(c, d->body, tv);
  if (m->def_count >= m->def_cap) return FAIL(c, "DEF_LIMIT", "too many definitions");
  if (d->is_law && !check_proposition(m, tv))
    return FAIL(c, "LAW_TYPE", "a law must conclude with Path or PathP");
  DefInfo *info = &m->defs[m->def_count];
  if (body == NULL || m->diag->set)
    return 0;
  info->name = d->name;
  info->origin = d->origin;
  info->checked_type = t;
  info->universe = level;
  info->body = body;
  info->type = tv;
  info->value = NULL;
  info->law_only = d->is_law;
  info->line = d->line;
  info->col = d->col;
  m->def_count++;
  return 1;
}

static int check_decl(Checker *c, const Decl *d, const CheckReuse *reuse) {
  if (d->kind == DECL_FAMILY && d->origin == ORIGIN_PROGRAM)
    return FAIL(c, "REFUSE_DATA", "a guest cannot extend the repair domain");
  if (d->kind == DECL_AXIOM)
    return FAIL(c, "REFUSE_AXIOM", "an axiom has no proof");
  if (d->is_rec)
    return FAIL(c, "REFUSE_REC", "use a bounded fold or unfold");
  if (!name_free(c, d->name))
    return 0;
  return d->kind == DECL_FAMILY ? check_family(c, d) : check_def(c, d, reuse);
}

int check_program(Arena *arena, const DeclList *decls, Machine *m, Diag *diag) {
  return check_incremental(arena, decls, m, diag, NULL);
}

int check_incremental(Arena *arena, const DeclList *decls, Machine *m, Diag *diag,
                      const CheckReuse *reuse) {
  Checker c;
  size_t ctors = 0;
  size_t i;
  memset(m, 0, sizeof *m);
  m->arena = arena;
  m->diag = diag;
  m->fuel = EVAL_FUEL_STEPS;
  if (diag->set) return 0;
  if (!presentations_valid())
    return diag_fail(diag, "REFUSE_QUOTIENT", NULL, "incomplete cell presentation");
  for (i = 0; i < decls->count; i++)
    ctors += decls->items[i].ctor_count;
  m->defs = arena_alloc(arena, (decls->count + 1u) * sizeof *m->defs);
  m->families = arena_alloc(arena, (decls->count + 1u) * sizeof *m->families);
  m->ctors = arena_alloc(arena, (ctors + 1u) * sizeof *m->ctors);
  if (m->defs == NULL || m->families == NULL || m->ctors == NULL)
    return diag_fail(diag, "OOM", NULL, "out of memory");
  m->def_cap = (uint32_t)decls->count;
  m->family_cap = (uint32_t)decls->count;
  m->ctor_cap = (uint32_t)ctors;
  memset(&c, 0, sizeof c);
  c.m = m;
  c.decls = decls;
  for (i = 0; i < decls->count; i++) {
    c.decl_index = i;
    c.scope = NULL;
    c.env = NULL;
    c.level = 0;
    c.depth = 0;
    c.self = NO_FAMILY;
    m->def = decls->items[i].name;
    if (!check_decl(&c, &decls->items[i], reuse ? &reuse[i] : NULL) || diag->set) {
      if (decls->items[i].origin == ORIGIN_PROGRAM && !diag->line) {
        diag->line = decls->items[i].line;
        diag->col = decls->items[i].col;
      }
      return 0;
    }
  }
  m->def = NULL;
  return 1;
}

int entry_of(Machine *m, const Value *type, Entry *out) {
  const Value *t = type;
  memset(out, 0, sizeof *out);
  while (t != NULL && t->kind == VAL_PI) {
    if (!val_is(t->dom, OP_NAT) && !val_is(t->dom, OP_FLAG))
      return 0;
    if (out->param_count >= KAN_FRESH_BASE)
      return diag_fail(m->diag, "REFUSE_BUDGET", m->def, "entry type exceeds the binder bound");
    if (m->fuel == 0u)
      return diag_fail(m->diag, "EVAL_FUEL", m->def, "the evaluation takes more than %u steps", EVAL_FUEL_STEPS);
    m->fuel--;
    if (out->param_count < ENTRY_PARAMS_MAX)
      out->param_flag[out->param_count] = val_is(t->dom, OP_FLAG);
    t = closure_apply(m, t, val_var(m, out->param_count));
    out->param_count++;
  }
  out->result_flag = val_is(t, OP_FLAG);
  if ((val_is(t, OP_NAT) || val_is(t, OP_FLAG)) && out->param_count > ENTRY_PARAMS_MAX)
    return diag_fail(m->diag, "REFUSE_BUDGET", m->def, "a scalar entry exceeds %u parameters", ENTRY_PARAMS_MAX);
  return val_is(t, OP_NAT) || val_is(t, OP_FLAG);
}

static int parse_u64(const char *s, uint64_t *out) {
  uint64_t n = 0;
  size_t i;
  if (s[0] == '\0')
    return 0;
  for (i = 0; s[i] != '\0'; i++) {
    unsigned d = (unsigned)(unsigned char)s[i] - (unsigned)'0';
    if (d > 9u || n > (UINT64_MAX - d) / 10u)
      return 0;
    n = n * 10u + d;
  }
  *out = n;
  return 1;
}

/* An entry argument: a Nat in decimal, or a Flag as 0 or 1. */
static const Value *entry_arg(Machine *m, const char *text, int is_flag) {
  uint64_t n = 0;
  if (!parse_u64(text, &n) || (is_flag && n > 1u)) {
    diag_fail(m->diag, "EVAL_ARGS", m->def, "'%s' is not a %s", text, is_flag ? "Flag (0 or 1)" : "Nat (0 to 2^64-1)");
    return NULL;
  }
  return is_flag ? val_make(m, n == 1u ? OP_FLAG_YES : OP_FLAG_NO, 0, 0, NULL, NULL, NULL) : val_nat(m, n);
}

static int print_result(Machine *m, const char *name, const Value *v, FILE *out, FILE *err) {
  int rc;
  (void)err;
  if (v->kind == VAL_NAT)
    rc = fprintf(out, "%llu\n", (unsigned long long)v->nat);
  else if (val_is(v, OP_FLAG_YES) || val_is(v, OP_FLAG_NO))
    rc = fprintf(out, "%d\n", val_is(v, OP_FLAG_YES));
  else {
    diag_fail(m->diag, "EVAL_ENTRY", name, "the scalar entry did not normalize");
    return 1;
  }
  if (rc >= 0) return 0;
  diag_fail(m->diag, "IO", name, "could not print the result");
  return 2;
}

int eval_command(Machine *m, const char *name, char *const *args, int arg_count, FILE *out, FILE *err) {
  uint32_t d = find_def(m, name);
  Entry entry;
  const Value *v;
  char *buf;
  uint32_t i;
  m->def = name;
  if (d == NO_DEF) {
    diag_fail(m->diag, "EVAL_ENTRY", name, "no definition has this name");
    return 1;
  }
  v = def_value(m, d);
  if (v == NULL)
    return 1;
  int is_entry = m->defs[d].law_only ? 0 : entry_of(m, m->defs[d].type, &entry);
  if (m->diag->set) return 1;
  if (!is_entry && arg_count != 0) {
    diag_fail(m->diag, "EVAL_ARGS", name, "the definition is not an entry, so it takes no arguments");
    return 2;
  }
  if (!is_entry) {
    buf = arena_alloc(m->arena, PRINT_MAX);
    if (buf == NULL)
      return diag_fail(m->diag, "OOM", name, "out of memory") + 1;
    if (!value_print(m, NULL, 0, v, buf, PRINT_MAX)) {
      diag_fail(m->diag, "EVAL_PRINT", name, "the normal form exceeds the printer limits");
      return 1;
    }
    if (fprintf(out, "%s\n", buf) >= 0) return 0;
    diag_fail(m->diag, "IO", name, "could not print the result");
    return 2;
  }
  if ((uint32_t)arg_count != entry.param_count) {
    diag_fail(m->diag, "EVAL_ARGS", name, "the entry takes %u arguments, found %d", entry.param_count, arg_count);
    return 2;
  }
  for (i = 0; i < entry.param_count && v != NULL; i++) {
    const Value *arg = entry_arg(m, args[i], entry.param_flag[i]);
    v = arg == NULL ? NULL : apply_value(m, v, arg);
  }
  if (v == NULL)
    return strcmp(m->diag->code != NULL ? m->diag->code : "", "EVAL_ARGS") == 0 ? 2 : 1;
  return print_result(m, name, v, out, err);
}
