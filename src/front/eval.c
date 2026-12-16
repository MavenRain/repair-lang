/* Normalization by evaluation for the closed repair kernel. */
#include "front/core.h"

#include <string.h>

#define PRINT_DEPTH_MAX 200u
#define PRINT_NAMES_MAX PRINT_DEPTH_MAX
#define VARIES 0xffu

typedef struct {
  const Value **items;
  uint32_t count;
  uint32_t cap;
} ValBuf;

typedef struct {
  const Value *const *cells;
  const Value *tail;
  uint32_t count;
} Spine;

static const char *const OP_NAMES[] = {
  [OP_NAT] = "Nat", [OP_FLAG] = "Flag", [OP_UNIT] = "Unit", [OP_PROD] = "Prod",
  [OP_SUM] = "Sum", [OP_OPTION] = "Option", [OP_LIST] = "List",
  [OP_FAMILY] = "?", [OP_UNIT_VAL] = "unit", [OP_FLAG_YES] = "flagYes",
  [OP_FLAG_NO] = "flagNo", [OP_PAIR] = "pair", [OP_INL] = "inl", [OP_INR] = "inr",
  [OP_NONE] = "none", [OP_SOME] = "some", [OP_NIL] = "nil", [OP_CONS] = "cons",
  [OP_PACK] = "pack", [OP_CTOR] = "?", [OP_FIRST] = "first",
  [OP_SECOND] = "second", [OP_EITHER] = "either", [OP_OPTION_ELIM] = "option", [OP_ELIM] = "elim",
  [OP_PURE] = "pure", [OP_MAP] = "map", [OP_BIND] = "bind", [OP_FOLD_NAT] = "fold",
  [OP_FOLD_LIST] = "fold", [OP_FOLD_FAMILY] = "fold", [OP_UNFOLD] = "unfold",
  [OP_FILTER] = "filter", [OP_WITNESS] = "witness", [OP_PAYLOAD] = "payload",
  [OP_NAT_ADD] = "natAdd", [OP_NAT_SUB] = "natSub",
  [OP_NAT_EQ] = "natEq", [OP_NAT_LE] = "natLe",
  [OP_FLAG_IF] = "flagIf",
  [OP_NAT_DIV] = "natDiv", [OP_NAT_MOD] = "natMod", [OP_PROJ] = "projection",
  [OP_DIRECTED] = "D", [OP_FACE] = "Face", [OP_DCONST] = "direction",
  [OP_DREV] = "rev", [OP_DMEET] = "dMeet", [OP_DJOIN] = "dJoin",
  [OP_DPAIR] = "coordinates", [OP_COORD] = "coordinate", [OP_IS_END] = "isEnd",
  [OP_DIR_END] = "dirEnd", [OP_FACE_MEET] = "faceMeet", [OP_FACE_JOIN] = "faceJoin",
  [OP_COE] = "coe", [OP_HFILL] = "hfill", [OP_COMP] = "comp", [OP_FIN_VALUE] = "finValue",
  [OP_INTERVAL] = "I", [OP_TRANSP] = "transp",
  [OP_SYSTEM] = "system", [OP_HCOMP] = "hcomp", [OP_FIN] = "Fin",
  [OP_FIN_ADD] = "finAdd", [OP_FIN_NEG] = "finNeg", [OP_FIN_CASE] = "finCase",
  [OP_GLUE] = "Glue", [OP_GLUE_ELEM] = "glue", [OP_UNGLUE] = "unglue",
  [OP_NONZERO] = "NonZero", [OP_NONZERO_OF] = "nonZero", [OP_NONZERO_VALUE] = "nonZeroValue",
  [OP_ADD_FITS] = "AddFits", [OP_MUL_FITS] = "MulFits", [OP_FITS] = "fits",
  [OP_ADD_FITS_OF] = "addFits", [OP_MUL_FITS_OF] = "mulFits", [OP_NAT_MUL] = "natMul",
  [OP_REALIZE] = "realize",
  [OP_SIGMA] = "Sigma",
  [OP_WORD] = "word",
};

/* The number of arguments of each operation. VARIES: it comes from the
   family tables. */
static const unsigned char OP_ARITY[] = {
  [OP_NAT] = 0, [OP_FLAG] = 0, [OP_UNIT] = 0, [OP_PROD] = 2, [OP_SUM] = 2,
  [OP_OPTION] = 1, [OP_LIST] = 1, [OP_FAMILY] = VARIES,
  [OP_UNIT_VAL] = 0, [OP_FLAG_YES] = 0, [OP_FLAG_NO] = 0, [OP_PAIR] = 2,
  [OP_INL] = 1, [OP_INR] = 1, [OP_NONE] = 0, [OP_SOME] = 1, [OP_NIL] = 0,
  [OP_CONS] = 2, [OP_PACK] = 2, [OP_CTOR] = VARIES, [OP_FIRST] = 1,
  [OP_SECOND] = 1, [OP_EITHER] = 3, [OP_OPTION_ELIM] = 3, [OP_ELIM] = VARIES, [OP_PURE] = 1,
  [OP_MAP] = 2, [OP_BIND] = 2, [OP_FOLD_NAT] = 3, [OP_FOLD_LIST] = 3,
  [OP_FOLD_FAMILY] = VARIES, [OP_UNFOLD] = 3, [OP_FILTER] = 2, [OP_WITNESS] = 1,
  [OP_PAYLOAD] = 1, [OP_NAT_ADD] = 3, [OP_NAT_SUB] = 2,
  [OP_NAT_EQ] = 2, [OP_NAT_LE] = 2, [OP_FLAG_IF] = 3,
  [OP_NAT_DIV] = 2, [OP_NAT_MOD] = 2, [OP_PROJ] = 1,
  [OP_DIRECTED] = 0, [OP_FACE] = 0, [OP_DCONST] = 0, [OP_DREV] = 1,
  [OP_DMEET] = 2, [OP_DJOIN] = 2, [OP_DPAIR] = 2, [OP_COORD] = 1,
  [OP_IS_END] = 1, [OP_DIR_END] = 1, [OP_FACE_MEET] = 2, [OP_FACE_JOIN] = 2,
  [OP_COE] = 4, [OP_HFILL] = 6, [OP_COMP] = 4, [OP_FIN_VALUE] = 2,
  [OP_INTERVAL] = 0, [OP_TRANSP] = 3,
  [OP_SYSTEM] = VARIES, [OP_HCOMP] = 4, [OP_FIN] = 1, [OP_FIN_ADD] = 3,
  [OP_FIN_NEG] = 2, [OP_FIN_CASE] = VARIES, [OP_GLUE] = 3, [OP_GLUE_ELEM] = 3,
  [OP_UNGLUE] = 4,
  [OP_NONZERO] = 1, [OP_NONZERO_OF] = 1, [OP_NONZERO_VALUE] = 1,
  [OP_ADD_FITS] = 2, [OP_MUL_FITS] = 2, [OP_FITS] = 0, [OP_ADD_FITS_OF] = 2,
  [OP_MUL_FITS_OF] = 2, [OP_NAT_MUL] = 3,
  [OP_REALIZE] = 2,
  [OP_SIGMA] = VARIES,
  [OP_WORD] = 0,
};

typedef enum {
  SCRUT_VALUE,
  SCRUT_NEUTRAL
} Scrut;

static const Value *oom(Machine *m) {
  diag_fail(m->diag, "OOM", m->def, "the arena limit is reached");
  return NULL;
}

static const Value *internal(Machine *m, const char *what) {
  diag_fail(m->diag, "INTERNAL", m->def, "the evaluator found %s", what);
  return NULL;
}

static int spend(Machine *m, uint64_t steps) {
  if (m->fuel >= steps) {
    m->fuel -= steps;
    return 1;
  }
  m->fuel = 0;
  return diag_fail(m->diag, "EVAL_FUEL", m->def, "the evaluation takes more than %u steps", EVAL_FUEL_STEPS);
}

static int enter(Machine *m) {
  if (m->depth < EVAL_DEPTH_LIMIT) {
    m->depth++;
    return 1;
  }
  return diag_fail(m->diag, "EVAL_DEPTH", m->def, "the evaluation nests deeper than %u levels", EVAL_DEPTH_LIMIT);
}

static Value *new_value(Machine *m, ValKind kind) {
  Value *v = arena_alloc(m->arena, sizeof *v);
  if (v == NULL || m->values == UINT32_MAX) {
    oom(m);
    return NULL;
  }
  v->serial = ++m->values;
  v->kind = kind;
  v->tag = CLOS_CORE;
  return v;
}

const Value *val_nat(Machine *m, uint64_t n) {
  Value *v = new_value(m, VAL_NAT);
  if (v != NULL)
    v->nat = n;
  return v;
}

const Value *val_var(Machine *m, uint32_t level) {
  Value *v = new_value(m, VAL_VAR);
  if (v != NULL)
    v->nat = level;
  return v;
}

const Value *val_univ(Machine *m, uint64_t level) {
  Value *v = new_value(m, VAL_UNIV);
  if (v != NULL)
    v->nat = level;
  return v;
}

/* 1 when each literal of A is in B. */
static int conj_subset(const IConj *a, const IConj *b) {
  uint32_t i = 0;
  uint32_t j = 0;
  while (i < a->count && j < b->count && a->lits[i] >= b->lits[j]) {
    i += a->lits[i] == b->lits[j];
    j++;
  }
  return i == a->count;
}

static int conj_cmp(const IConj *a, const IConj *b) {
  uint32_t i;
  if (a->count != b->count)
    return a->count < b->count ? -1 : 1;
  for (i = 0; i < a->count; i++)
    if (a->lits[i] != b->lits[i])
      return a->lits[i] < b->lits[i] ? -1 : 1;
  return 0;
}

static int conj_union(Machine *m, const IConj *a, const IConj *b, IConj *out) {
  uint32_t *lits = arena_alloc(m->arena, ((size_t)a->count + b->count + 1u) * sizeof *lits);
  uint32_t i = 0;
  uint32_t j = 0;
  uint32_t k = 0;
  if (lits == NULL) {
    oom(m);
    return 0;
  }
  while (i < a->count || j < b->count) {
    int take_a = j == b->count || (i < a->count && a->lits[i] <= b->lits[j]);
    int take_b = i == a->count || (j < b->count && b->lits[j] <= a->lits[i]);
    lits[k++] = take_a ? a->lits[i] : b->lits[j];
    i += take_a;
    j += take_b;
  }
  if (k > DIM_ATOM_LIMIT)
    return diag_fail(m->diag, "DIM_LIMIT", m->def, "too many atoms in a meet");
  out->lits = lits;
  out->count = k;
  return 1;
}

/* The normal form of the join of the N conjunctions CS: absorption, then
   the canonical order. */
static const Value *ival_make(Machine *m, const IConj *cs, uint32_t n) {
  IConj *out;
  Value *v;
  uint32_t i;
  uint32_t j;
  uint32_t k = 0;
  int drop;
  if (n > FACE_LIMIT) {
    diag_fail(m->diag, "DIM_LIMIT", m->def, "too many clauses in a dimension or face");
    return NULL;
  }
  if (!spend(m, (uint64_t)n * n))
    return NULL;
  out = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *out);
  if (out == NULL)
    return oom(m);
  for (i = 0; i < n; i++) {
    drop = 0;
    for (j = 0; j < n && !drop; j++)
      drop = j != i && conj_subset(&cs[j], &cs[i]) && (cs[j].count < cs[i].count || j < i);
    for (j = k; j > 0 && !drop && conj_cmp(&out[j - 1u], &cs[i]) > 0; j--)
      out[j] = out[j - 1u];
    if (!drop) {
      out[j] = cs[i];
      k++;
    }
  }
  v = new_value(m, VAL_IVAL);
  if (v == NULL)
    return NULL;
  v->conj = out;
  v->conj_count = k;
  return v;
}

static const Value *ival_lit(Machine *m, uint32_t lit) {
  uint32_t *lits = arena_alloc(m->arena, sizeof *lits);
  IConj c;
  if (lits == NULL)
    return oom(m);
  lits[0] = lit;
  c.lits = lits;
  c.count = 1;
  return ival_make(m, &c, 1);
}

/* An equality binder has one atom. A directed binder has two independent
   atoms. The low bit only occurs in a face test, never in a position. */
static const Value *coordinate(Machine *m, uint32_t level, uint32_t slot) {
  if (level > (UINT32_MAX - 5u) / 6u || slot > 2u)
    return internal(m, "a dimension outside the level bound");
  return ival_lit(m, 6u * level + 2u * slot);
}

const Value *val_ivar(Machine *m, uint32_t level) {
  return coordinate(m, level, 0);
}

static const Value *direction(Machine *m, const Value *p, const Value *q) {
  const Value *a[2];
  if (p == NULL || q == NULL)
    return NULL;
  if (p->kind != VAL_IVAL || q->kind != VAL_IVAL)
    return internal(m, "an invalid coordinate");
  a[0] = p;
  a[1] = q;
  return val_op(m, VAL_DVAL, OP_DPAIR, 0, 0, a, 2);
}

const Value *val_dvar(Machine *m, uint32_t level) {
  const Value *p = coordinate(m, level, 1);
  return direction(m, p, coordinate(m, level, 2));
}

const Value *val_fresh(Machine *m, uint32_t level, const Value *type) {
  if (val_is(type, OP_INTERVAL))
    return val_ivar(m, level);
  if (val_is(type, OP_DIRECTED))
    return val_dvar(m, level);
  return val_var(m, level);
}

const Value *val_iend(Machine *m, int side) {
  IConj c;
  unsigned end = side ? 1u : 0u;
  if (m->ends[end] != NULL)
    return m->ends[end];
  c.lits = NULL;
  c.count = 0;
  m->ends[end] = ival_make(m, &c, end);
  return m->ends[end];
}

static int lattice_value(const Value *v) {
  return v != NULL && (v->kind == VAL_IVAL || v->kind == VAL_FACE);
}

static const Value *ival_join(Machine *m, const Value *a, const Value *b) {
  IConj *cs;
  uint32_t i;
  if (a == NULL || b == NULL)
    return NULL;
  if (!lattice_value(a) || !lattice_value(b))
    return internal(m, "a join outside the interval or face lattice");
  cs = arena_alloc(m->arena, ((size_t)a->conj_count + b->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < a->conj_count; i++)
    cs[i] = a->conj[i];
  for (i = 0; i < b->conj_count; i++)
    cs[a->conj_count + i] = b->conj[i];
  return ival_make(m, cs, a->conj_count + b->conj_count);
}

static const Value *ival_meet(Machine *m, const Value *a, const Value *b) {
  IConj *cs;
  uint32_t i;
  uint32_t j;
  if (a == NULL || b == NULL)
    return NULL;
  if (!lattice_value(a) || !lattice_value(b))
    return internal(m, "a meet outside the interval or face lattice");
  if (b->conj_count != 0 && a->conj_count > FACE_LIMIT / b->conj_count) {
    diag_fail(m->diag, "DIM_LIMIT", m->def, "the product exceeds the face budget");
    return NULL;
  }
  cs = arena_alloc(m->arena, ((size_t)a->conj_count * b->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < a->conj_count; i++)
    for (j = 0; j < b->conj_count; j++)
      if (!conj_union(m, &a->conj[i], &b->conj[j], &cs[i * b->conj_count + j]))
        return NULL;
  return ival_make(m, cs, a->conj_count * b->conj_count);
}

static int ival_equal(const Value *a, const Value *b) {
  uint32_t i;
  if (!lattice_value(a) || !lattice_value(b) || a->conj_count != b->conj_count)
    return 0;
  for (i = 0; i < a->conj_count; i++)
    if (conj_cmp(&a->conj[i], &b->conj[i]) != 0)
      return 0;
  return 1;
}

int ival_is_end(const Value *v, int side) {
  if (v == NULL || (v->kind != VAL_IVAL && v->kind != VAL_FACE))
    return 0;
  return side != 0 ? v->conj_count == 1 && v->conj[0].count == 0 : v->conj_count == 0;
}

/* A literal and its negation are adjacent in a sorted conjunction, and the
   literal is the even one. */
static int conj_empty_face(const IConj *c) {
  uint32_t j;
  for (j = 1; j < c->count; j++)
    if ((c->lits[j - 1u] ^ 1u) == c->lits[j])
      return 1;
  return 0;
}

const Value *face_norm(Machine *m, const Value *phi) {
  IConj *cs;
  uint32_t i;
  uint32_t k = 0;
  if (phi == NULL || phi->kind == VAL_FACE)
    return phi;
  if (phi->kind != VAL_IVAL)
    return internal(m, "a face outside the endpoint lattice");
  cs = arena_alloc(m->arena, ((size_t)phi->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < phi->conj_count; i++)
    if (!conj_empty_face(&phi->conj[i]))
      cs[k++] = phi->conj[i];
  {
    const Value *dnf = ival_make(m, cs, k);
    Value *v;
    if (dnf == NULL)
      return NULL;
    v = new_value(m, VAL_FACE);
    if (v != NULL) {
      v->conj = dnf->conj;
      v->conj_count = dnf->conj_count;
    }
    return v;
  }
}

const Value *face_join(Machine *m, const Value *a, const Value *b) {
  return face_norm(m, ival_join(m, a, b));
}

const Value *face_meet(Machine *m, const Value *a, const Value *b) {
  return face_norm(m, ival_meet(m, a, b));
}

/* The zero face of a join requires each summand to vanish. In a meet
   one vanishing atom suffices. Nothing here constructs a reversed I. */
const Value *end_face(Machine *m, const Value *position, int side) {
  const Value *all;
  uint32_t i, j;
  if (position == NULL)
    return NULL;
  if (position->kind != VAL_IVAL)
    return internal(m, "a face test on a non-position");
  if (side)
    return face_norm(m, position);
  all = face_norm(m, val_iend(m, 1));
  for (i = 0; i < position->conj_count && all != NULL; i++) {
    const IConj *c = &position->conj[i];
    const Value *one = val_iend(m, 0);
    for (j = 0; j < c->count && one != NULL; j++)
      one = ival_join(m, one, ival_lit(m, c->lits[j] | 1u));
    all = face_meet(m, all, one);
  }
  return all;
}

static int face_implies(Machine *m, const Value *a, const Value *b) {
  const Value *face = face_norm(m, a);
  const Value *meet = face == NULL ? NULL : face_meet(m, face, b);
  return face != NULL && meet != NULL && ival_equal(face, meet);
}

int face_implies_val(Machine *m, const Value *a, const Value *b) {
  return face_implies(m, a, b);
}

static const Value *ival_face_atom(Machine *m, const Value *r, uint32_t atom, int side) {
  /* The literal that the map makes true, and the one it makes false.
     ATOM is 3 * level + slot (lit >> 1). */
  uint32_t keep = atom * 2u + (side != 0 ? 0u : 1u);
  uint32_t kill = keep ^ 1u;
  IConj *cs;
  uint32_t *lits;
  uint32_t i;
  uint32_t j;
  uint32_t n;
  uint32_t k = 0;
  int dead;
  if (r == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)r->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < r->conj_count; i++) {
    lits = arena_alloc(m->arena, ((size_t)r->conj[i].count + 1u) * sizeof *lits);
    if (lits == NULL)
      return oom(m);
    dead = 0;
    n = 0;
    for (j = 0; j < r->conj[i].count; j++) {
      dead |= r->conj[i].lits[j] == kill;
      lits[n] = r->conj[i].lits[j];
      n += r->conj[i].lits[j] != keep && r->conj[i].lits[j] != kill;
    }
    cs[k].lits = lits;
    cs[k].count = n;
    k += !dead;
  }
  return ival_make(m, cs, k);
}

const Value *ival_face(Machine *m, const Value *r, uint32_t level, int side) {
  if (level > (UINT32_MAX - 2u) / 3u)
    return internal(m, "a dimension level out of range");
  return ival_face_atom(m, r, level * 3u, side);
}

int env_face(Machine *m, const Env *env, const IConj *c, const Env **out) {
  const Value **vals;
  const Value *v;
  const Env *e;
  uint32_t n = 0;
  uint32_t i;
  uint32_t j;
  for (e = env; e != NULL; e = e->next)
    n++;
  vals = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *vals);
  if (vals == NULL) {
    oom(m);
    return 0;
  }
  for (e = env, i = 0; e != NULL; e = e->next, i++) {
    v = e->value;
    for (j = 0; j < c->count && v != NULL; j++) {
      uint32_t atom = c->lits[j] >> 1u;
      int side = (c->lits[j] & 1u) == 0u;
      if (v->kind == VAL_IVAL) {
        v = ival_face_atom(m, v, atom, side);
      } else if (v->kind == VAL_FACE) {
        v = face_norm(m, ival_face_atom(m, v, atom, side));
      } else if (v->kind == VAL_DVAL) {
        const Value *p = ival_face_atom(m, v->args[0], atom, side);
        v = direction(m, p, ival_face_atom(m, v->args[1], atom, side));
      }
    }
    if (v == NULL)
      return 0;
    vals[i] = v;
  }
  *out = NULL;
  for (i = n; i > 0; i--) {
    *out = env_push(m, *out, vals[i - 1u]);
    if (*out == NULL)
      return 0;
  }
  return 1;
}

static int quotient_arity(const Machine *m, Op op, uint32_t inst, uint32_t n);
static int quotient_head(Op op);
static int cell_arity(const Machine *m, Op op, uint32_t inst, uint32_t n);
static const Value *refuse_quotient(Machine *m, const char *reason);
static int nat_fits(int add, uint64_t x, uint64_t y);

const Value *val_op(Machine *m, ValKind kind, Op op, uint32_t inst, uint32_t field, const Value *const *args, uint32_t argc) {
  const Value **copy;
  Value *v;
  uint32_t i;
  if (kind == VAL_QUOT || quotient_head(op)) {
    if ((kind != VAL_OP && kind != VAL_QUOT) || field != 0u || !quotient_arity(m, op, inst, argc))
      return refuse_quotient(m, "invalid data telescope");
    kind = VAL_QUOT;
  }
  if (kind == VAL_OP && operation_kind(op) == CORE_CELL &&
      (op == OP_WORD || field != 0u || !cell_arity(m, op, inst, argc)))
    return refuse_quotient(m, "malformed cell observation");
  if (argc != 0u && args == NULL)
    return internal(m, "a missing operation argument vector");
  for (i = 0; i < argc; i++)
    if (args[i] == NULL)
      return NULL;
  copy = arena_alloc(m->arena, ((size_t)argc + 1u) * sizeof *copy);
  if (copy == NULL)
    return oom(m);
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  for (i = 0; i < argc; i++)
    copy[i] = args[i];
  v->op = op;
  v->inst = inst;
  v->field = field;
  v->args = copy;
  v->argc = argc;
  return v;
}

static const Value *make(Machine *m, ValKind kind, Op op, uint32_t inst, uint32_t argc, const Value *a, const Value *b, const Value *c) {
  const Value *args[3];
  if (argc > 3u)
    return internal(m, "too many arguments for a small operation");
  args[0] = a;
  args[1] = b;
  args[2] = c;
  return val_op(m, kind, op, inst, 0, args, argc);
}

const Value *val_make(Machine *m, Op op, uint32_t inst, uint32_t argc, const Value *a, const Value *b, const Value *c) {
  return make(m, VAL_OP, op, inst, argc, a, b, c);
}

static const Value *constant(Machine *m, Op op) {
  return make(m, VAL_OP, op, 0, 0, NULL, NULL, NULL);
}

static const Value *flag(Machine *m, int yes) {
  return constant(m, yes ? OP_FLAG_YES : OP_FLAG_NO);
}

const Value *val_arrow(Machine *m, const Value *dom, const Value *cod) {
  Value *v;
  if (dom == NULL || cod == NULL)
    return NULL;
  v = new_value(m, VAL_PI);
  if (v == NULL)
    return NULL;
  v->dom = dom;
  v->arg = cod;
  return v;
}

const Value *val_closure(Machine *m, ValKind kind, const char *name, const Value *dom, const Env *env, const Core *body) {
  Value *v;
  if (body == NULL || (dom == NULL && kind != VAL_LAM && kind != VAL_PLAM))
    return NULL;
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  v->name = name;
  v->dom = dom;
  v->env = env;
  v->body = body;
  return v;
}

const Value *val_closure_group(Machine *m, ValKind kind, const char *const *names, uint32_t group, const Value *dom, const Env *env, const Core *body) {
  Value *v;
  if (group <= 1u)
    return val_closure(m, kind, names != NULL ? names[0] : NULL, dom, env, body);
  if (body == NULL || names == NULL || (dom == NULL && kind != VAL_LAM && kind != VAL_PLAM))
    return NULL;
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  v->name = names[0];
  v->group_names = names;
  v->group = group;
  v->group_pos = 0;
  v->dom = dom;
  v->env = env;
  v->body = body;
  return v;
}

int val_is(const Value *v, Op op) {
  return v != NULL && v->kind == (quotient_head(op) ? VAL_QUOT : VAL_OP) && v->op == op;
}

const Env *env_push(Machine *m, const Env *env, const Value *value) {
  Env *e;
  if (value == NULL)
    return NULL;
  e = arena_alloc(m->arena, sizeof *e);
  if (e == NULL) {
    oom(m);
    return NULL;
  }
  e->value = value;
  e->next = env;
  return e;
}

static const Value *env_lookup(Machine *m, const Env *env, uint32_t index) {
  uint32_t i;
  for (i = 0; i < index && env != NULL; i++)
    env = env->next;
  if (env == NULL)
    return internal(m, "a variable outside its scope");
  return env->value;
}

const Value *def_value(Machine *m, uint32_t index) {
  DefInfo *d;
  if (index >= m->def_count)
    return internal(m, "an unknown definition");
  d = &m->defs[index];
  if (d->value == NULL) {
    if (d->body == NULL)
      return internal(m, "a definition has no body");
    d->value = eval_core(m, NULL, d->body);
  }
  return d->value;
}

static Scrut scrut_of(const Value *v) {
  switch (v->kind) {
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    return SCRUT_NEUTRAL;
  case VAL_NAT:
  case VAL_DVAL:
  case VAL_FACE:
  case VAL_UNIV:
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_QUOT:
  case VAL_OP:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_IVAL:
    return SCRUT_VALUE;
  }
  return SCRUT_VALUE;
}

/* During reindexing, collect the actual free variables of a checked
   wall in occurrence order. Ordinary, equality and directed variables
   keep their own semantic sorts. This context is sparse even when a
   transport comparison has used a fresh level above the user context. */
typedef struct WallEnv {
  uint32_t level;
  uint32_t count;
  const Env *head;
  const Env **tail;
} WallEnv;

/* Reserve a disjoint synthetic level band for nested regularity, face
   restriction, or presentation checks without colliding on outer levels. */
static int enter_synth_level(Machine *m, uint32_t *saved, uint32_t *out) {
  uint32_t limit = (UINT32_MAX - 5u) / 6u;
  uint32_t cur = m->synth_level ? m->synth_level : TRANSP_CONV_BASE;
  if (m->wall_env != NULL && cur <= m->wall_env->level) {
    if (m->wall_env->level > limit - SYNTH_LEVEL_STRIDE) {
      internal(m, "a dimension outside the level bound");
      return 0;
    }
    cur = m->wall_env->level + SYNTH_LEVEL_STRIDE;
  }
  if (cur > limit - SYNTH_LEVEL_STRIDE) {
    internal(m, "a dimension outside the level bound");
    return 0;
  }
  *saved = m->synth_level;
  *out = cur;
  m->synth_level = cur + SYNTH_LEVEL_STRIDE;
  return 1;
}

#include "quotient.inc"

/* 1 when the scrutinee S stops the operation: a neutral S gives the stuck
   operation. */
static int blocked(Machine *m, const Value *s, Op op, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n, const Value **out) {
  switch (scrut_of(s)) {
  case SCRUT_NEUTRAL:
    *out = val_op(m, VAL_STUCK, op, inst, field, a, n);
    return 1;
  case SCRUT_VALUE:
    return 0;
  }
  return 0;
}

static void buf_init(ValBuf *buf) {
  buf->items = NULL;
  buf->count = 0;
  buf->cap = 0;
}

static int buf_push(Machine *m, ValBuf *buf, const Value *v) {
  const Value **grown;
  uint32_t cap;
  uint32_t i;
  if (v == NULL)
    return 0;
  if (buf->count < buf->cap) {
    buf->items[buf->count++] = v;
    return 1;
  }
  cap = buf->cap == 0 ? 16u : buf->cap * 2u;
  grown = arena_alloc(m->arena, (size_t)cap * sizeof *grown);
  if (grown == NULL) {
    oom(m);
    return 0;
  }
  for (i = 0; i < buf->count; i++)
    grown[i] = buf->items[i];
  buf->items = grown;
  buf->cap = cap;
  buf->items[buf->count++] = v;
  return 1;
}

static int spine_of(Machine *m, const Value *xs, Spine *out) {
  ValBuf cells;
  buf_init(&cells);
  while (val_is(xs, OP_CONS)) {
    if (!buf_push(m, &cells, xs) || !spend(m, 1))
      return 0;
    xs = xs->args[1];
  }
  out->cells = cells.items;
  out->count = cells.count;
  out->tail = xs;
  return xs != NULL;
}

static const Value *build_list(Machine *m, const Value *const *items, uint32_t count, const Value *tail) {
  const Value *acc = tail;
  uint32_t i;
  for (i = count; i > 0 && acc != NULL; i--)
    acc = make(m, VAL_OP, OP_CONS, 0, 2, items[i - 1u], acc, NULL);
  return acc;
}

/* The end of a list result: nil stays nil, a neutral end gives OP FIRST
   END. */
static const Value *list_tail(Machine *m, const Value *tail, Op op, uint32_t inst, const Value *first) {
  switch (scrut_of(tail)) {
  case SCRUT_NEUTRAL:
    return make(m, VAL_STUCK, op, inst, 2, first, tail, NULL);
  case SCRUT_VALUE:
    break;
  }
  return val_is(tail, OP_NIL) ? tail : internal(m, "a list that does not end in nil");
}

const Value *apply_value(Machine *m, const Value *fn, const Value *arg) {
  Value *v;
  if (fn == NULL || arg == NULL)
    return NULL;
  switch (fn->kind) {
  case VAL_LAM:
    return closure_apply(m, fn, arg);
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    v = new_value(m, VAL_APP);
    if (v == NULL)
      return NULL;
    v->dom = fn;
    v->arg = arg;
    return v;
  case VAL_NAT:
  case VAL_UNIV:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_QUOT:
  case VAL_OP:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_IVAL:
  case VAL_DVAL:
  case VAL_FACE:
    break;
  }
  return internal(m, "an application of a value that is not a function");
}

static const Value *kan_apply(Machine *m, const Value *k, const Value *r);
static const Value *kan_apply_on(Machine *m, const Value *k, const Value *eff, const Value *r);
static const Value *reduce_op(Machine *m, Op op, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n);
const Value *closure_apply(Machine *m, const Value *binder, const Value *arg) {
  const Env *env;
  if (binder == NULL || arg == NULL)
    return NULL;
  if (binder->tag != CLOS_CORE)
    return kan_apply(m, binder, arg);
  if (binder->body == NULL)
    return binder->arg;
  env = env_push(m, binder->env, arg);
  if (env == NULL)
    return NULL;
  if (binder->group > 1u && binder->group_pos + 1u < binder->group) {
    Value *next = new_value(m, binder->kind);
    if (next == NULL)
      return NULL;
    next->name = binder->group_names[binder->group_pos + 1u];
    next->group_names = binder->group_names;
    next->group = binder->group;
    next->group_pos = binder->group_pos + 1u;
    next->dom = binder->dom;
    next->env = env;
    next->body = binder->body;
    return next;
  }
  return eval_core(m, env, binder->body);
}

const Value *path_apply(Machine *m, const Value *p, const Value *r, const Value *a, const Value *b) {
  Value *v;
  const Value **ends;
  if (p == NULL || r == NULL)
    return NULL;
  if (p->kind == VAL_PLAM)
    return closure_apply(m, p, r);
  if (scrut_of(p) != SCRUT_NEUTRAL)
    return internal(m, "a path application of a value that is not a path");
  /* The end point rule: a neutral path at i0 or i1 is its end. */
  if (ival_is_end(r, 0) && a != NULL)
    return a;
  if (ival_is_end(r, 1) && b != NULL)
    return b;
  ends = arena_alloc(m->arena, 2u * sizeof *ends);
  v = new_value(m, VAL_PAPP);
  if (ends == NULL || v == NULL)
    return oom(m);
  ends[0] = a;
  ends[1] = b;
  v->dom = p;
  v->arg = r;
  v->args = ends;
  v->argc = 2;
  return v;
}

static const Value *reduce_part(Machine *m, Op op, const Value *const *a, uint32_t n, Op ctor, uint32_t index) {
  const Value *out;
  if (blocked(m, a[0], op, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[0], ctor))
    return internal(m, "a projection of a value of the wrong type");
  return a[0]->args[index];
}

static const Value *reduce_either(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[2], OP_EITHER, 0, 0, a, n, &out))
    return out;
  if (val_is(a[2], OP_INL))
    return apply_value(m, a[0], a[2]->args[0]);
  if (val_is(a[2], OP_INR))
    return apply_value(m, a[1], a[2]->args[0]);
  return internal(m, "an either of a value that is not a Sum");
}

/* elim P c1 .. cn x with n = INST + 2. On a neutral or a
   formal hcomp at Sum or Unit, elim stays neutral. FIELD is 0 at Sum
   and Unit, and the family + 1 at a domain family. */
static const Value *elim_family(Machine *m, uint32_t family, const Value *const *a, uint32_t n);

static const Value *reduce_elim(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Value *x = a[n - 1u];
  const Value *out;
  if (field != 0u)
    return elim_family(m, field - 1u, a, n);
  if (blocked(m, x, OP_ELIM, inst, 0, a, n, &out))
    return out;
  if (val_is(x, OP_HCOMP))
    return val_op(m, VAL_STUCK, OP_ELIM, inst, 0, a, n);
  if (inst == 2u && val_is(x, OP_INL))
    return apply_value(m, a[1], x->args[0]);
  if (inst == 2u && val_is(x, OP_INR))
    return apply_value(m, a[2], x->args[0]);
  if (inst == 1u && val_is(x, OP_UNIT_VAL))
    return a[1];
  return internal(m, "an elim of a value that is not a Sum or Unit");
}

static const Value *reduce_option(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[2], OP_OPTION_ELIM, 0, 0, a, n, &out))
    return out;
  if (val_is(a[2], OP_NONE))
    return a[0];
  if (val_is(a[2], OP_SOME))
    return apply_value(m, a[1], a[2]->args[0]);
  return internal(m, "an option of a value that is not an Option");
}

static const Value *reduce_pure(Machine *m, uint32_t inst, const Value *x) {
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return make(m, VAL_OP, OP_SOME, 0, 1, x, NULL, NULL);
  case CARRIER_LIST:
    return make(m, VAL_OP, OP_CONS, 0, 2, x, constant(m, OP_NIL), NULL);
  case CARRIER_SUM:
    return make(m, VAL_OP, OP_INR, 0, 1, x, NULL, NULL);
  }
  return internal(m, "an unknown carrier");
}

static const Value *map_list(Machine *m, const Value *f, const Value *xs) {
  Spine s;
  ValBuf out;
  uint32_t i;
  if (!spine_of(m, xs, &s))
    return NULL;
  buf_init(&out);
  for (i = 0; i < s.count; i++)
    if (!buf_push(m, &out, apply_value(m, f, s.cells[i]->args[0])))
      return NULL;
  return build_list(m, out.items, out.count, list_tail(m, s.tail, OP_MAP, CARRIER_LIST, f));
}

static const Value *reduce_map(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *x = a[1];
  const Value *out;
  if (blocked(m, x, OP_MAP, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return val_is(x, OP_SOME) ? make(m, VAL_OP, OP_SOME, 0, 1, apply_value(m, a[0], x->args[0]), NULL, NULL) : x;
  case CARRIER_SUM:
    return val_is(x, OP_INR) ? make(m, VAL_OP, OP_INR, 0, 1, apply_value(m, a[0], x->args[0]), NULL, NULL) : x;
  case CARRIER_LIST:
    return map_list(m, a[0], x);
  }
  return internal(m, "an unknown carrier");
}

static int buf_append(Machine *m, ValBuf *buf, const Spine *s) {
  uint32_t i;
  for (i = 0; i < s->count; i++)
    if (!buf_push(m, buf, s->cells[i]->args[0]))
      return 0;
  return 1;
}

/* A list bind concatenates the lists F X. A neutral end in any of them
   leaves the whole bind stuck. */
static const Value *bind_list(Machine *m, const Value *const *a, uint32_t n) {
  Spine s;
  Spine t;
  ValBuf out;
  uint32_t i;
  if (!spine_of(m, a[0], &s))
    return NULL;
  if (scrut_of(s.tail) == SCRUT_NEUTRAL)
    return val_op(m, VAL_STUCK, OP_BIND, CARRIER_LIST, 0, a, n);
  buf_init(&out);
  for (i = 0; i < s.count; i++) {
    if (!spine_of(m, apply_value(m, a[1], s.cells[i]->args[0]), &t) || !buf_append(m, &out, &t))
      return NULL;
    if (scrut_of(t.tail) == SCRUT_NEUTRAL)
      return val_op(m, VAL_STUCK, OP_BIND, CARRIER_LIST, 0, a, n);
  }
  return build_list(m, out.items, out.count, list_tail(m, s.tail, OP_BIND, CARRIER_LIST, a[1]));
}

static const Value *reduce_bind(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *x = a[0];
  const Value *out;
  if (blocked(m, x, OP_BIND, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return val_is(x, OP_SOME) ? apply_value(m, a[1], x->args[0]) : x;
  case CARRIER_SUM:
    return val_is(x, OP_INR) ? apply_value(m, a[1], x->args[0]) : x;
  case CARRIER_LIST:
    return bind_list(m, a, n);
  }
  return internal(m, "an unknown carrier");
}

/* fold step z n: step applied n times to z. */
static const Value *reduce_fold_nat(Machine *m, const Value *const *a, uint32_t n) {
  const Value *acc = a[1];
  const Value *out;
  uint64_t k;
  if (blocked(m, a[2], OP_FOLD_NAT, 0, 0, a, n, &out))
    return out;
  if (a[2]->kind != VAL_NAT)
    return internal(m, "a fold of a value that is not a Nat");
  if (a[2]->nat > FOLD_LIMIT) {
    diag_fail(m->diag, "FOLD_LIMIT", m->def, "the natural fold exceeds its iteration budget");
    return NULL;
  }
  for (k = 0; k < a[2]->nat && acc != NULL; k++) {
    acc = spend(m, 1) ? apply_value(m, a[0], acc) : NULL;
  }
  return acc;
}

/* fold f z xs: the right fold. The end of the list is folded first. */
static const Value *reduce_fold_list(Machine *m, const Value *const *a) {
  const Value *acc = NULL;
  Spine s;
  uint32_t i;
  if (!spine_of(m, a[2], &s))
    return NULL;
  switch (scrut_of(s.tail)) {
  case SCRUT_NEUTRAL:
    acc = make(m, VAL_STUCK, OP_FOLD_LIST, 0, 3, a[0], a[1], s.tail);
    break;
  case SCRUT_VALUE:
    acc = val_is(s.tail, OP_NIL) ? a[1] : internal(m, "a list that does not end in nil");
    break;
  }
  for (i = s.count; i > 0 && acc != NULL; i--) {
    acc = apply_value(m, apply_value(m, a[0], s.cells[i - 1u]->args[0]), acc);
  }
  return acc;
}

/* The checked result type follows the cases. */
static const Value *fold_res(const Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases) {
  (void)m;
  (void)family;
  return cases[ncases];
}

static Core *new_core(Machine *m, CoreKind kind);

/* The sort of the recursive or function field FIELD of a constructor of
   FAMILY: the head of its type (or Pi codomain), a sort of the block. */
static uint32_t field_sort(const FieldInfo *field, uint32_t family) {
  const Core *t;
  if (field->has_sort)
    return field->sort;
  if (field->type == NULL)
    return family;
  t = field->path ? field->type->b : field->type;
  while (field->fun && t != NULL && t->kind == CORE_PI)
    t = t->b;
  return t != NULL && t->kind == CORE_QUOT && t->op == OP_FAMILY ? t->inst : family;
}

/* Core term `((var(fn_index) var(arity - 1)) ... var(0))` under ARITY binders. */
static const Core *fun_app_core(Machine *m, uint32_t fn_index, uint32_t arity) {
  Core *app = new_core(m, CORE_VAR);
  uint32_t j;
  if (app == NULL)
    return NULL;
  app->index = fn_index;
  for (j = 0; j < arity; j++) {
    Core *arg = new_core(m, CORE_VAR);
    Core *next = new_core(m, CORE_APP);
    if (arg == NULL || next == NULL)
      return NULL;
    arg->index = arity - 1u - j;
    next->a = app;
    next->b = arg;
    app = next;
  }
  return app;
}

/* Wraps BODY in INFO->fun_arity lambdas closing over ENV. */
static const Value *fun_wrap(Machine *m, const FieldInfo *info, const Env *env, const Core *body) {
  uint32_t arity = info->fun_arity;
  const char **names = arena_alloc(m->arena, (size_t)arity * sizeof *names);
  const Core *ft = info->type;
  uint32_t j;
  if (body == NULL || env == NULL || names == NULL)
    return names == NULL ? oom(m) : NULL;
  for (j = 0; j < arity; ) {
    if (ft != NULL && ft->kind == CORE_PI) {
      uint32_t g = ft->group > 1u ? ft->group : 1u;
      uint32_t k;
      for (k = 0; k < g && j < arity; k++, j++)
        names[j] = ft->group > 1u && ft->names != NULL && ft->names[k] != NULL ? ft->names[k] :
                   (ft->name != NULL ? ft->name : "e");
      ft = ft->b;
    } else {
      names[j++] = "e";
    }
  }
  for (j = arity; j > 1u; j--) {
    Core *lam = new_core(m, CORE_LAM);
    if (lam == NULL)
      return NULL;
    lam->name = names[j - 1u];
    lam->b = body;
    body = lam;
  }
  return val_closure(m, VAL_LAM, names[0], NULL, env, body);
}

/* A function field K : (b1 : B1) -> ... -> (bn : Bn) -> F ps idx through a
   fold: fun b1 .. bn => fold cases... res (K b1 .. bn). */
static const Value *fold_fun_field(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const FieldInfo *info, const Value *k) {
  uint32_t target = field_sort(info, family);
  uint32_t arity = info->fun_arity;
  const Value *res = fold_res(m, target, cases, ncases);
  const Env *env = k == NULL ? NULL : env_push(m, NULL, k);
  const Core **args = arena_alloc(m->arena, ((size_t)ncases + 2u) * sizeof *args);
  Core *body = new_core(m, CORE_OP);
  Core *var;
  uint32_t i;
  if (k == NULL || res == NULL)
    return NULL;
  if (args == NULL || body == NULL)
    return args == NULL ? oom(m) : NULL;
  for (i = 0; i < ncases && env != NULL; i++) {
    env = env_push(m, env, cases[i]);
    var = new_core(m, CORE_VAR);
    if (var == NULL)
      return NULL;
    var->index = arity + (ncases - i);
    args[i] = var;
  }
  env = env == NULL ? NULL : env_push(m, env, res);
  var = new_core(m, CORE_VAR);
  if (var == NULL)
    return NULL;
  var->index = arity;
  args[ncases] = var;
  args[ncases + 1u] = fun_app_core(m, arity + ncases + 1u, arity);
  if (args[ncases + 1u] == NULL)
    return NULL;
  body->op = OP_FOLD_FAMILY;
  body->inst = target;
  body->args = args;
  body->argc = ncases + 2u;
  return fun_wrap(m, info, env, body);
}

/* A function field K : (b1 : B1) -> ... -> (bn : Bn) -> F ps idx through an
   elim: fun b1 .. bn => elim P cases... (K b1 .. bn). */
static const Value *elim_fun_field(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const FieldInfo *info, const Value *k) {
  uint32_t arity = info->fun_arity;
  uint32_t keep = n - 1u;
  const Env *env = k == NULL ? NULL : env_push(m, NULL, k);
  const Core **args = arena_alloc(m->arena, (size_t)n * sizeof *args);
  Core *body = new_core(m, CORE_OP);
  Core *var;
  uint32_t i;
  if (k == NULL)
    return NULL;
  if (args == NULL || body == NULL)
    return args == NULL ? oom(m) : NULL;
  for (i = 0; i < keep && env != NULL; i++) {
    env = env_push(m, env, a[i]);
    var = new_core(m, CORE_VAR);
    if (var == NULL)
      return NULL;
    var->index = arity + (keep - 1u - i);
    args[i] = var;
  }
  args[keep] = fun_app_core(m, arity + keep, arity);
  if (args[keep] == NULL)
    return NULL;
  body->op = OP_ELIM;
  body->inst = n - 2u;
  body->field = family + 1u;
  body->args = args;
  body->argc = n;
  return fun_wrap(m, info, env, body);
}

/* CASES holds NCASES cases, then the result type RES at CASES[NCASES]. A
   block fold has the targets of its sorts at the end of the cases,
   and RES is the target of FAMILY. */
static const Value *stuck_fold(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const Value **args = arena_alloc(m->arena, ((size_t)ncases + 2u) * sizeof *args);
  uint32_t i;
  if (args == NULL)
    return oom(m);
  for (i = 0; i < ncases; i++)
    args[i] = cases[i];
  args[ncases] = fold_res(m, family, cases, ncases);
  args[ncases + 1u] = x;
  return val_op(m, VAL_STUCK, OP_FOLD_FAMILY, family, 0, args, ncases + 2u);
}

static const Value *fold_path(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *p);
static const Value *fold_hcomp(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x);
static const Value *fold_path_field(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, uint32_t field);
static const Value *fold_square(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *s);
static const Value *kan_closure4(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z, const Value *w);

/* fold case... x over a domain family: the case of the constructor of X,
   applied to its fields. A recursive field and a path field
   arrive folded. CASES holds
   NCASES cases, then the result type RES. A formal hcomp goes to
   fold_hcomp. */
static const Value *fold_family(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const FamilyInfo *fam;
  const CtorInfo *ctor;
  const Value *acc;
  const Value *field;
  uint32_t base;
  uint32_t i;
  if (x == NULL)
    return NULL;
  switch (scrut_of(x)) {
  case SCRUT_NEUTRAL:
    return stuck_fold(m, family, cases, ncases, x);
  case SCRUT_VALUE:
    break;
  }
  if (val_is(x, OP_HCOMP) && x->argc == 4u)
    return fold_hcomp(m, family, cases, ncases, x);
  if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count || family >= m->family_count)
    return internal(m, "a fold of a value that is not in the family");
  fam = &m->families[family];
  ctor = &m->ctors[x->inst];
  base = fam->first_ctor;
  if (ctor->family != family || x->inst < base || x->inst - base >= ncases || x->argc != fam->param_count + ctor->field_count + ctor->interval_count)
    return internal(m, "a fold of a constructor of another family");
  if (ctor->interval_count > 2u)
    return internal(m, "a fold of a constructor with more than 2 interval fields");
  if (!enter(m))
    return NULL;
  acc = cases[x->inst - base];
  for (i = 0; i < ctor->field_count && acc != NULL; i++) {
    field = x->args[fam->param_count + i];
    acc = apply_value(m, acc, ctor->fields[i].recursive ? fold_family(m, field_sort(&ctor->fields[i], family), cases, ncases, field) : ctor->fields[i].fun ? fold_fun_field(m, family, cases, ncases, &ctor->fields[i], field) : ctor->fields[i].path ? fold_path_field(m, family, cases, ncases, x, i) : field);
  }
  if (ctor->interval_count == 1u && acc != NULL)
    acc = fold_path(m, family, cases, ncases, x, acc);
  if (ctor->interval_count == 2u && acc != NULL)
    acc = fold_square(m, family, cases, ncases, x, acc);
  m->depth--;
  return acc;
}

/* (case args') @ r for the path constructor value X at position R.
   P is the case at the folded fields. The ends are the folds of
   X at i0 and i1, for a neutral P. */
static const Value *fold_path(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *p) {
  const Value *ends[2];
  const Value **a;
  uint32_t i;
  int side;
  for (side = 0; side < 2; side++) {
    a = arena_alloc(m->arena, (size_t)x->argc * sizeof *a);
    if (a == NULL)
      return oom(m);
    for (i = 0; i + 1u < x->argc; i++)
      a[i] = x->args[i];
    a[x->argc - 1u] = val_iend(m, side);
    ends[side] = fold_family(m, family, cases, ncases, val_ctor(m, x->inst, a, x->argc));
  }
  return path_apply(m, p, x->args[x->argc - 1u], ends[0], ends[1]);
}

/* The constructor value X with its 2 interval fields set to R1 and R2. At
   an end it reduces to its boundary. */
static const Value *ctor_at2(Machine *m, const Value *x, const Value *r1, const Value *r2) {
  const Value **a = arena_alloc(m->arena, (size_t)x->argc * sizeof *a);
  uint32_t i;
  if (a == NULL || r1 == NULL || r2 == NULL)
    return a == NULL ? oom(m) : NULL;
  for (i = 0; i + 2u < x->argc; i++)
    a[i] = x->args[i];
  a[x->argc - 2u] = r1;
  a[x->argc - 1u] = r2;
  return val_ctor(m, x->inst, a, x->argc);
}

/* (case args') @ r1 @ r2 for the constructor value X with 2 interval
   fields. S is the case at the folded fields, a square. For
   a neutral S, the outer ends are the folds of X at i0 and i1 in the
   first interval field, as paths in the second (CLOS_FOLD_FACE); the
   inner ends are the folds of X at r1 and i0, i1. */
static const Value *fold_square(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *s) {
  const Value *stuck = stuck_fold(m, family, cases, ncases, x);
  const Value *r1 = x->args[x->argc - 2u];
  const Value *outer[2];
  const Value *inner[2];
  int side;
  for (side = 0; side < 2; side++) {
    outer[side] = kan_closure4(m, VAL_PLAM, CLOS_FOLD_FACE, family, 3u, x, val_iend(m, side), stuck, NULL);
    inner[side] = fold_family(m, family, cases, ncases, ctor_at2(m, x, r1, val_iend(m, side)));
    if (outer[side] == NULL || inner[side] == NULL)
      return NULL;
  }
  return path_apply(m, path_apply(m, s, r1, outer[0], outer[1]), x->args[x->argc - 1u], inner[0], inner[1]);
}

/* A neutral elim over the domain family FAMILY. A holds the
   motive, the N - 2 cases and the scrutinee at A[N - 1]. */
static const Value *stuck_elim(Machine *m, uint32_t family, const Value *const *a, uint32_t n) {
  return val_op(m, VAL_STUCK, OP_ELIM, n - 2u, family + 1u, a, n);
}

/* The elim A[0 .. N - 1] at X in place of the scrutinee A[N - 1]. */
static const Value *elim_at(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *x) {
  const Value **b = arena_alloc(m->arena, (size_t)n * sizeof *b);
  uint32_t i;
  if (b == NULL)
    return oom(m);
  for (i = 0; i + 1u < n; i++)
    b[i] = a[i];
  b[n - 1u] = x;
  return elim_family(m, family, b, n);
}

/* (case fields) @ r for the path constructor value x = A[N - 1] at r. P is
   the case at the fields. The ends are the elims of x at i0 and i1, for a
   neutral P (as fold_path). */
static const Value *elim_path(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *p) {
  const Value *x = a[n - 1u];
  const Value *ends[2];
  const Value **b;
  uint32_t i;
  int side;
  for (side = 0; side < 2; side++) {
    b = arena_alloc(m->arena, (size_t)x->argc * sizeof *b);
    if (b == NULL)
      return oom(m);
    for (i = 0; i + 1u < x->argc; i++)
      b[i] = x->args[i];
    b[x->argc - 1u] = val_iend(m, side);
    ends[side] = elim_at(m, family, a, n, val_ctor(m, x->inst, b, x->argc));
  }
  return path_apply(m, p, x->args[x->argc - 1u], ends[0], ends[1]);
}

/* (case fields) @ r1 @ r2 for the constructor value x = A[N - 1] with 2
   interval fields. S is the case at the fields, a square. The faces are
   as in fold_square, over a stuck elim of x (CLOS_FOLD_FACE). */
static const Value *elim_square(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *s) {
  const Value *x = a[n - 1u];
  const Value *stuck = stuck_elim(m, family, a, n);
  const Value *r1 = x->args[x->argc - 2u];
  const Value *outer[2];
  const Value *inner[2];
  int side;
  for (side = 0; side < 2; side++) {
    outer[side] = kan_closure4(m, VAL_PLAM, CLOS_FOLD_FACE, family, 3u, x, val_iend(m, side), stuck, NULL);
    inner[side] = elim_at(m, family, a, n, ctor_at2(m, x, r1, val_iend(m, side)));
    if (outer[side] == NULL || inner[side] == NULL)
      return NULL;
  }
  return path_apply(m, path_apply(m, s, r1, outer[0], outer[1]), x->args[x->argc - 1u], inner[0], inner[1]);
}

/* elim P c1 .. cn x over the domain family FAMILY. The case
   of the constructor of x takes each field, then for a recursive field its
   elim, and for a path field the elim along it (CLOS_FOLD_PATH). A path
   constructor and a squash go to elim_path and elim_square. A neutral x
   and a formal hcomp stay neutral. */
static const Value *elim_family(Machine *m, uint32_t family, const Value *const *a, uint32_t n) {
  const Value *x = a[n - 1u];
  const FamilyInfo *fam;
  const CtorInfo *ctor;
  const FieldInfo *f;
  const Value *acc;
  const Value *out;
  uint32_t p;
  uint32_t i;
  if (x == NULL)
    return NULL;
  if (blocked(m, x, OP_ELIM, n - 2u, family + 1u, a, n, &out))
    return out;
  if (val_is(x, OP_HCOMP))
    return stuck_elim(m, family, a, n);
  if (family >= m->family_count || !val_is(x, OP_CTOR) || x->inst >= m->ctor_count)
    return internal(m, "an elim of a value that is not in the family");
  fam = &m->families[family];
  ctor = &m->ctors[x->inst];
  p = fam->param_count;
  if (ctor->family != family || x->inst < fam->first_ctor || x->inst - fam->first_ctor >= n - 2u || x->argc != p + ctor->field_count + ctor->interval_count)
    return internal(m, "an elim of a constructor of another family");
  if (ctor->interval_count > 2u)
    return internal(m, "an elim of a constructor with more than 2 interval fields");
  if (!enter(m))
    return NULL;
  acc = a[1u + (x->inst - fam->first_ctor)];
  for (i = 0; i < ctor->field_count && acc != NULL; i++) {
    f = &ctor->fields[i];
    acc = apply_value(m, acc, x->args[p + i]);
    if (f->recursive && acc != NULL)
      acc = apply_value(m, acc, elim_at(m, family, a, n, x->args[p + i]));
    if (f->fun && acc != NULL)
      acc = apply_value(m, acc, elim_fun_field(m, family, a, n, f, x->args[p + i]));
    if (f->path && acc != NULL)
      acc = apply_value(m, acc, kan_closure4(m, VAL_PLAM, CLOS_FOLD_PATH, family, 4u, x->args[p + i], x->args[p + f->ends[0]], x->args[p + f->ends[1]], stuck_elim(m, family, a, n)));
  }
  if (ctor->interval_count == 1u && acc != NULL)
    acc = elim_path(m, family, a, n, acc);
  if (ctor->interval_count == 2u && acc != NULL)
    acc = elim_square(m, family, a, n, acc);
  m->depth--;
  return acc;
}

/* 1 when the step result R ends the list. *TAIL is then the end. */
static int unfold_end(Machine *m, const Value *g, uint64_t left, const Value *seed, const Value *r, const Value **tail) {
  const Value *p = val_is(r, OP_SOME) ? r->args[0] : r;
  if (val_is(r, OP_NONE)) {
    *tail = constant(m, OP_NIL);
    return 1;
  }
  switch (scrut_of(p)) {
  case SCRUT_NEUTRAL:
    *tail = make(m, VAL_STUCK, OP_UNFOLD, 0, 3, g, val_nat(m, left), seed);
    return 1;
  case SCRUT_VALUE:
    break;
  }
  if (val_is(p, OP_PAIR))
    return 0;
  *tail = internal(m, "an unfold step that is not an Option of a pair");
  return 1;
}

/* unfold g limit seed: at most LIMIT elements. */
static const Value *reduce_unfold(Machine *m, const Value *const *a, uint32_t n) {
  const Value *seed = a[2];
  const Value *out;
  const Value *r;
  const Value *tail = NULL;
  ValBuf items;
  uint64_t i;
  if (blocked(m, a[1], OP_UNFOLD, 0, 0, a, n, &out))
    return out;
  if (a[1]->kind != VAL_NAT)
    return internal(m, "an unfold limit that is not a Nat");
  if (a[1]->nat > FOLD_LIMIT) {
    diag_fail(m->diag, "FOLD_LIMIT", m->def, "the unfold exceeds its iteration budget");
    return NULL;
  }
  buf_init(&items);
  for (i = 0; i < a[1]->nat; i++) {
    r = spend(m, 1) ? apply_value(m, a[0], seed) : NULL;
    if (r == NULL)
      return NULL;
    if (unfold_end(m, a[0], a[1]->nat - i, seed, r, &tail))
      return build_list(m, items.items, items.count, tail);
    if (!buf_push(m, &items, r->args[0]->args[0]))
      return NULL;
    seed = r->args[0]->args[1];
  }
  return build_list(m, items.items, items.count, constant(m, OP_NIL));
}

static int filter_keeps(const Value *test) {
  return val_is(test, OP_FLAG_YES);
}

static const Value *filter_option(Machine *m, const Value *const *a, uint32_t n) {
  const Value *test;
  const Value *out;
  if (!val_is(a[1], OP_SOME))
    return a[1];
  test = apply_value(m, a[0], a[1]->args[0]);
  if (test == NULL)
    return NULL;
  if (blocked(m, test, OP_FILTER, CARRIER_OPTION, 0, a, n, &out))
    return out;
  return filter_keeps(test) ? a[1] : constant(m, OP_NONE);
}

static const Value *filter_list(Machine *m, const Value *const *a) {
  const Value *test;
  Spine s;
  ValBuf kept;
  uint32_t i;
  if (!spine_of(m, a[1], &s))
    return NULL;
  buf_init(&kept);
  for (i = 0; i < s.count; i++) {
    test = apply_value(m, a[0], s.cells[i]->args[0]);
    if (test == NULL)
      return NULL;
    switch (scrut_of(test)) {
    case SCRUT_NEUTRAL:
      return build_list(m, kept.items, kept.count, make(m, VAL_STUCK, OP_FILTER, CARRIER_LIST, 2, a[0], s.cells[i], NULL));
    case SCRUT_VALUE:
      break;
    }
    if (filter_keeps(test) && !buf_push(m, &kept, s.cells[i]->args[0]))
      return NULL;
  }
  return build_list(m, kept.items, kept.count, list_tail(m, s.tail, OP_FILTER, CARRIER_LIST, a[0]));
}

static const Value *reduce_filter(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[1], OP_FILTER, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return filter_option(m, a, n);
  case CARRIER_LIST:
    return filter_list(m, a);
  case CARRIER_SUM:
    break;
  }
  return internal(m, "a filter with no instance");
}

/* 1 when both arguments are numbers. Else *OUT is the stuck operation. */
static int nat_args(Machine *m, Op op, const Value *const *a, uint32_t n, uint64_t *x, uint64_t *y, const Value **out) {
  if (blocked(m, a[0], op, 0, 0, a, n, out) || blocked(m, a[1], op, 0, 0, a, n, out))
    return 0;
  if (a[0]->kind != VAL_NAT || a[1]->kind != VAL_NAT) {
    *out = internal(m, "a Nat operation on a value that is not a Nat");
    return 0;
  }
  *x = a[0]->nat;
  *y = a[1]->nat;
  return 1;
}

/* 1 when x + y (ADD) or x * y is at most 2^64 - 1. The product test is a
   divide under a non-zero test: the tcc host has no 128-bit type. */
static int nat_fits(int add, uint64_t x, uint64_t y) {
  return add ? y <= UINT64_MAX - x : x == 0 || y <= UINT64_MAX / x;
}

/* Compute natAdd a b w and natMul a b w. The last argument
   is the evidence that the result fits, so an open w stays stuck. The
   checker gives the closed value fits only when the result fits. */
static const Value *nat_arith(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out) || blocked(m, a[2], op, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[2], OP_FITS) || !nat_fits(op == OP_NAT_ADD, x, y))
    return internal(m, "a natAdd or natMul with evidence that does not hold");
  return val_nat(m, op == OP_NAT_ADD ? x + y : x * y);
}

/* addFits a b and mulFits a b return some fits when the result is at
   most 2^64 - 1, else none. */
static const Value *fits_of(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  return nat_fits(op == OP_ADD_FITS_OF, x, y) ? make(m, VAL_OP, OP_SOME, 0, 1, constant(m, OP_FITS), NULL, NULL) : constant(m, OP_NONE);
}
static const Value *nat_sub(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, OP_NAT_SUB, a, n, &x, &y, &out))
    return out;
  return val_nat(m, x < y ? 0 : x - y);
}

/* natDiv and natMod: the floor and the rest. The divisor is a
   NonZero Nat, so it is not 0. */
static const Value *nat_divmod(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  if (y == 0)
    return internal(m, "a natDiv or natMod with a 0 divisor");
  return val_nat(m, op == OP_NAT_DIV ? x / y : x % y);
}

/* Only the success branch exposes a NonZero Nat. */
static const Value *nonzero_of(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_NONZERO_OF, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind == VAL_NAT)
    return a[0]->nat == 0 ? constant(m, OP_NONE) : make(m, VAL_OP, OP_SOME, 0, 1, a[0], NULL, NULL);
  return internal(m, "nonZero on a value that is not a Nat");
}

/* nonZeroValue x: the base value. An open x stays stuck. */
static const Value *nonzero_value(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_NONZERO_VALUE, 0, 0, a, n, &out))
    return out;
  return a[0];
}

/* finAdd n a b: (a + b) mod n, with no overflow. A[0] is n. */
static const Value *fin_add(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t k = 0;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, OP_FIN_ADD, a, n, &k, &x, &out))
    return out;
  if (blocked(m, a[2], OP_FIN_ADD, 0, 0, a, n, &out))
    return out;
  if (a[2]->kind != VAL_NAT)
    return internal(m, "a Fin operation on a value that is not a number");
  y = a[2]->nat;
  if (x >= k || y >= k)
    return internal(m, "a Fin operand out of bounds");
  return val_nat(m, x >= k - y ? x - (k - y) : x + y);
}

/* finNeg n a: (n - a) mod n. A[0] is n. */
static const Value *fin_neg(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t k = 0;
  uint64_t x = 0;
  if (!nat_args(m, OP_FIN_NEG, a, n, &k, &x, &out))
    return out;
  if (x >= k)
    return internal(m, "a Fin operand out of bounds");
  return val_nat(m, x == 0 ? 0 : k - x);
}

/* The finAll case term: k, body0, ..., body(n-1). Body j at the literal j;
   a neutral k keeps the full argument list. At a literal, eval_op evals
   only the body of that literal, so a literal seldom gets here. */
static const Value *fin_case(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_FIN_CASE, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind != VAL_NAT || a[0]->nat >= n - 1u)
    return internal(m, "a Fin case on a value out of range");
  return a[a[0]->nat + 1u];
}

static const Value *nat_test(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  return flag(m, op == OP_NAT_EQ ? x == y : x <= y);
}

static const Value *reduce_flag_if(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_FLAG_IF, 0, 0, a, n, &out))
    return out;
  if (val_is(a[0], OP_FLAG_YES))
    return a[1];
  if (val_is(a[0], OP_FLAG_NO))
    return a[2];
  return internal(m, "a flagIf of a value that is not a Flag");
}

/* The Kan operations. A line L is a path value in U, and
   L(r) is L at the interval value r. A Kan rule gives a value at once; a
   rule that needs a function of an interval value gives a closure tag. */

static const Value *line_at(Machine *m, const Value *line, const Value *r) {
  return path_apply(m, line, r, NULL, NULL);
}

/* L at a fresh interval variable, never at i0: a neutral line can be a
   type former at i0. Eval has no level, so the Machine gives a level above
   each context level. A Kan rule reads only the head kind. */
static const Value *fresh_ivar(Machine *m) {
  if (m->fresh >= PROBE_LEVEL_BASE - KAN_FRESH_BASE)
    return internal(m, "an exhausted eigenvariable budget");
  return val_ivar(m, KAN_FRESH_BASE + m->fresh++);
}

static const Value *kan_closure_at(Machine *m, ValKind kind, const Value *dom, ClosTag tag, uint32_t field,
                                   uint32_t argc, const Value *x, const Value *y, const Value *z, const Value *w) {
  const Value **args;
  Value *v;
  if (argc > 4u || x == NULL || (argc > 1u && y == NULL) || (argc > 2u && z == NULL) || (argc > 3u && w == NULL))
    return NULL;
  args = arena_alloc(m->arena, 4u * sizeof *args);
  if (args == NULL)
    return oom(m);
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  args[0] = x;
  args[1] = y;
  args[2] = z;
  args[3] = w;
  v->name = kind == VAL_PLAM ? "i" : "x";
  if (val_is(dom, OP_INTERVAL) || val_is(dom, OP_DIRECTED))
    v->dom = dom;
  v->tag = tag;
  v->field = field;
  v->args = args;
  v->argc = argc;
  return v;
}

static const Value *kan_closure4(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z, const Value *w) {
  return kan_closure_at(m, kind, NULL, tag, field, argc, x, y, z, w);
}

static const Value *kan_closure(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z) {
  return kan_closure4(m, kind, tag, field, argc, x, y, z, NULL);
}

static const Value *hcomp(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base);
/* The part FIELD (0: witness, 1: payload) of the Sigma value U. */
static const Value *sigma_part(Machine *m, const Value *u, uint32_t field) {
  const Value *one[1];
  one[0] = u;
  return u == NULL ? NULL : reduce_part(m, field == 0u ? OP_WITNESS : OP_PAYLOAD, one, 1, OP_PACK, field);
}

const Value *val_sigma_part(Machine *m, const Value *u, uint32_t field) {
  return sigma_part(m, u, field);
}

/* hcomp, comp and hfill. A system is a
   VAL_OP OP_SYSTEM with the arguments key0, branch0, key1, branch1, ...;
   each branch is a PLAM over the tube variable. */

/* Normalize face keys, split disjunctive keys into single-conjunction clauses,
   and discard unreachable branches before projections or comparisons. */
static const Value *face_clause(Machine *m, const IConj *c) {
  IConj *one = arena_alloc(m->arena, sizeof *one);
  Value *v;
  if (one == NULL)
    return oom(m);
  *one = *c;
  v = new_value(m, VAL_FACE);
  if (v != NULL) {
    v->conj = one;
    v->conj_count = 1u;
  }
  return v;
}

static const Value *system_value(Machine *m, const Value *const *args, uint32_t argc) {
  const Value **keys;
  const Value **live;
  uint32_t k, c;
  uint32_t total = 0;
  uint32_t n = 0;
  if (argc % 2u != 0 || argc > 2u * FACE_LIMIT) {
    diag_fail(m->diag, "SYSTEM_LIMIT", m->def, "invalid or excessive tube count");
    return NULL;
  }
  keys = arena_alloc(m->arena, ((size_t)(argc / 2u) + 1u) * sizeof *keys);
  if (keys == NULL)
    return oom(m);
  for (k = 0; k + 1u < argc; k += 2u) {
    const Value *key = face_norm(m, args[k]);
    if (key == NULL)
      return NULL;
    keys[k / 2u] = key;
    if (!ival_is_end(key, 0)) {
      if (key->conj_count > FACE_LIMIT - total) {
        diag_fail(m->diag, "SYSTEM_LIMIT", m->def, "invalid or excessive tube count");
        return NULL;
      }
      total += key->conj_count;
    }
  }
  live = arena_alloc(m->arena, ((size_t)total * 2u + 1u) * sizeof *live);
  if (live == NULL)
    return oom(m);
  for (k = 0; k + 1u < argc; k += 2u) {
    const Value *key = keys[k / 2u];
    if (ival_is_end(key, 0))
      continue;
    if (key->conj_count == 1u) {
      live[n++] = key;
      live[n++] = args[k + 1u];
    } else {
      for (c = 0; c < key->conj_count; c++) {
        const Value *part = face_clause(m, &key->conj[c]);
        if (part == NULL)
          return NULL;
        live[n++] = part;
        live[n++] = args[k + 1u];
      }
    }
  }
  return val_op(m, VAL_OP, OP_SYSTEM, 0, 0, live, n);
}

static const Value *kan_closure_face(Machine *m, ValKind kind, const Value *dom, const Value *face,
                                     ClosTag tag, uint32_t field, uint32_t argc,
                                     const Value *x, const Value *y, const Value *z, const Value *w) {
  const Value *v = kan_closure_at(m, kind, dom, tag, field, argc, x, y, z, w);
  if (v != NULL)
    ((Value *)v)->face = face;
  return v;
}

/* SYS with each branch b replaced by the closure TAG of b and the EXTRA
   values X, Y, Z. Each generated closure retains its branch face. */
static const Value *sys_map(Machine *m, const Value *sys, ClosTag tag, uint32_t field, uint32_t extra, const Value *x, const Value *y, const Value *z) {
  const Value **args;
  uint32_t k;
  if (sys == NULL)
    return NULL;
  args = arena_alloc(m->arena, ((size_t)sys->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k + 1u < sys->argc; k += 2u) {
    const Value *orig = sys->args[k + 1u];
    const Value *face = sys->args[k];
    if (orig != NULL && orig->face != NULL) {
      face = face_meet(m, face, orig->face);
      if (face == NULL)
        return NULL;
    }
    args[k] = sys->args[k];
    args[k + 1u] = kan_closure_face(m, VAL_PLAM, NULL, face, tag, field, extra + 1u, orig, x, y, z);
  }
  return system_value(m, args, sys->argc);
}

/* SYS with one more branch KEY -> BRANCH. */
static const Value *sys_add(Machine *m, const Value *sys, const Value *key, const Value *branch) {
  const Value **args;
  uint32_t k;
  if (sys == NULL)
    return NULL;
  args = arena_alloc(m->arena, ((size_t)sys->argc + 2u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k < sys->argc; k++)
    args[k] = sys->args[k];
  args[sys->argc] = key;
  args[sys->argc + 1u] = branch;
  return system_value(m, args, sys->argc + 2u);
}

static const Value *constant_line(Machine *m, const Value *v) {
  return kan_closure(m, VAL_PLAM, CLOS_CONST, 0, 1, v, NULL, NULL);
}

/* 1 when TY is a domain family with a path constructor (a HIT). */
static int hit_type(const Machine *m, const Value *ty) {
  const FamilyInfo *f;
  uint32_t k;
  if (!val_is(ty, OP_FAMILY) || ty->inst >= m->family_count)
    return 0;
  f = &m->families[ty->inst];
  for (k = 0; k < f->ctor_count; k++)
    if (f->first_ctor + k < m->ctor_count && m->ctors[f->first_ctor + k].interval_count > 0u)
      return 1;
  return 0;
}

/* At a higher inductive family retain a formal composition for the fold. */
static const Value *hcomp_formal(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *args[4];
  args[0] = ty;
  args[1] = phi;
  args[2] = sys;
  args[3] = base;
  return val_op(m, VAL_OP, OP_HCOMP, 0, 0, args, 4);
}

/* fun (k : I) => fold (p @ k) for the path field FIELD of the constructor
   value X. The ends of p are the fields ENDS of X. The
   closure reads the cases from a stuck fold of X. */
static const Value *fold_path_field(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, uint32_t field) {
  const FieldInfo *f = &m->ctors[x->inst].fields[field];
  uint32_t p = m->families[family].param_count;
  return kan_closure4(m, VAL_PLAM, CLOS_FOLD_PATH, field_sort(f, family), 4u, x->args[p + field], x->args[p + f->ends[0]], x->args[p + f->ends[1]], stuck_fold(m, family, cases, ncases, x));
}

/* fold (hcomp F phi u u0) = hcomp RES phi (fun i => [ k -> fold (u i) ])
   (fold u0). CASES holds NCASES cases, then RES. The branches read the
   cases from a stuck fold of X (CLOS_SYS_FOLD). */
static const Value *fold_hcomp(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const Value *pack = stuck_fold(m, family, cases, ncases, x);
  const Value *sys = pack == NULL ? NULL : sys_map(m, x->args[2], CLOS_SYS_FOLD, family, 1, pack, NULL, NULL);
  const Value *base = sys == NULL ? NULL : fold_family(m, family, cases, ncases, x->args[3]);
  return base == NULL ? NULL : hcomp(m, fold_res(m, family, cases, ncases), x->args[1], sys, base);
}

/* The index of the branch of SYS under the first true (i1) key, or
   sys->argc when no key is true. hcomp and Glue use this search. */
static uint32_t true_branch(Machine *m, const Value *sys) {
  uint32_t k;
  (void)m;
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (ival_is_end(sys->args[k], 1))
      return k + 1u;
  return sys->argc;
}

/* A constructor value. The boundary of a path constructor is
   over the parameters, the point fields and the interval fields, in that
   order: at a true face the value is the branch, else it is the OP_CTOR
   value. `loop i0` is `base`. A point constructor has no boundary. */
static const Value *reduce_ctor(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Env *env = NULL;
  const Value *sys;
  uint32_t i;
  uint32_t k;
  if (!cell_arity(m, OP_CTOR, inst, n))
    return refuse_quotient(m, "invalid constructor telescope");
  if (m->ctors[inst].boundary == NULL)
    return val_op(m, VAL_OP, OP_CTOR, inst, field, a, n);
  for (i = 0; i < n; i++) {
    env = env_push(m, env, a[i]);
    if (env == NULL)
      return NULL;
  }
  sys = eval_core(m, env, m->ctors[inst].boundary);
  if (sys == NULL)
    return NULL;
  k = true_branch(m, sys);
  return k < sys->argc ? closure_apply(m, sys->args[k], val_iend(m, 1)) : val_op(m, VAL_OP, OP_CTOR, inst, field, a, n);
}

const Value *val_ctor(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  return reduce_ctor(m, inst, 0, a, n);
}

/* Glue. SYS is an OP_SYSTEM value as hcomp
   stores it. A Glue branch does not use its tube variable, so the branch
   at i1 is the branch at any point. */

/* The Glue operation OP over the N arguments A, with the face at index PHI
   normalized, as hcomp stores its face. */
static const Value *glue_op(Machine *m, ValKind kind, Op op, const Value *const *a, uint32_t n, uint32_t phi) {
  const Value *args[4];
  uint32_t i;
  for (i = 0; i < n && i < 4u; i++)
    args[i] = i == phi ? face_norm(m, a[i]) : a[i];
  return val_op(m, kind, op, 0, 0, args, i);
}

/* The branch of SYS under its first true key, at i1, in *OUT. 0 when no
   key is true. */
static int glue_true(Machine *m, const Value *sys, const Value **out) {
  uint32_t k = true_branch(m, sys);
  if (k >= sys->argc)
    return 0;
  *out = line_at(m, sys->args[k], val_iend(m, 1));
  return 1;
}

/* Glue A phi sys: a true key gives T, the witness of its branch pack T e.
   Else Glue is a type. */
static const Value *reduce_glue(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  const Value *t;
  const Value *raw;
  Value *out;
  GlueRec *rec;
  int active = glue_true(m, a[2], &branch);
  if (!active && !ival_is_end(a[1], 0))
    return glue_op(m, VAL_OP, OP_GLUE, a, n, 1);
  /* Return a fresh copy of T carrying RAW on top of any existing GlueRec
     stack of T (O(1) structural sharing). */
  t = active ? sigma_part(m, branch, 0) : a[0];
  raw = glue_op(m, VAL_OP, OP_GLUE, a, n, 1);
  if (t == NULL || raw == NULL)
    return NULL;
  out = arena_alloc(m->arena, sizeof *out);
  rec = arena_alloc(m->arena, sizeof *rec);
  if (out == NULL || rec == NULL)
    return oom(m);
  *out = *t;
  rec->raw = raw;
  rec->next = t->glue;
  out->glue = rec;
  return out;
}

/* glue sys a (args phi, sys, a): a true key gives t, its branch. Else glue
   is canonical. */
static const Value *reduce_glue_elem(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  if (ival_is_end(a[0], 0))
    return a[2];
  return glue_true(m, a[1], &branch) ? branch : glue_op(m, VAL_OP, OP_GLUE_ELEM, a, n, 0);
}

/* unglue A phi sys g. A true key gives witness e
   g, with e the payload of its branch pack T e. Test this first: its
   branch type may itself be Glue, with a glue constructor for g. Else
   unglue (glue sys a) is a, and a neutral g leaves unglue stuck. */
static const Value *reduce_unglue(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  if (ival_is_end(a[1], 0))
    return a[3];
  if (glue_true(m, a[2], &branch))
    return apply_value(m, sigma_part(m, sigma_part(m, branch, 1), 0), a[3]);
  if (val_is(a[3], OP_GLUE_ELEM) && a[3]->argc == 3u)
    return a[3]->args[2];
  return glue_op(m, VAL_STUCK, OP_UNGLUE, a, n, 1);
}

/* unglue G at the Glue type TY (args A, phi, sys), or NULL for a NULL G. */
static const Value *unglue_value(Machine *m, const Value *ty, const Value *g) {
  const Value *ua[4];
  if (ty == NULL || g == NULL)
    return NULL;
  ua[0] = ty->args[0];
  ua[1] = ty->args[1];
  ua[2] = ty->args[2];
  ua[3] = g;
  return reduce_unglue(m, ua, 4);
}

static const Value *sys_branch_at(Machine *m, const Value *br, const Value *key, const Value *r);

/* X restricted to the Glue key KEY. For a glue element X (args phi, sys,
   a), if KEY is disjoint from phi this reduces to base a; if KEY implies a
   branch key, this evaluates that branch under KEY. Else X. */
static const Value *glue_restrict(Machine *m, const Value *x, const Value *key) {
  const Value *sys;
  const Value *meet;
  uint32_t k;
  if (x == NULL || !val_is(x, OP_GLUE_ELEM) || x->argc != 3u)
    return x;
  meet = face_meet(m, key, x->args[0]);
  if (meet == NULL)
    return NULL;
  if (ival_is_end(meet, 0))
    return x->args[2];
  sys = x->args[1];
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (face_implies(m, key, sys->args[k]))
      return sys_branch_at(m, sys->args[k + 1u], key, val_iend(m, 1));
  return x;
}

static const Value *glue_restrict_deep(Machine *m, const Value *x, const Value *key) {
  if (key == NULL)
    return x;
  while (x != NULL && val_is(x, OP_GLUE_ELEM) && x->argc == 3u) {
    const Value *next;
    if (!spend(m, 1))
      return NULL;
    next = glue_restrict(m, x, key);
    if (next == x)
      break;
    x = next;
  }
  return x;
}

static int ival_touches_clause(const Value *v, const IConj *c) {
  uint32_t ci, li, j;
  if (v == NULL)
    return 0;
  for (ci = 0; ci < v->conj_count; ci++)
    for (li = 0; li < v->conj[ci].count; li++) {
      uint32_t atom = v->conj[ci].lits[li] >> 1u;
      for (j = 0; j < c->count; j++)
        if (atom == (c->lits[j] >> 1u))
          return 1;
    }
  return 0;
}

static int val_touches_clause(const Value *v, const IConj *c, unsigned *budget) {
  uint32_t i;
  const GlueRec *g;
  const Env *e;
  if (v == NULL)
    return 0;
  if ((v->kind == VAL_VAR || v->kind == VAL_NAT || v->kind == VAL_UNIV) && v->glue == NULL)
    return 0;
  if ((v->kind == VAL_IVAL || v->kind == VAL_FACE) && v->glue == NULL)
    return ival_touches_clause(v, c);
  if (v->kind == VAL_DVAL && v->glue == NULL)
    return ival_touches_clause(v->args[0], c) || ival_touches_clause(v->args[1], c);
  if (*budget == 0u)
    return 1;
  (*budget)--;
  for (g = v->glue; g != NULL; g = g->next)
    if (val_touches_clause(g->raw, c, budget))
      return 1;
  if (v->kind == VAL_IVAL || v->kind == VAL_FACE)
    return ival_touches_clause(v, c);
  if (v->kind == VAL_DVAL)
    return ival_touches_clause(v->args[0], c) || ival_touches_clause(v->args[1], c);
  if (val_touches_clause(v->face, c, budget))
    return 1;
  if (val_touches_clause(v->dom, c, budget) || val_touches_clause(v->arg, c, budget))
    return 1;
  for (i = 0; i < v->argc; i++)
    if (val_touches_clause(v->args[i], c, budget))
      return 1;
  for (e = v->env; e != NULL; e = e->next)
    if (val_touches_clause(e->value, c, budget))
      return 1;
  return 0;
}

static const Value *wall_on(Machine *m, uint32_t level, const Value *wall, const IConj *clause);

/* Restrict a captured value to a single-clause face before Kan elimination. */
static const Value *restrict_val(Machine *m, const Value *v, const Value *face) {
  unsigned budget = 256u;
  if (v == NULL || face == NULL || face->conj_count != 1u || face->conj[0].count == 0u)
    return v;
  if ((v->kind == VAL_VAR || v->kind == VAL_NAT || v->kind == VAL_UNIV) && v->glue == NULL)
    return v;
  if ((v->kind == VAL_IVAL || v->kind == VAL_FACE || v->kind == VAL_DVAL) && v->glue == NULL) {
    uint32_t j;
    if (v->kind == VAL_DVAL ?
        (!ival_touches_clause(v->args[0], &face->conj[0]) && !ival_touches_clause(v->args[1], &face->conj[0])) :
        !ival_touches_clause(v, &face->conj[0]))
      return v;
    for (j = 0; j < face->conj[0].count && v != NULL; j++) {
      uint32_t atom = face->conj[0].lits[j] >> 1u;
      int side = (face->conj[0].lits[j] & 1u) == 0u;
      if (v->kind == VAL_IVAL) {
        v = ival_face_atom(m, v, atom, side);
      } else if (v->kind == VAL_FACE) {
        v = face_norm(m, ival_face_atom(m, v, atom, side));
      } else {
        const Value *p = ival_face_atom(m, v->args[0], atom, side);
        v = direction(m, p, ival_face_atom(m, v->args[1], atom, side));
      }
    }
    return v;
  }
  if (val_touches_clause(v, &face->conj[0], &budget)) {
    uint32_t saved_lvl, wall_lvl;
    if (!enter_synth_level(m, &saved_lvl, &wall_lvl))
      return NULL;
    v = wall_on(m, wall_lvl, v, &face->conj[0]);
    m->synth_level = saved_lvl;
    if (v == NULL)
      return NULL;
  }
  return glue_restrict_deep(m, v, face);
}

/* Evaluate a system branch under its face KEY before applying projections
   or eliminators that are well-typed only on that face. Compound values
   that actually mention KEY are restricted through wall_on; simple
   dimension bindings stay on the fast env_face path. */
static const Value *sys_branch_at(Machine *m, const Value *br, const Value *key, const Value *r) {
  const Value *v;
  if (br == NULL || r == NULL)
    return NULL;
  if ((br->kind == VAL_PLAM || br->kind == VAL_LAM) && br->tag != CLOS_CORE) {
    const Value *eff = (key != NULL && br->face != NULL) ? face_meet(m, key, br->face) :
                       (key != NULL ? key : br->face);
    if (key != NULL && br->face != NULL && eff == NULL)
      return NULL;
    v = kan_apply_on(m, br, eff, r);
    return key != NULL ? glue_restrict_deep(m, v, key) : v;
  }
  if (key != NULL && key->conj_count == 1u && key->conj[0].count > 0 &&
      (br->kind == VAL_PLAM || br->kind == VAL_LAM) && br->tag == CLOS_CORE && br->body != NULL) {
    const Env *e;
    int touches_simple = 0, touches_compound = 0;
    unsigned budget = 256u;
    for (e = br->env; e != NULL && !touches_compound; e = e->next) {
      const Value *ev = e->value;
      if (ev == NULL)
        continue;
      if ((ev->kind == VAL_IVAL || ev->kind == VAL_FACE || ev->kind == VAL_DVAL) && ev->glue == NULL) {
        if (ev->kind == VAL_DVAL ?
            (ival_touches_clause(ev->args[0], &key->conj[0]) || ival_touches_clause(ev->args[1], &key->conj[0])) :
            ival_touches_clause(ev, &key->conj[0]))
          touches_simple = 1;
      } else if (val_touches_clause(ev, &key->conj[0], &budget)) {
        touches_compound = 1;
      }
    }
    if (touches_compound) {
      uint32_t saved_lvl, wall_lvl;
      if (!enter_synth_level(m, &saved_lvl, &wall_lvl))
        return NULL;
      br = wall_on(m, wall_lvl, br, &key->conj[0]);
      m->synth_level = saved_lvl;
      if (br == NULL)
        return NULL;
    } else if (touches_simple) {
      const Env *fenv = NULL;
      if (!env_face(m, br->env, &key->conj[0], &fenv))
        return NULL;
      v = eval_core(m, env_push(m, fenv, r), br->body);
      return glue_restrict_deep(m, v, key);
    }
  }
  v = line_at(m, br, r);
  return key != NULL ? glue_restrict_deep(m, v, key) : v;
}

const Value *val_sys_branch_at(Machine *m, const Value *br, const Value *key, const Value *r) {
  return sys_branch_at(m, br, key, r);
}

/* Retain only the clauses that hold along the entire line. */
static const Value *ival_forall(Machine *m, const Value *phi, uint32_t level) {
  IConj *cs;
  uint32_t i;
  uint32_t j;
  uint32_t k = 0;
  int has;
  if (phi == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)phi->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < phi->conj_count; i++) {
    has = 0;
    for (j = 0; j < phi->conj[i].count; j++)
      has = has || phi->conj[i].lits[j] / 6u == level;
    if (!has)
      cs[k++] = phi->conj[i];
  }
  return face_norm(m, ival_make(m, cs, k));
}

/* Checked library definitions used by Kan operations. */
static const Value *domain_def(Machine *m, const char *name) {
  uint32_t i;
  for (i = 0; i < m->def_count; i++)
    if (m->defs[i].name != NULL && strcmp(m->defs[i].name, name) == 0)
      return def_value(m, i);
  return internal(m, "a Kan rule that needs a domain library def that is not there");
}

/* fiber T A f y of the domain library. */
static const Value *fiber_type(Machine *m, const Value *t, const Value *a, const Value *f, const Value *y) {
  return apply_value(m, apply_value(m, apply_value(m, apply_value(m, domain_def(m, "fiber"), t), a), f), y);
}

#include "front/kan.inc"

static const Value *reduce_proj(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Value *x = a[0];
  const Value *out;
  uint32_t at;
  if (blocked(m, x, OP_PROJ, inst, field, a, n, &out))
    return out;
  /* A formal hcomp has no fields: the projection is stuck. */
  if (val_is(x, OP_HCOMP))
    return val_op(m, VAL_STUCK, OP_PROJ, inst, field, a, n);
  if (!val_is(x, OP_CTOR) || x->inst != inst || inst >= m->ctor_count || m->ctors[inst].family >= m->family_count)
    return internal(m, "a projection of a value of the wrong family");
  at = m->families[m->ctors[inst].family].param_count + field;
  return at < x->argc ? x->args[at] : internal(m, "a projection of a missing field");
}

static int arity_ok(Machine *m, Op op, uint32_t inst, uint32_t n) {
  if ((size_t)op >= sizeof OP_ARITY / sizeof OP_ARITY[0])
    return 0;
  if (OP_ARITY[op] != VARIES)
    return OP_ARITY[op] == n;
  if (op == OP_SYSTEM)
    return n % 2u == 0;
  if (op == OP_FIN_CASE)
    return n >= 1u;
  if (op == OP_ELIM)
    return n >= 2u && n - 2u == inst;
  if (op == OP_CTOR)
    return cell_arity(m, op, inst, n);
  if (inst >= m->family_count)
    return 0;
  if (op == OP_FAMILY)
    return quotient_arity(m, op, inst, n);
  return op == OP_FOLD_FAMILY && n >= 2u && n - 2u == m->families[inst].ctor_count;
}

static const Value *directed_op(Machine *m, Op op, uint32_t inst, const Value *const *a) {
  const Value *x, *y;
  if (op == OP_DPAIR)
    return direction(m, a[0], a[1]);
  if (op == OP_DCONST) {
    x = val_iend(m, (inst & 2u) != 0u);
    return direction(m, x, val_iend(m, inst & 1u));
  }
  if (a[0]->kind != VAL_DVAL)
    return internal(m, "a directed operation without a directed argument");
  x = a[0]->args[0];
  y = a[0]->args[1];
  if (op == OP_COORD)
    return inst < 2u ? a[0]->args[inst] : internal(m, "a missing coordinate");
  if (op == OP_DREV)
    return direction(m, y, x);
  if (op == OP_DIR_END) {
    const Value *first = end_face(m, x, (inst & 2u) != 0u);
    return face_meet(m, first, end_face(m, y, inst & 1u));
  }
  if (a[1]->kind != VAL_DVAL)
    return internal(m, "a mixed directed operation");
  if (op == OP_DMEET) {
    const Value *p = ival_meet(m, x, a[1]->args[0]);
    return direction(m, p, ival_join(m, y, a[1]->args[1]));
  }
  x = ival_join(m, x, a[1]->args[0]);
  return direction(m, x, ival_meet(m, y, a[1]->args[1]));
}

static const Value *reduce_op(Machine *m, Op op, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  if (!arity_ok(m, op, inst, n))
    return internal(m, "an operation with the wrong number of arguments");
  switch (op) {
  case OP_REALIZE:
    return realize(m, a[0], a[1]);
  case OP_SIGMA:
    return refuse_quotient(m, "Sigma needs a dependent observation");
  case OP_WORD:
    return refuse_quotient(m, "a word cell needs its exact label");
  case OP_NAT:
  case OP_FIN:
  case OP_FLAG:
  case OP_UNIT:
  case OP_PROD:
  case OP_SUM:
  case OP_OPTION:
  case OP_LIST:
  case OP_INTERVAL:
  case OP_FAMILY:
  case OP_UNIT_VAL:
  case OP_FLAG_YES:
  case OP_FLAG_NO:
  case OP_PAIR:
  case OP_INL:
  case OP_INR:
  case OP_NONE:
  case OP_SOME:
  case OP_NIL:
  case OP_CONS:
  case OP_PACK:
  case OP_NONZERO:
  case OP_ADD_FITS:
  case OP_MUL_FITS:
  case OP_FITS:
  case OP_DIRECTED:
  case OP_FACE:
    return val_op(m, VAL_OP, op, inst, field, a, n);
  case OP_CTOR:
    return reduce_ctor(m, inst, field, a, n);
  case OP_SYSTEM:
    return system_value(m, a, n);
  case OP_COORD:
  case OP_DCONST:
  case OP_DPAIR:
  case OP_DREV:
  case OP_DMEET:
  case OP_DJOIN:
  case OP_DIR_END:
    return directed_op(m, op, inst, a);
  case OP_IS_END:
    return end_face(m, a[0], inst != 0);
  case OP_FACE_MEET:
    return face_meet(m, a[0], a[1]);
  case OP_FACE_JOIN:
    return face_join(m, a[0], a[1]);
  case OP_FIRST:
    return reduce_part(m, op, a, n, OP_PAIR, 0);
  case OP_SECOND:
    return reduce_part(m, op, a, n, OP_PAIR, 1);
  case OP_WITNESS:
    return reduce_part(m, op, a, n, OP_PACK, 0);
  case OP_PAYLOAD:
    return reduce_part(m, op, a, n, OP_PACK, 1);
  case OP_EITHER:
    return reduce_either(m, a, n);
  case OP_OPTION_ELIM:
    return reduce_option(m, a, n);
  case OP_ELIM:
    return reduce_elim(m, inst, field, a, n);
  case OP_PURE:
    return reduce_pure(m, inst, a[0]);
  case OP_MAP:
    return reduce_map(m, inst, a, n);
  case OP_BIND:
    return reduce_bind(m, inst, a, n);
  case OP_FOLD_NAT:
    return reduce_fold_nat(m, a, n);
  case OP_FOLD_LIST:
    return reduce_fold_list(m, a);
  case OP_FOLD_FAMILY:
    return fold_family(m, inst, a, n - 2u, a[n - 1u]);
  case OP_UNFOLD:
    return reduce_unfold(m, a, n);
  case OP_FILTER:
    return reduce_filter(m, inst, a, n);
  case OP_NAT_ADD:
  case OP_NAT_MUL:
    return nat_arith(m, op, a, n);
  case OP_ADD_FITS_OF:
  case OP_MUL_FITS_OF:
    return fits_of(m, op, a, n);
  case OP_NAT_SUB:
    return nat_sub(m, a, n);
  case OP_FIN_ADD:
    return fin_add(m, a, n);
  case OP_FIN_NEG:
    return fin_neg(m, a, n);
  case OP_FIN_CASE:
    return fin_case(m, a, n);
  case OP_NAT_EQ:
  case OP_NAT_LE:
    return nat_test(m, op, a, n);
  case OP_NAT_DIV:
  case OP_NAT_MOD:
    return nat_divmod(m, op, a, n);
  case OP_NONZERO_OF:
    return nonzero_of(m, a, n);
  case OP_NONZERO_VALUE:
    return nonzero_value(m, a, n);
  case OP_FIN_VALUE:
    if (a[0]->kind != VAL_NAT || a[1]->kind != VAL_NAT)
      return val_op(m, VAL_STUCK, op, 0, 0, a, n);
    return a[1]->nat < a[0]->nat ? a[1] : internal(m, "a Fin projection out of range");
  case OP_FLAG_IF:
    return reduce_flag_if(m, a, n);
  case OP_PROJ:
    return reduce_proj(m, inst, field, a, n);
  case OP_TRANSP:
    return val_transp(m, a[0], a[1], a[2]);
  case OP_COE:
    return coe(m, a[0], a[1], a[2], a[3]);
  case OP_HFILL:
    return fill(m, a[0], a[1], a[2], a[3], a[4], a[5]);
  case OP_COMP:
    return comp(m, a[0], a[1], a[2], a[3], val_iend(m, 0), val_iend(m, 1));
  case OP_HCOMP:
    return hcomp(m, a[0], a[1], a[2], a[3]);
  case OP_GLUE:
    return reduce_glue(m, a, n);
  case OP_GLUE_ELEM:
    return reduce_glue_elem(m, a, n);
  case OP_UNGLUE:
    return reduce_unglue(m, a, n);
  }
  return internal(m, "an unknown operation");
}

static const Value *eval_op(Machine *m, const Env *env, const Core *c) {
  const Value **args;
  int data = c->kind == CORE_CELL || c->kind == CORE_QUOT || c->op == OP_REALIZE;
  uint32_t i;
  if (c->op == OP_REALIZE && (c->argc != 2u || c->inst || c->field))
    return refuse_quotient(m, "realization requires one type and one cell");
  if (c->argc != 0u && c->args == NULL)
    return data ? refuse_quotient(m, "missing observation vector") :
                  internal(m, "a missing operation argument vector");
  if ((uint64_t)c->argc + 1u > SIZE_MAX / sizeof *args)
    return oom(m);
  args = arena_alloc(m->arena, ((size_t)c->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (i = 0; i < c->argc; i++) {
    if (c->args[i] == NULL)
      return data ? refuse_quotient(m, "missing observation") :
                    internal(m, "a missing operation argument");
    args[i] = eval_core(m, env, c->args[i]);
    if (args[i] == NULL)
      return NULL;
    /* A finAll case at a literal: eval only the body of that literal. */
    if (i == 0 && c->op == OP_FIN_CASE && args[0]->kind == VAL_NAT)
      return args[0]->nat < c->argc - 1u ? eval_core(m, env, c->args[args[0]->nat + 1u]) : internal(m, "a Fin case on a value out of range");
  }
  return reduce_op(m, c->op, c->inst, c->field, args, c->argc);
}

static const Value *eval_pathp(Machine *m, const Env *env, const Core *c) {
  const Value **ends = arena_alloc(m->arena, 2u * sizeof *ends);
  Value *v;
  if (ends == NULL)
    return oom(m);
  ends[0] = eval_core(m, env, c->args[0]);
  ends[1] = eval_core(m, env, c->args[1]);
  v = (Value *)val_closure(m, VAL_PLAM, c->name, NULL, env, c->b);
  if (ends[0] == NULL || ends[1] == NULL || v == NULL)
    return NULL;
  v->kind = VAL_PATHP;
  v->args = ends;
  v->argc = 2;
  return v;
}

static const Value *eval_inner(Machine *m, const Env *env, const Core *c) {
  switch (c->kind) {
  case CORE_VAR:
    return env_lookup(m, env, c->index);
  case CORE_GLOBAL:
    return def_value(m, c->index);
  case CORE_CELL:
    if (operation_kind(c->op) != CORE_CELL || c->field || !cell_arity(m, c->op, c->inst, c->argc) ||
        (c->argc && c->args == NULL) || c->a != NULL || c->b != NULL)
      return refuse_quotient(m, "invalid cell label or arity");
    return c->op == OP_WORD ? val_nat(m, c->nat) : eval_op(m, env, c);
  case CORE_UNIV:
    return val_univ(m, c->nat);
  case CORE_LAM:
    if (c->a != NULL && c->a->kind == CORE_OP &&
        (c->a->op == OP_INTERVAL || c->a->op == OP_DIRECTED)) {
      const Value *sort = eval_core(m, env, c->a);
      if (sort == NULL)
        return NULL;
      return c->group > 1u ? val_closure_group(m, VAL_LAM, c->names, c->group, sort, env, c->b)
                           : val_closure(m, VAL_LAM, c->name, sort, env, c->b);
    }
    return c->group > 1u ? val_closure_group(m, VAL_LAM, c->names, c->group, NULL, env, c->b)
                         : val_closure(m, VAL_LAM, c->name, NULL, env, c->b);
  case CORE_PI:
    return c->group > 1u ? val_closure_group(m, VAL_PI, c->names, c->group, eval_core(m, env, c->a), env, c->b)
                         : val_closure(m, VAL_PI, c->name, eval_core(m, env, c->a), env, c->b);
  case CORE_APP:
    return apply_value(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  case CORE_QUOT:
    if (core_sigma(c)) {
      const Value *dom;
      if (c->a == NULL || c->b == NULL || c->argc || c->inst || c->field ||
          (c->group > 1u && c->names == NULL))
        return refuse_quotient(m, "invalid dependent observation");
      dom = eval_core(m, env, c->a);
      return c->group > 1u ? val_closure_group(m, VAL_SIGMA, c->names, c->group, dom, env, c->b)
                           : val_closure(m, VAL_SIGMA, c->name, dom, env, c->b);
    }
    if (!quotient_arity(m, c->op, c->inst, c->argc) || c->field != 0u ||
        c->a != NULL || c->b != NULL || (c->argc && c->args == NULL))
      return refuse_quotient(m, "missing or malformed data presentation");
    return eval_op(m, env, c);
  case CORE_OP:
    if (operation_kind(c->op) != CORE_OP)
      return refuse_quotient(m, "raw data operation");
    return eval_op(m, env, c);
  case CORE_PLAM:
    return val_closure(m, VAL_PLAM, c->name, NULL, env, c->b);
  case CORE_PATHP:
    return eval_pathp(m, env, c);
  case CORE_PAPP:
    return path_apply(m, eval_core(m, env, c->a), eval_core(m, env, c->b),
                      c->argc == 2u ? eval_core(m, env, c->args[0]) : NULL,
                      c->argc == 2u ? eval_core(m, env, c->args[1]) : NULL);
  case CORE_IZERO:
    return val_iend(m, 0);
  case CORE_IONE:
    return val_iend(m, 1);
  case CORE_IMEET:
    return ival_meet(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  case CORE_IJOIN:
    return ival_join(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  }
  return internal(m, "an unknown core term");
}

const Value *eval_core(Machine *m, const Env *env, const Core *c) {
  const Value *v;
  if (c == NULL || !spend(m, 1) || !enter(m))
    return NULL;
  v = eval_inner(m, env, c);
  m->depth--;
  return v;
}

/* Eta: a function is equal to G when the two agree on a fresh variable. */
/* A shared abstraction applied to equal environments is equal by
   congruence. Avoid expanding its entire proof at a fresh variable.
   A different body, or an unused differing binding, still gets eta. */
static int shared_body(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Env *x = a->env;
  const Env *y = b->env;
  if (a->kind != b->kind || a->tag != b->tag)
    return 0;
  if (a->tag != CLOS_CORE) {
    uint32_t j;
    if (a->field != b->field || a->argc != b->argc)
      return 0;
    if (a->face != b->face && !(a->face != NULL && b->face != NULL && ival_equal(a->face, b->face)))
      return 0;
    for (j = 0; j < a->argc; j++)
      if (!conv_values(m, level, a->args[j], b->args[j]))
        return 0;
    return 1;
  }
  if (a->body == NULL || a->body != b->body)
    return 0;
  {
    uint32_t rem_a = a->group > 1u ? a->group - a->group_pos : 1u;
    uint32_t rem_b = b->group > 1u ? b->group - b->group_pos : 1u;
    if (rem_a != rem_b)
      return 0;
  }
  while (x != y) {
    if (x == NULL || y == NULL || !spend(m, 1))
      return 0;
    if (x->value != y->value && !conv_values(m, level, x->value, y->value))
      return 0;
    x = x->next;
    y = y->next;
  }
  return 1;
}

static int conv_fun(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *x = val_fresh(m, level, a->kind == VAL_LAM ? a->dom : b->dom);
  return conv_values(m, level + 1u, apply_value(m, a, x), apply_value(m, b, x));
}

static int conv_binder(Machine *m, uint32_t level, const Value *a, const Value *b) {
  uint32_t rem_a = a->group > 1u ? a->group - a->group_pos : 1u;
  uint32_t rem_b = b->group > 1u ? b->group - b->group_pos : 1u;
  if (!conv_values(m, level, a->dom, b->dom))
    return 0;
  if (rem_a > 1u && rem_b > 1u) {
    uint32_t step = rem_a < rem_b ? rem_a : rem_b;
    uint32_t j;
    const Value *ca = a;
    const Value *cb = b;
    for (j = 0; j < step; j++) {
      const Value *x = val_fresh(m, level + j, a->dom);
      ca = closure_apply(m, ca, x);
      cb = closure_apply(m, cb, x);
      if (ca == NULL || cb == NULL)
        return 0;
    }
    return conv_values(m, level + step, ca, cb);
  }
  {
    const Value *x = val_fresh(m, level, a->dom);
    return conv_values(m, level + 1u, closure_apply(m, a, x), closure_apply(m, b, x));
  }
}

/* Path eta (R11): a path is equal to Q when the two agree at a fresh
   interval variable. A neutral Q there is a VAL_PAPP with no ends. */
static int conv_path(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *i = val_ivar(m, level);
  const Value *at_a = a->kind == VAL_PLAM ? closure_apply(m, a, i) : path_apply(m, a, i, NULL, NULL);
  const Value *at_b = b->kind == VAL_PLAM ? closure_apply(m, b, i) : path_apply(m, b, i, NULL, NULL);
  return conv_values(m, level + 1u, at_a, at_b);
}

/* Two path types: compare the lines before the endpoints so mismatched
   endpoint values are never forced into incompatible eta rules. */
static int conv_pathp(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *i = val_ivar(m, level);
  return conv_values(m, level + 1u, closure_apply(m, a, i), closure_apply(m, b, i))
      && conv_values(m, level, a->args[0], b->args[0])
      && conv_values(m, level, a->args[1], b->args[1]);
}

static int same_head(const Value *a, const Value *b) {
  return a->op == b->op && a->inst == b->inst && a->field == b->field && a->argc == b->argc;
}

/* Product and Sigma eta compare a pair with the projections of a neutral. */
static int conv_pair(Machine *m, uint32_t level, const Value *pair, const Value *neutral) {
  Op first = pair->op == OP_PAIR ? OP_FIRST : OP_WITNESS;
  Op second = pair->op == OP_PAIR ? OP_SECOND : OP_PAYLOAD;
  return conv_values(m, level, pair->args[0], make(m, VAL_STUCK, first, 0, 1, neutral, NULL, NULL))
      && conv_values(m, level, pair->args[1], make(m, VAL_STUCK, second, 0, 1, neutral, NULL, NULL));
}

static int wall_var(Machine *m, Core *c, uint32_t level, const Value *v) {
  WallEnv *ctx = m->wall_env;
  Env *item;
  if (v == NULL || level < ctx->level || ctx->count >= UINT32_MAX - (level - ctx->level))
    return 0;
  item = arena_alloc(m->arena, sizeof *item);
  if (item == NULL) {
    oom(m);
    return 0;
  }
  item->value = v;
  item->next = NULL;
  *ctx->tail = item;
  ctx->tail = &item->next;
  c->index = level - ctx->level + ctx->count++;
  return 1;
}

static const Value *wall_on(Machine *m, uint32_t level, const Value *wall, const IConj *clause) {
  WallEnv ctx;
  WallEnv *saved = m->wall_env;
  int saved_expand = m->quote_expand;
  int saved_probe = m->has_probe;
  const Env *env;
  const Core *c;
  ctx.level = level;
  ctx.count = 0;
  ctx.head = NULL;
  ctx.tail = &ctx.head;
  m->wall_env = &ctx;
  m->quote_expand = 0;
  m->has_probe = 0;
  c = quote_value(m, level, wall);
  m->wall_env = saved;
  m->quote_expand = saved_expand;
  m->has_probe = saved_probe;
  if (c == NULL || !env_face(m, ctx.head, clause, &env))
    return NULL;
  return eval_core(m, env, c);
}

/* Equal branches can cover a face in a different order or subdivision.
   Compare only on intersections. Quotation before the face action also
   specializes a captured neutral path application at its new endpoints. */
static int conv_system(Machine *m, uint32_t level, const Value *a, const Value *b) {
  uint32_t i, j, k;
  for (i = 0; i + 1u < a->argc; i += 2u) {
    const Value *cover = val_iend(m, 0);
    const Value *x = a->args[i + 1u];
    for (j = 0; j + 1u < b->argc; j += 2u) {
      const Value *y = b->args[j + 1u];
      const Value *joint = face_meet(m, a->args[i], b->args[j]);
      if (joint == NULL)
        return 0;
      if (joint->conj_count == 0)
        continue;
      if (x != y && !shared_body(m, level, x, y)) {
        for (k = 0; k < joint->conj_count; k++) {
          const Value *left = wall_on(m, level, x, &joint->conj[k]);
          const Value *right = wall_on(m, level, y, &joint->conj[k]);
          if (!conv_values(m, level, left, right))
            return 0;
        }
      }
      cover = face_join(m, cover, joint);
    }
    if (!face_implies(m, a->args[i], cover))
      return 0;
  }
  return 1;
}

static const Value *find_unglue_for(const Value *v, const Value *phi, unsigned depth) {
  uint32_t i;
  if (v == NULL || depth >= 16u)
    return NULL;
  if (v->kind == VAL_STUCK && v->op == OP_UNGLUE && v->argc == 4u && ival_equal(v->args[1], phi))
    return v;
  if (v->kind == VAL_APP || v->kind == VAL_PAPP) {
    const Value *found = find_unglue_for(v->dom, phi, depth + 1u);
    return found != NULL ? found : find_unglue_for(v->arg, phi, depth + 1u);
  }
  if (v->kind == VAL_OP || v->kind == VAL_QUOT || v->kind == VAL_STUCK ||
      ((v->kind == VAL_LAM || v->kind == VAL_PLAM) && v->tag != CLOS_CORE)) {
    for (i = 0; i < v->argc; i++) {
      const Value *found = find_unglue_for(v->args[i], phi, depth + 1u);
      if (found != NULL)
        return found;
    }
  }
  return NULL;
}

/* Glue eta: a canonical glue element agrees with a neutral iff its base
   matches unglue(neutral) and every covering branch agrees with neutral
   restricted to that branch face. */
static int conv_glue_elem(Machine *m, uint32_t level, const Value *elem, const Value *neutral) {
  const Value *phi = elem->args[0];
  const Value *sys = elem->args[1];
  const Value *base = elem->args[2];
  const Value *u = find_unglue_for(base, phi, 0);
  const Value *ua[4];
  const Value *un;
  const Value *cover = val_iend(m, 0);
  uint32_t k, c;
  if (u == NULL || cover == NULL)
    return 0;
  ua[0] = u->args[0];
  ua[1] = u->args[1];
  ua[2] = u->args[2];
  ua[3] = neutral;
  un = reduce_unglue(m, ua, 4);
  if (!conv_values(m, level, base, un))
    return 0;
  for (k = 0; k + 1u < sys->argc; k += 2u) {
    const Value *key = sys->args[k];
    const Value *br = sys_branch_at(m, sys->args[k + 1u], key, val_iend(m, 1));
    if (br == NULL)
      return 0;
    for (c = 0; c < key->conj_count; c++) {
      const Value *left = wall_on(m, level, br, &key->conj[c]);
      const Value *right = wall_on(m, level, neutral, &key->conj[c]);
      if (!conv_values(m, level, left, right))
        return 0;
    }
    cover = face_join(m, cover, key);
    if (cover == NULL)
      return 0;
  }
  return face_implies(m, phi, cover);
}

/* The last argument of an operation is compared in the loop, so a long
   list does not nest. */
static int conv_loop(Machine *m, uint32_t level, const Value *a, const Value *b) {
  uint32_t i;
  while (a != NULL && b != NULL && spend(m, 1)) {
    if (a == b)
      return 1;
    if ((a->kind == VAL_LAM || a->kind == VAL_PLAM) && shared_body(m, level, a, b))
      return 1;
    if (a->kind == VAL_LAM || b->kind == VAL_LAM) {
      if (a->kind == VAL_LAM && b->kind == VAL_LAM) {
        if (val_is(a->dom, OP_INTERVAL) != val_is(b->dom, OP_INTERVAL) ||
            val_is(a->dom, OP_DIRECTED) != val_is(b->dom, OP_DIRECTED))
          return 0;
        return conv_fun(m, level, a, b);
      }
      if ((a->kind == VAL_LAM && scrut_of(b) == SCRUT_NEUTRAL) ||
          (b->kind == VAL_LAM && scrut_of(a) == SCRUT_NEUTRAL))
        return conv_fun(m, level, a, b);
      return 0;
    }
    if (a->kind == VAL_PLAM || b->kind == VAL_PLAM) {
      if ((a->kind == VAL_PLAM && b->kind == VAL_PLAM) ||
          (a->kind == VAL_PLAM && scrut_of(b) == SCRUT_NEUTRAL) ||
          (b->kind == VAL_PLAM && scrut_of(a) == SCRUT_NEUTRAL))
        return conv_path(m, level, a, b);
      return 0;
    }
    if ((val_is(a, OP_PAIR) || val_is(a, OP_PACK)) && scrut_of(b) == SCRUT_NEUTRAL)
      return conv_pair(m, level, a, b);
    if ((val_is(b, OP_PAIR) || val_is(b, OP_PACK)) && scrut_of(a) == SCRUT_NEUTRAL)
      return conv_pair(m, level, b, a);
    if (val_is(a, OP_GLUE_ELEM) && a->argc == 3u && scrut_of(b) == SCRUT_NEUTRAL)
      return conv_glue_elem(m, level, a, b);
    if (val_is(b, OP_GLUE_ELEM) && b->argc == 3u && scrut_of(a) == SCRUT_NEUTRAL)
      return conv_glue_elem(m, level, b, a);
    if (a->kind != b->kind)
      return 0;
    switch (a->kind) {
    case VAL_NAT:
    case VAL_UNIV:
    case VAL_VAR:
      return a->nat == b->nat;
    case VAL_DVAL:
      return ival_equal(a->args[0], b->args[0]) && ival_equal(a->args[1], b->args[1]);
    case VAL_FACE:
      return ival_equal(a, b);
    case VAL_LAM:
    case VAL_PLAM:
      return 0;
    case VAL_PI:
    case VAL_SIGMA:
      return conv_binder(m, level, a, b);
    case VAL_PATHP:
      return conv_pathp(m, level, a, b);
    case VAL_IVAL:
      return ival_equal(a, b);
    case VAL_PAPP:
    case VAL_APP:
      if (!conv_values(m, level, a->dom, b->dom))
        return 0;
      a = a->arg;
      b = b->arg;
      break;
    case VAL_QUOT:
    case VAL_OP:
    case VAL_STUCK:
      if (val_is(a, OP_SYSTEM) && val_is(b, OP_SYSTEM))
        return conv_system(m, level, a, b) && conv_system(m, level, b, a);
      if (!same_head(a, b))
        return 0;
      if (a->argc == 0)
        return 1;
      for (i = 0; i + 1u < a->argc; i++)
        if (!conv_values(m, level, a->args[i], b->args[i]))
          return 0;
      a = a->args[a->argc - 1u];
      b = b->args[b->argc - 1u];
      break;
    }
  }
  return 0;
}

/* Successful comparisons of immutable values can be shared within
   this arena. A slot collision is a miss. No cyclic hypothesis or
   unfinished comparison is inserted. */
#define CONV_SLOTS 8192u
typedef struct ConvEntry {
  const Value *left;
  const Value *right;
  uint32_t level;
} ConvEntry;

int conv_values(Machine *m, uint32_t level, const Value *a, const Value *b) {
  ConvEntry *slot;
  uint32_t key;
  int same;
  if (a == NULL || b == NULL || m->diag->set || !spend(m, 1))
    return 0;
  if (a == b)
    return 1;
  if (m->converted == NULL) {
    m->converted = arena_alloc(m->arena, CONV_SLOTS * sizeof *m->converted);
    if (m->converted == NULL) {
      oom(m);
      return 0;
    }
  }
  /* The arena address must not change how much fuel a proof needs.
     The full identities and level below still decide a hit. */
  key = a->serial ^ (b->serial << 1u) ^ level;
  slot = &m->converted[key % CONV_SLOTS];
  if (slot->left == a && slot->right == b && slot->level == level)
    return 1;
  if (!enter(m))
    return 0;
  same = conv_loop(m, level, a, b);
  m->depth--;
  if (same && !m->diag->set) {
    slot->left = a;
    slot->right = b;
    slot->level = level;
  }
  return same;
}

static Core *new_core(Machine *m, CoreKind kind) {
  Core *c = arena_alloc(m->arena, sizeof *c);
  if (c == NULL) {
    oom(m);
    return NULL;
  }
  c->kind = kind;
  return c;
}

static const Core *core_leaf(Machine *m, CoreKind kind, uint64_t nat) {
  Core *c = new_core(m, kind);
  if (c != NULL) {
    c->nat = nat;
    if (kind == CORE_CELL)
      c->op = OP_WORD;
  }
  return c;
}

static const Core *quote_var(Machine *m, uint32_t level, const Value *v) {
  Core *c;
  if (v->nat >= level || (m->has_probe && v->nat == m->probe_lvl)) {
    internal(m, "a variable above its level");
    return NULL;
  }
  c = new_core(m, CORE_VAR);
  if (c != NULL && m->wall_env != NULL && v->nat < m->wall_env->level)
    return wall_var(m, c, level, v) ? c : NULL;
  if (c != NULL)
    c->index = level - 1u - (uint32_t)v->nat;
  return c;
}

static const Core *quote_app(Machine *m, uint32_t level, const Value *v) {
  const Core *fn = quote_value(m, level, v->dom);
  const Core *arg = quote_value(m, level, v->arg);
  Core *c;
  if (fn == NULL || arg == NULL)
    return NULL;
  c = new_core(m, CORE_APP);
  if (c == NULL)
    return NULL;
  c->a = fn;
  c->b = arg;
  return c;
}

static const Core *core_pair(Machine *m, CoreKind kind, const Core *a, const Core *b) {
  Core *c;
  if (a == NULL || b == NULL)
    return NULL;
  c = new_core(m, kind);
  if (c == NULL)
    return NULL;
  c->a = a;
  c->b = b;
  return c;
}

/* The two ends of a PATHP or a PAPP value. */
static const Core *const *quote_ends(Machine *m, uint32_t level, const Value *v) {
  const Core **ends = arena_alloc(m->arena, 2u * sizeof *ends);
  if (ends == NULL) {
    oom(m);
    return NULL;
  }
  if (v->argc != 2 || v->args[0] == NULL || v->args[1] == NULL) {
    internal(m, "a path with no ends");
    return NULL;
  }
  ends[0] = quote_value(m, level, v->args[0]);
  ends[1] = quote_value(m, level, v->args[1]);
  return ends[0] != NULL && ends[1] != NULL ? ends : NULL;
}

/* Quote a checked closure by substituting just its free variables.
   Opening every abstraction and normalizing the proof below it can
   expand one shared endpoint into an exponential tree. Keep bound
   indices and global references. Quote a captured variable at its
   destination depth, so no source name can be captured. */
static const Core *shift_core(Machine *m, const Core *c, uint32_t cutoff, uint32_t delta);

static const Core *shift_body(Machine *m, const Core *c, uint32_t cutoff, uint32_t delta) {
  uint32_t i, next = cutoff;
  Core *out;
  const Core **args;
  if (c->kind == CORE_VAR) {
    if (c->index < cutoff)
      return c;
    if (delta > UINT32_MAX - c->index) {
      internal(m, "a shifted variable out of range");
      return NULL;
    }
    out = new_core(m, CORE_VAR);
    if (out != NULL)
      out->index = c->index + delta;
    return out;
  }
  if (c->a == NULL && c->b == NULL && c->argc == 0)
    return c;
  if (c->kind == CORE_LAM || c->kind == CORE_PI || core_sigma(c))
    next += c->group > 1u ? c->group : 1u;
  else if (c->kind == CORE_PLAM || c->kind == CORE_PATHP)
    next++;
  out = new_core(m, c->kind);
  if (out == NULL)
    return NULL;
  *out = *c;
  if (c->a != NULL) {
    out->a = shift_core(m, c->a, cutoff, delta);
    if (out->a == NULL)
      return NULL;
  }
  if (c->b != NULL) {
    out->b = shift_core(m, c->b, next, delta);
    if (out->b == NULL)
      return NULL;
  }
  if (c->argc == 0)
    return out;
  args = arena_alloc(m->arena, (size_t)c->argc * sizeof *args);
  if (args == NULL) {
    oom(m);
    return NULL;
  }
  for (i = 0; i < c->argc; i++) {
    args[i] = shift_core(m, c->args[i], cutoff, delta);
    if (args[i] == NULL)
      return NULL;
  }
  out->args = args;
  return out;
}

static const Core *shift_core(Machine *m, const Core *c, uint32_t cutoff, uint32_t delta) {
  const Core *out;
  if (c == NULL || delta == 0)
    return c;
  if (!spend(m, 1) || !enter(m))
    return NULL;
  out = shift_body(m, c, cutoff, delta);
  m->depth--;
  return out;
}

const Core *core_shift(Machine *m, const Core *c, uint32_t cutoff, uint32_t delta) {
  return shift_core(m, c, cutoff, delta);
}

static const Core *close_core(Machine *m, uint32_t level, const Env *env, uint32_t bound, const Core *c);

static const Core *close_body(Machine *m, uint32_t level, const Env *env, uint32_t bound, const Core *c) {
  uint32_t i, next = bound;
  Core *out;
  const Core **args;
  if (c->kind == CORE_VAR) {
    if (c->index < bound)
      return c;
    return shift_core(m, quote_value(m, level, env_lookup(m, env, c->index - bound)), 0, bound);
  }
  if (c->a == NULL && c->b == NULL && c->argc == 0)
    return c;
  if (c->kind == CORE_LAM || c->kind == CORE_PI || core_sigma(c))
    next += c->group > 1u ? c->group : 1u;
  else if (c->kind == CORE_PLAM || c->kind == CORE_PATHP)
    next++;
  out = new_core(m, c->kind);
  if (out == NULL)
    return NULL;
  *out = *c;
  if (c->a != NULL) {
    out->a = close_core(m, level, env, bound, c->a);
    if (out->a == NULL)
      return NULL;
  }
  if (c->b != NULL) {
    out->b = close_core(m, level, env, next, c->b);
    if (out->b == NULL)
      return NULL;
  }
  if (c->argc == 0)
    return out;
  args = arena_alloc(m->arena, (size_t)c->argc * sizeof *args);
  if (args == NULL) {
    oom(m);
    return NULL;
  }
  for (i = 0; i < c->argc; i++) {
    args[i] = close_core(m, level, env, bound, c->args[i]);
    if (args[i] == NULL)
      return NULL;
  }
  out->args = args;
  return out;
}

static const Core *close_core(Machine *m, uint32_t level, const Env *env, uint32_t bound, const Core *c) {
  const Core *out;
  if (c == NULL || !spend(m, 1) || !enter(m))
    return NULL;
  out = close_body(m, level, env, bound, c);
  m->depth--;
  return out;
}

static const Core *quote_binder(Machine *m, uint32_t level, const Value *v, CoreKind kind) {
  int has_dom = kind == CORE_PI || kind == CORE_QUOT ||
      (kind == CORE_LAM && (val_is(v->dom, OP_INTERVAL) || val_is(v->dom, OP_DIRECTED)));
  int interval = kind == CORE_PLAM || kind == CORE_PATHP;
  uint32_t rem = v->group > 1u ? v->group - v->group_pos : 1u;
  int grouped = !interval && rem > 1u && v->tag == CLOS_CORE && v->body != NULL;
  const Core *dom = has_dom ? quote_value(m, level, v->dom) : NULL;
  const Core *body;
  const Core *const *ends = kind == CORE_PATHP ? quote_ends(m, level, v) : NULL;
  Core *c;
  if (grouped) {
    if (!m->quote_expand) {
      body = close_core(m, level, v->env, rem, v->body);
    } else {
      const Value *cur = v;
      uint32_t j;
      for (j = 0; j < rem && cur != NULL; j++)
        cur = closure_apply(m, cur, val_fresh(m, level + j, v->dom));
      body = quote_value(m, level + rem, cur);
    }
  } else {
    body = !m->quote_expand && v->body != NULL && v->tag == CLOS_CORE && rem == 1u
      ? close_core(m, level, v->env, 1, v->body)
      : quote_value(m, level + 1u, closure_apply(m, v, interval ? val_ivar(m, level) : val_fresh(m, level, v->dom)));
  }
  if (body == NULL || (dom == NULL && has_dom) || (ends == NULL && kind == CORE_PATHP))
    return NULL;
  c = new_core(m, kind);
  if (c == NULL)
    return NULL;
  if (kind == CORE_QUOT)
    c->op = OP_SIGMA;
  c->name = v->name;
  if (grouped) {
    c->names = v->group_names + v->group_pos;
    c->group = rem;
  }
  c->a = dom;
  c->b = body;
  c->args = ends;
  c->argc = ends != NULL ? 2u : 0u;
  return c;
}

static const Core *quote_dim_op(Machine *m, Op op, uint32_t inst, const Core *a, const Core *b) {
  const Core **args;
  Core *c;
  int binary = op == OP_FACE_MEET || op == OP_FACE_JOIN;
  if (a == NULL || (binary && b == NULL))
    return NULL;
  args = arena_alloc(m->arena, 2u * sizeof *args);
  if (args == NULL) {
    oom(m);
    return NULL;
  }
  c = new_core(m, CORE_OP);
  if (c == NULL)
    return NULL;
  args[0] = a;
  args[1] = b;
  c->op = op;
  c->inst = inst;
  c->args = args;
  c->argc = binary ? 2u : 1u;
  return c;
}

static const Core *quote_lit(Machine *m, uint32_t level, uint32_t lit, int face) {
  Core *c;
  const Core *pos;
  uint32_t slot = (lit % 6u) / 2u;
  if (lit / 6u >= level || (m->has_probe && lit / 6u == m->probe_lvl) || (!face && (lit & 1u))) {
    diag_fail(m->diag, "DIM_SCOPE", m->def, "a dimension escaped its scope");
    return NULL;
  }
  c = new_core(m, CORE_VAR);
  if (c == NULL)
    return NULL;
  if (m->wall_env != NULL && lit / 6u < m->wall_env->level) {
    const Value *x = slot == 0 ? val_ivar(m, lit / 6u) : val_dvar(m, lit / 6u);
    if (!wall_var(m, c, level, x))
      return NULL;
  } else {
    c->index = level - 1u - lit / 6u;
  }
  pos = slot == 0 ? c : quote_dim_op(m, OP_COORD, slot - 1u, c, NULL);
  return face ? quote_dim_op(m, OP_IS_END, 1u - (lit & 1u), pos, NULL) : pos;
}

static const Core *quote_ival(Machine *m, uint32_t level, const Value *v) {
  int face = v->kind == VAL_FACE;
  const Core *out = core_leaf(m, CORE_IZERO, 0);
  uint32_t i, j;
  if (face)
    out = quote_dim_op(m, OP_IS_END, 1, out, NULL);
  for (i = 0; i < v->conj_count; i++) {
    const IConj *k = &v->conj[i];
    const Core *t = core_leaf(m, CORE_IONE, 0);
    if (face)
      t = quote_dim_op(m, OP_IS_END, 1, t, NULL);
    for (j = 0; j < k->count; j++) {
      const Core *x = quote_lit(m, level, k->lits[j], face);
      t = j == 0 ? x : face ? quote_dim_op(m, OP_FACE_MEET, 0, t, x) : core_pair(m, CORE_IMEET, t, x);
    }
    out = i == 0 ? t : face ? quote_dim_op(m, OP_FACE_JOIN, 0, out, t) : core_pair(m, CORE_IJOIN, out, t);
  }
  return out;
}

static const Core *quote_papp(Machine *m, uint32_t level, const Value *v) {
  int no_ends = m->wall_env != NULL && (v->argc != 2u || v->args[0] == NULL || v->args[1] == NULL);
  const Core *path = quote_value(m, level, v->dom);
  const Core *r = quote_value(m, level, v->arg);
  const Core *const *ends = no_ends ? NULL : quote_ends(m, level, v);
  Core *c;
  if (path == NULL || r == NULL || (ends == NULL && !no_ends))
    return NULL;
  c = new_core(m, CORE_PAPP);
  if (c == NULL)
    return NULL;
  c->a = path;
  c->b = r;
  c->args = ends;
  c->argc = ends != NULL ? 2u : 0u;
  return c;
}

static const Core *quote_op(Machine *m, uint32_t level, const Value *v) {
  const Core **args = arena_alloc(m->arena, ((size_t)v->argc + 1u) * sizeof *args);
  Core *c;
  uint32_t i;
  if (args == NULL) {
    oom(m);
    return NULL;
  }
  if (v->op == OP_SYSTEM && m->quote_expand) {
    for (i = 0; i + 1u < v->argc; i += 2u) {
      const Value *br = v->args[i + 1u];
      const Value *body_val;
      const Core *body_core;
      Core *plam;
      args[i] = quote_value(m, level, v->args[i]);
      if (args[i] == NULL)
        return NULL;
      body_val = sys_branch_at(m, br, v->args[i], val_ivar(m, level));
      body_core = quote_value(m, level + 1u, body_val);
      if (body_core == NULL)
        return NULL;
      plam = new_core(m, CORE_PLAM);
      if (plam == NULL)
        return NULL;
      plam->name = br->name;
      plam->b = body_core;
      args[i + 1u] = plam;
    }
    if (i < v->argc) {
      args[i] = quote_value(m, level, v->args[i]);
      if (args[i] == NULL)
        return NULL;
    }
  } else {
    for (i = 0; i < v->argc; i++) {
      args[i] = quote_value(m, level, v->args[i]);
      if (args[i] == NULL)
        return NULL;
    }
  }
  c = new_core(m, operation_kind(v->op));
  if (c == NULL)
    return NULL;
  c->op = v->op;
  c->inst = v->inst;
  c->field = v->field;
  c->args = args;
  c->argc = v->argc;
  return c;
}

static const Core *quote_inner(Machine *m, uint32_t level, const Value *v) {
  if (v->glue != NULL &&
      (m->quote_expand ||
       (m->wall_env != NULL && v->glue->raw != NULL && v->glue->raw->argc >= 3u &&
        (ival_is_end(v->glue->raw->args[1], 0) ||
         true_branch(m, v->glue->raw->args[2]) < v->glue->raw->args[2]->argc))))
    return quote_value(m, level, v->glue->raw);
  switch (v->kind) {
  case VAL_NAT:
    return core_leaf(m, CORE_CELL, v->nat);
  case VAL_DVAL:
    return quote_op(m, level, v);
  case VAL_FACE:
    return quote_ival(m, level, v);
  case VAL_UNIV:
    return core_leaf(m, CORE_UNIV, v->nat);
  case VAL_VAR:
    return quote_var(m, level, v);
  case VAL_APP:
    return quote_app(m, level, v);
  case VAL_LAM:
    return quote_binder(m, level, v, CORE_LAM);
  case VAL_PI:
    return quote_binder(m, level, v, CORE_PI);
  case VAL_SIGMA:
    return quote_binder(m, level, v, CORE_QUOT);
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
    return quote_op(m, level, v);
  case VAL_PLAM:
    return quote_binder(m, level, v, CORE_PLAM);
  case VAL_PATHP:
    return quote_binder(m, level, v, CORE_PATHP);
  case VAL_IVAL:
    return quote_ival(m, level, v);
  case VAL_PAPP:
    return quote_papp(m, level, v);
  }
  internal(m, "an unknown value");
  return NULL;
}

const Core *quote_value(Machine *m, uint32_t level, const Value *v) {
  const Core *c;
  if (v == NULL || !spend(m, 4) || !enter(m))
    return NULL;
  c = quote_inner(m, level, v);
  m->depth--;
  return c;
}

const char *op_name(const Machine *m, Op op, uint32_t inst, uint32_t field) {
  if (op == OP_FAMILY)
    return inst < m->family_count ? m->families[inst].name : "?";
  if (op == OP_CTOR)
    return inst < m->ctor_count ? m->ctors[inst].name : "?";
  if (op == OP_PROJ)
    return inst < m->ctor_count && field < m->ctors[inst].field_count ? m->ctors[inst].fields[field].name : "?";
  return (size_t)op < sizeof OP_NAMES / sizeof OP_NAMES[0] ? OP_NAMES[op] : "?";
}

/* The printer keeps len + 4 <= cap, so "..." always fits. */
typedef struct {
  Machine *m;
  char *buf;
  size_t cap;
  size_t len;
  int full;
  const char *const *names;
  uint32_t name_count;
  const char *extra[PRINT_NAMES_MAX];
  uint32_t extra_count;
  unsigned depth;
} Printer;

static void put(Printer *p, const char *s) {
  size_t n = strlen(s);
  if (p->full)
    return;
  if (p->len + n + 4u <= p->cap) {
    memcpy(p->buf + p->len, s, n + 1u);
    p->len += n;
    return;
  }
  memcpy(p->buf + p->len, "...", 4u);
  p->len += 3u;
  p->full = 1;
}

static void print_op_name(Printer *p, const Value *v) {
  const char *name = op_name(p->m, v->op, v->inst, v->field);
  /* Generated cofamily names have no spelling in the surface lexer. */
  if (strchr(name, '.') != NULL || strcmp(name, "?") == 0) {
    put(p, "?");
    p->full = 1;
    return;
  }
  put(p, name);
}

static const char *var_name(const Printer *p, uint64_t level) {
  if (level < p->name_count && p->names[level] != NULL)
    return p->names[level];
  if (level >= p->name_count && level - p->name_count < p->extra_count && level - p->name_count < PRINT_NAMES_MAX)
    return p->extra[level - p->name_count];
  return "_";
}

static void print_value(Printer *p, const Value *v, int atom);

static int is_glue(const Value *v) {
  return v != NULL && (v->kind == VAL_OP || v->kind == VAL_STUCK) && (v->op == OP_GLUE || v->op == OP_GLUE_ELEM || v->op == OP_UNGLUE);
}

static int is_chain(const Value *v) {
  return v != NULL && (v->kind == VAL_OP || v->kind == VAL_QUOT || v->kind == VAL_STUCK) &&
         v->argc > 0 && v->op != OP_SYSTEM && v->op != OP_FIN_CASE && !is_glue(v);
}

static int print_name_taken(const Printer *p, const char *name) {
  if (strcmp(name, "PathP") == 0 || strcmp(name, "i0") == 0 || strcmp(name, "i1") == 0 ||
      strcmp(name, "is0") == 0 || strcmp(name, "is1") == 0 || strcmp(name, "dir0") == 0 ||
      strcmp(name, "dir1") == 0 || strcmp(name, "d0") == 0 || strcmp(name, "d1") == 0 ||
      strcmp(name, "both") == 0 || strcmp(name, "neither") == 0 || strcmp(name, "reverse") == 0)
    return 1; /* printed path types and dimension/face builtins outside OP_NAMES */
  for (uint32_t i = 0; i < p->name_count; i++)
    if (p->names[i] != NULL && strcmp(p->names[i], name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->extra_count && i < PRINT_NAMES_MAX; i++)
    if (strcmp(p->extra[i], name) == 0)
      return 1;
  for (size_t i = 0; i < sizeof OP_NAMES / sizeof OP_NAMES[0]; i++)
    if (strcmp(OP_NAMES[i], name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->m->family_count; i++)
    if (strcmp(p->m->families[i].name, name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->m->ctor_count; i++) {
    const CtorInfo *ctor = &p->m->ctors[i];
    if (ctor->name != NULL && strcmp(ctor->name, name) == 0)
      return 1;
    for (uint32_t j = 0; j < ctor->field_count; j++)
      if (strcmp(ctor->fields[j].name, name) == 0)
        return 1;
  }
  return 0;
}

static void print_binder(Printer *p, const Value *v) {
  uint32_t level = p->name_count + p->extra_count;
  const char *name = v->name != NULL ? v->name : "x";
  char fresh[32];
  uint32_t suffix = 0;
  /* These generated closures can depend on hidden position types. */
  if (name[0] == '.') {
    put(p, "?");
    p->full = 1;
    return;
  }
  while (print_name_taken(p, name) || name[0] == '%') {
    snprintf(fresh, sizeof fresh, "x%u", ++suffix);
    name = fresh;
  }
  int interval = v->kind == VAL_PLAM || v->kind == VAL_PATHP;
  const Value *body = closure_apply(p->m, v, interval ? val_ivar(p->m, level) : val_fresh(p->m, level, v->dom));
  int binder_dom = v->dom != NULL && (v->dom->kind == VAL_PI || v->dom->kind == VAL_SIGMA || v->dom->kind == VAL_LAM || v->dom->kind == VAL_UNIV);
  switch (v->kind) {
  case VAL_LAM:
  case VAL_PLAM:
    put(p, "fun ");
    put(p, name);
    put(p, " => ");
    break;
  case VAL_PATHP:
    put(p, "PathP (fun ");
    put(p, name);
    put(p, " => ");
    break;
  case VAL_PI:
    if (v->name == NULL) {
      print_value(p, v->dom, binder_dom);
      put(p, " -> ");
      break;
    }
    put(p, "(");
    put(p, name);
    put(p, " : ");
    print_value(p, v->dom, 0);
    put(p, ") -> ");
    break;
  case VAL_SIGMA:
    put(p, "Sigma (");
    put(p, name);
    put(p, " : ");
    print_value(p, v->dom, 0);
    put(p, ") ");
    break;
  case VAL_NAT:
  case VAL_DVAL:
  case VAL_FACE:
  case VAL_UNIV:
  case VAL_QUOT:
  case VAL_OP:
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_IVAL:
  case VAL_PAPP:
    break;
  }
  if (p->extra_count < PRINT_NAMES_MAX)
    p->extra[p->extra_count] = name;
  p->extra_count++;
  print_value(p, body, v->kind == VAL_SIGMA);
  p->extra_count--;
  if (v->kind == VAL_PATHP) {
    put(p, ") ");
    print_value(p, v->args[0], 1);
    put(p, " ");
    print_value(p, v->args[1], 1);
  }
}

/* A directed atom in first position, using only operations a guest
   can write. Slots one and two of each binder are independent. */
static void print_directed_atom(Printer *p, uint32_t lit) {
  uint32_t slot = (lit % 6u) >> 1u;
  if (slot == 0) {
    p->full = 1;
    return;
  }
  put(p, slot == 2u ? "(reverse " : "");
  put(p, var_name(p, lit / 6u));
  put(p, slot == 2u ? ")" : "");
}

/* Build a D expression whose first observation is the given DNF.
   Parentheses are emitted iteratively, so a join costs no C stack. */
static void print_observation(Printer *p, const Value *v) {
  uint32_t i, j;
  if (v->conj_count == 0)
    put(p, "d0");
  for (i = 0; i < v->conj_count && !p->full; i++) {
    const IConj *c = &v->conj[i];
    if (i + 1u < v->conj_count)
      put(p, "(dJoin ");
    if (c->count == 0)
      put(p, "d1");
    for (j = 0; j < c->count && !p->full; j++) {
      if (j + 1u < c->count)
        put(p, "(dMeet ");
      print_directed_atom(p, c->lits[j]);
      if (j + 1u < c->count)
        put(p, " ");
    }
    for (j = 1; j < c->count && !p->full; j++)
      put(p, ")");
    if (i + 1u < v->conj_count)
      put(p, " ");
  }
  for (i = 1; i < v->conj_count && !p->full; i++)
    put(p, ")");
}

static void print_direction(Printer *p, const Value *v) {
  const Value *x = v->args[0], *y = v->args[1];
  if ((ival_is_end(x, 0) || ival_is_end(x, 1)) && (ival_is_end(y, 0) || ival_is_end(y, 1))) {
    if (ival_is_end(x, 0))
      put(p, ival_is_end(y, 0) ? "neither" : "d0");
    else
      put(p, ival_is_end(y, 0) ? "d1" : "both");
    return;
  }
  if (x->conj_count == 1u && y->conj_count == 1u &&
      x->conj[0].count == 1u && y->conj[0].count == 1u) {
    uint32_t a = x->conj[0].lits[0], b = y->conj[0].lits[0];
    if (a / 6u == b / 6u && a % 6u + b % 6u == 6u) {
      print_directed_atom(p, a);
      return;
    }
  }
  /* (x,1) joined with (0,y) gives exactly (x,y). */
  put(p, "(dJoin (dMeet ");
  print_observation(p, x);
  put(p, " both) (dMeet (reverse ");
  print_observation(p, y);
  put(p, ") neither))");
}

static void print_face_atom(Printer *p, uint32_t lit) {
  if (lit % 6u < 2u) {
    put(p, lit & 1u ? "is0 " : "is1 ");
    put(p, var_name(p, lit / 6u));
  } else {
    /* Fix the second coordinate before testing the first. */
    put(p, lit & 1u ? "dir0 (dMeet " : "dir1 (dJoin ");
    print_directed_atom(p, lit);
    put(p, lit & 1u ? " both)" : " neither)");
  }
}

/* A join of meets: a meet binds closer than a join, so only an atom
   position needs parentheses. */
static void print_ival(Printer *p, const Value *v, int atom) {
  int parens = atom && (v->kind == VAL_FACE || v->conj_count > 1u ||
                        (v->conj_count == 1u && v->conj[0].count > 1u));
  uint32_t i;
  uint32_t j;
  uint32_t lit;
  put(p, v->conj_count == 0 ? "i0" : "");
  put(p, parens ? "(" : "");
  for (i = 0; i < v->conj_count; i++) {
    put(p, i == 0 ? "" : " \\/ ");
    put(p, v->conj[i].count == 0 ? "i1" : "");
    for (j = 0; j < v->conj[i].count; j++) {
      lit = v->conj[i].lits[j];
      put(p, j == 0 ? "" : " /\\ ");
      if (v->kind == VAL_FACE)
        print_face_atom(p, lit);
      else if (lit % 6u == 0)
        put(p, var_name(p, lit / 6u));
      else
        p->full = 1;
    }
  }
  put(p, parens ? ")" : "");
}

/* A system prints as its tube, `fun i => [ k -> t, ... ]`: each branch is
   applied to ONE fresh interval name, so all bodies share that binder. A
   key is in the outer context. A GLUE tube prints `fun (_ : I) => [ ... ]`:
   the Glue rules refuse other binders, and a Glue branch does not use it. */
static void print_system(Printer *p, const Value *v, int atom, int glue) {
  uint32_t level = p->name_count + p->extra_count;
  const Value *first = v->argc >= 2u ? v->args[1] : NULL;
  const char *name = first != NULL && first->kind == VAL_PLAM && first->name != NULL ? first->name : "i";
  char fresh[32];
  uint32_t suffix = 0;
  uint32_t k;
  name = glue ? "_" : name;
  while (!glue && (print_name_taken(p, name) || name[0] == '%')) {
    snprintf(fresh, sizeof fresh, "_x%u", suffix++);
    name = fresh;
  }
  put(p, atom ? "(" : "");
  put(p, "fun ");
  put(p, glue ? "(_ : I)" : name);
  put(p, " => [");
  if (p->extra_count < PRINT_NAMES_MAX)
    p->extra[p->extra_count] = name;
  p->extra_count++;
  for (k = 0; k + 1u < v->argc; k += 2u) {
    put(p, k == 0 ? " " : ", ");
    print_value(p, v->args[k], 0);
    put(p, " -> ");
    print_value(p, sys_branch_at(p->m, v->args[k + 1u], v->args[k], val_ivar(p->m, level)), 0);
  }
  p->extra_count--;
  put(p, " ]");
  put(p, atom ? ")" : "");
}

/* Glue A phi sys, glue sys a and unglue g. glue does not print phi, and
   unglue does not print A, phi and sys: the checker reads them from the
   type. */
static void print_glue(Printer *p, const Value *v, int atom) {
  uint32_t first = v->op == OP_UNGLUE ? 3u : v->op == OP_GLUE_ELEM ? 1u : 0u;
  uint32_t i;
  put(p, atom ? "(" : "");
  print_op_name(p, v);
  for (i = first; i < v->argc; i++) {
    put(p, " ");
    if (val_is(v->args[i], OP_SYSTEM))
      print_system(p, v->args[i], 1, 1);
    else
      print_value(p, v->args[i], 1);
  }
  put(p, atom ? ")" : "");
}

static void print_other(Printer *p, const Value *v, int atom) {
  char num[96];
  if (v == NULL) {
    put(p, "?");
    return;
  }
  /* Internal finite cases have no surface form. Do not report printable
     source syntax when replay would resolve an unknown or unrelated name. */
  if ((v->kind == VAL_OP || v->kind == VAL_STUCK) && v->op == OP_FIN_CASE) {
    put(p, "?");
    p->full = 1;
    return;
  }
  if (v->kind == VAL_OP && v->op == OP_SYSTEM) {
    print_system(p, v, atom, 0);
    return;
  }
  if (is_glue(v)) {
    print_glue(p, v, atom);
    return;
  }
  switch (v->kind) {
  case VAL_NAT:
    snprintf(num, sizeof num, "%llu", (unsigned long long)v->nat);
    put(p, num);
    return;
  case VAL_DVAL:
    print_direction(p, v);
    return;
  case VAL_FACE:
    print_ival(p, v, atom);
    return;
  case VAL_VAR:
    put(p, var_name(p, v->nat));
    return;
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
    print_op_name(p, v);
    return;
  case VAL_IVAL:
    print_ival(p, v, atom);
    return;
  case VAL_UNIV:
  case VAL_APP:
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_PAPP:
    break;
  }
  if (atom)
    put(p, "(");
  switch (v->kind) {
  case VAL_UNIV:
    snprintf(num, sizeof num, "Type %llu", (unsigned long long)v->nat);
    put(p, num);
    break;
  case VAL_APP:
    print_value(p, v->dom, v->dom->kind != VAL_APP && v->dom->kind != VAL_VAR);
    put(p, " ");
    print_value(p, v->arg, 1);
    break;
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP:
    print_binder(p, v);
    break;
  case VAL_PAPP:
    print_value(p, v->dom, v->dom->kind != VAL_PAPP && v->dom->kind != VAL_APP && v->dom->kind != VAL_VAR);
    put(p, " @ ");
    print_value(p, v->arg, 1);
    break;
  case VAL_NAT:
  case VAL_DVAL:
  case VAL_FACE:
  case VAL_VAR:
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
  case VAL_IVAL:
    break;
  }
  if (atom)
    put(p, ")");
}

static void print_value(Printer *p, const Value *v, int atom) {
  uint32_t open = 0;
  uint32_t i;
  if (p->depth >= PRINT_DEPTH_MAX) {
    put(p, "...");
    p->full = 1;
    return;
  }
  p->depth++;
  while (is_chain(v) && !p->full) {
    /* A box stores type, face, walls, cap, start and end. The surface
       puts both positions immediately after the type. */
    static const unsigned box_order[6] = {0, 4, 5, 1, 2, 3};
    uint32_t count = v->argc - 1u;
    if (atom) {
      put(p, "(");
      open++;
    }
    print_op_name(p, v);
    if (v->op == OP_FOLD_FAMILY && count > 0)
      count--;
    for (i = 0; i < count; i++) {
      put(p, " ");
      print_value(p, v->args[v->op == OP_HFILL ? box_order[i] : i], 1);
    }
    put(p, " ");
    v = v->args[v->op == OP_HFILL ? box_order[count] : v->argc - 1u];
    atom = 1;
  }
  print_other(p, v, atom);
  for (i = 0; i < open; i++)
    put(p, ")");
  p->depth--;
}

int value_print(Machine *m, const char *const *names, uint32_t name_count, const Value *v, char *buf, size_t cap) {
  Printer p;
  if (cap == 0)
    return 0;
  buf[0] = '\0';
  if (cap < 4u)
    return 0;
  memset(&p, 0, sizeof p);
  p.m = m;
  p.buf = buf;
  p.cap = cap;
  p.names = names;
  p.name_count = name_count;
  print_value(&p, v, 0);
  return !p.full && !m->diag->set;
}
