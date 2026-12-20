/* Core terms, values and the evaluator.

   The checker (front/check.c) writes core terms. Evaluation is normalization
   by evaluation: each value is a normal form. A neutral value (VAL_VAR,
   VAL_APP, VAL_STUCK) is stuck on a variable. No value is a trap: an
   operation that can overflow takes the evidence that it does not (AddFits
   and MulFits), and a divisor is a NonZero Nat. */
#ifndef LANG_FRONT_CORE_H
#define LANG_FRONT_CORE_H

#include "front/ast.h"
#include "front/base.h"

#define EVAL_DEPTH_LIMIT 320u
#define EVAL_FUEL_STEPS 20000000u
#define FOLD_LIMIT 4096u
#define DIM_ATOM_LIMIT 96u
#define FACE_LIMIT 256u
#define KAN_FRESH_BASE      0x01000000u
#define PROBE_LEVEL_BASE    0x08000000u
#define TRANSP_CONV_BASE    0x10000000u
#define SYNTH_LEVEL_STRIDE  0x00010000u

/* The core names: type formers, constructors and operations. */
typedef enum {
  /* Closed presentation heads, through OP_FAMILY. */
  OP_NAT,
  OP_FLAG,
  OP_UNIT,
  OP_PROD,
  OP_SUM,
  OP_OPTION,
  OP_LIST,
  OP_FIN,
  OP_NONZERO,
  OP_ADD_FITS,
  OP_MUL_FITS,
  OP_SIGMA,       /* the second observation depends on the first */
  OP_FAMILY,
  /* Point operations, through OP_CTOR. */
  OP_UNIT_VAL,
  OP_FLAG_YES,
  OP_FLAG_NO,
  OP_PAIR,
  OP_INL,
  OP_INR,
  OP_NONE,
  OP_SOME,
  OP_NIL,
  OP_CONS,
  OP_PACK,
  OP_FITS,        /* one point in an inhabited arithmetic evidence fiber */
  OP_WORD,        /* exact word label of Nat, Fin or NonZero Nat */
  OP_CTOR,
  /* Elimination, computation and cubical operations. */
  OP_FIRST,
  OP_SECOND,
  OP_EITHER,
  OP_OPTION_ELIM,
  OP_ELIM,
  OP_PURE,
  OP_MAP,
  OP_BIND,
  OP_FOLD_NAT,
  OP_FOLD_LIST,
  OP_FOLD_FAMILY,
  OP_UNFOLD,
  OP_FILTER,
  OP_WITNESS,
  OP_PAYLOAD,
  OP_NAT_ADD,
  OP_NAT_SUB,
  OP_NAT_EQ,
  OP_NAT_LE,
  OP_FLAG_IF,
  OP_NAT_DIV,
  OP_NAT_MOD,
  OP_PROJ,
  OP_FIN_VALUE,
  OP_DIRECTED,    /* the sort D */
  OP_FACE,        /* a cofibration, never a dimension */
  OP_DCONST,      /* inst encodes the two bits */
  OP_DREV,
  OP_DMEET,
  OP_DJOIN,
  OP_DPAIR,       /* internal reification of a directed value */
  OP_COORD,       /* internal reification of one coordinate */
  OP_IS_END,
  OP_DIR_END,
  OP_FACE_MEET,
  OP_FACE_JOIN,
  OP_COE,
  OP_HFILL,
  OP_COMP,
  OP_INTERVAL, /* the sort I: never a type, only the type of an interval term */
  OP_TRANSP,   /* transp L phi a: L a line (a path value in U), phi a face */
  OP_SYSTEM,   /* a system: key0, branch0, key1, branch1, ...; each branch a PLAM */
  OP_HCOMP,    /* hcomp A phi sys u0: phi a face, sys an OP_SYSTEM value */
  OP_FIN_ADD,  /* finAdd n a b: (a + b) mod n */
  OP_FIN_NEG,  /* finNeg n a: (n - a) mod n */
  OP_FIN_CASE, /* finAll case: k, body0, ..., body(n-1); body j at the literal j */
  OP_GLUE,     /* Glue A phi sys: a type; sys as in OP_HCOMP, each branch pack T e */
  OP_GLUE_ELEM, /* glue: phi, sys, a; sys as in OP_HCOMP, each branch t */
  OP_UNGLUE,   /* unglue: A, phi, sys, g; stuck when no rule applies */
  /* A NonZero Nat carries evidence that
     its underlying word differs from zero. */
  OP_NONZERO_OF,   /* nonZero x: some x, or none when x is 0 */
  OP_NONZERO_VALUE, /* nonZeroValue x: the base value; stuck on an open x */
  /* Evidence that an operation fits. A value
     of AddFits a b is the fact that a + b is at most 2^64 - 1. MulFits a b
     is the same fact for a * b. natAdd and natMul take it as argument 3. */
  OP_ADD_FITS_OF, /* addFits a b: some fits, or none when a + b overflows */
  OP_MUL_FITS_OF, /* mulFits a b: some fits, or none when a * b overflows */
  OP_NAT_MUL,     /* natMul a b w: a * b, with w : MulFits a b */
  OP_REALIZE,     /* split marked cell, at an admitted data quotient */
} Op;

/* The instance of pure, map, bind and filter (formers F5 and F8). */
typedef enum {
  CARRIER_OPTION,
  CARRIER_LIST,
  CARRIER_SUM
} Carrier;

typedef enum {
  CORE_VAR,    /* index: de Bruijn index */
  CORE_GLOBAL, /* index: definition number */
  CORE_CELL,   /* a point of a presentation. OP_WORD carries nat. */
  CORE_UNIV,   /* Type nat */
  CORE_LAM,    /* fun name => b; a retains an explicit annotation for checks */
  CORE_PI,     /* (name : a) -> b */
  CORE_APP,    /* a b */
  CORE_QUOT,   /* a finite presentation. OP_SIGMA binds a in b. */
  CORE_OP,     /* a core operation, never a data type */
  CORE_PLAM,   /* fun name => b, name an interval variable */
  CORE_PAPP,   /* a @ b; args[0], args[1]: the two ends of the path a */
  CORE_PATHP,  /* PathP (fun name => b) args[0] args[1] */
  CORE_IZERO,  /* i0 */
  CORE_IONE,   /* i1 */
  CORE_IMEET,  /* a /\ b */
  CORE_IJOIN,  /* a \/ b */
} CoreKind;

typedef struct Core Core;
struct Core {
  CoreKind kind;
  uint32_t index;
  uint64_t nat;
  Op op;
  /* OP_FAMILY, OP_FOLD_FAMILY: the family. OP_CTOR, OP_PROJ: the
     constructor. OP_PURE, OP_MAP, OP_BIND, OP_FILTER: the Carrier. */
  uint32_t inst;
  uint32_t field; /* OP_PROJ: the field number */
  const char *name;
  const char *const *names;
  uint32_t group;
  const Core *a;
  const Core *b;
  const Core *const *args;
  uint32_t argc;
};

static inline int core_sigma(const Core *c) {
  return c != NULL && c->kind == CORE_QUOT && c->op == OP_SIGMA;
}

typedef enum {
  VAL_NAT,
  VAL_UNIV,
  VAL_LAM,
  VAL_PI,
  VAL_SIGMA, /* a quotient kept as a closure over the first field */
  VAL_QUOT, /* a normalized data presentation, with all of its indices */
  VAL_OP,   /* a canonical value or a kernel operation */
  VAL_VAR,  /* neutral: a variable at a de Bruijn level */
  VAL_APP,  /* neutral: a neutral function applied to a value */
  VAL_STUCK, /* neutral: an operation with a neutral scrutinee */
  VAL_PLAM,  /* a path abstraction (a closure on an interval variable) */
  VAL_PATHP, /* a path type: the line is the closure, args[0..1] the ends */
  VAL_IVAL,  /* an interval term in normal form */
  VAL_DVAL,  /* independent forward and backward lattice terms */
  VAL_FACE,  /* a union of consistent endpoint restrictions */
  VAL_PAPP,  /* neutral path application */
} ValKind;

/* A literal identifies a binder, one of its coordinates and a side.
   Only a face can contain a zero-side test. */
typedef struct {
  const uint32_t *lits;
  uint32_t count;
} IConj;

/* A semantic closure stores its checked inputs. A fresh argument is
   evaluated by the corresponding Kan rule, including under conversion. */
typedef enum {
  CLOS_CORE,
  CLOS_CONST,
  CLOS_LINE_PART,
  CLOS_CTOR_FIELD,
  CLOS_BIND_DOM,
  CLOS_BIND_COD,
  CLOS_TRANSP_PI,
  CLOS_SYS_APP,
  CLOS_SYS_PAPP,
  CLOS_SYS_SIGMA,
  CLOS_SYS_ARG,
  CLOS_COMP_BRANCH,
  CLOS_HCOMP_PI,
  CLOS_HCOMP_PATHP,
  CLOS_SIGMA_FILL_COD,
  CLOS_TRANSP_PATHP,
  CLOS_PATHP_LINE,
  CLOS_PATHP_END,
  CLOS_SYS_FOLD,
  CLOS_FOLD_PATH,
  CLOS_FOLD_FACE,
  CLOS_GLUE_BASE,
  CLOS_GLUE_T,
  CLOS_GLUE_FILL,
  CLOS_CONTR_AT,
  CLOS_SYS_UNGLUE,
  CLOS_GLUE_HFILL,
  CLOS_SYS_RESTRICT,
  CLOS_EQUIV_LINE,
  CLOS_BOUND_PATH
} ClosTag;

typedef struct Value Value;
typedef struct Env Env;

/* The head is de Bruijn index 0. */
struct Env {
  const Value *value;
  const Env *next;
};

struct Value {
  ValKind kind;
  uint32_t serial; /* allocation order, for deterministic cache placement */
  uint64_t nat; /* NAT: the number. UNIV: the level. VAR: the level. */
  Op op;        /* QUOT, OP, STUCK */
  uint32_t inst;
  uint32_t field;
  const Value *const *args;
  uint32_t argc;
  const char *name; /* LAM, PI, SIGMA: the binder */
  const char *const *group_names;
  uint32_t group;
  uint32_t group_pos;
  const Value *dom; /* PI, SIGMA: the domain. APP, PAPP: the function. */
  const Value *arg; /* APP, PAPP: the argument. A PI with no body: the codomain. */
  const Value *face; /* Kan system/transport closures: active face restriction */
  const struct GlueRec *glue; /* Reduced Glue presentations, outermost first */
  const Env *env;   /* LAM, PI, SIGMA, PLAM, PATHP: the closure */
  const Core *body;
  ClosTag tag;      /* LAM, PLAM: CLOS_CORE, or a Kan rule closure */
  /* IVAL: the join of CONJ_COUNT conjunctions, in a canonical order, with
     no conjunction that contains another. i0 has no conjunction; i1 has
     one empty conjunction. */
  const IConj *conj;
  uint32_t conj_count;
};

typedef struct {
  const char *name;
  /* In the context of the family parameters and the earlier point fields
     with index 0 for the preceding field. */
  const Core *type;
  int recursive;      /* the field type is the family itself */
  int fun;            /* strictly positive function field (b1 : B1) -> ... -> F params idx */
  uint32_t fun_arity; /* number of leading Pi binders when fun is 1 */
  int dependent;      /* the field type uses an earlier point field */
  int over_recursive; /* the field type uses an earlier recursive field */
  /* A path field `Path F x y`: x and y are the earlier
     recursive fields ENDS[0] and ENDS[1]. The fold gives it the type
     `Path RES x' y'`. */
  int path;
  uint32_t ends[2];
  int history;        /* a history field of the state (slice K3a) */
  int has_sort;       /* 1 when sort holds the precomputed field sort */
  uint32_t sort;      /* precomputed family index of the field when has_sort is 1 */
} FieldInfo;

typedef struct {
  const char *name;
  uint32_t family;
  const FieldInfo *fields;
  uint32_t field_count; /* the point fields only */
  /* A path constructor: 1 or 2 interval fields after the
     point fields, and the boundary, an OP_SYSTEM core over the
     parameters, the point fields and the interval fields. A point
     constructor has 0 and NULL. */
  uint32_t interval_count;
  const Core *boundary;
  /* The result indices: one core for each index of the family, in the
     context of the parameters and the point fields. NULL for a uniform
     family. */
  const Core *const *result;
} CtorInfo;

/* A domain family. Its constructors are ctors[first_ctor ...]. A family
   with one constructor has one projection for each field. */
typedef struct {
  const char *name;
  const Core *const *param_types;
  uint32_t param_count;
  uint32_t first_ctor;
  uint32_t ctor_count;
  uint64_t universe; /* the largest universe of a constructor field */
  Origin origin;     /* The origin of the family declaration. */
  /* The index telescope: index_count cores, index k in the context of
     the parameters and the indices before it. 0 for a uniform family. */
  const Core *const *index_types;
  uint32_t index_count;
  /* The block: the families block_first up to block_first +
     block_count. A family outside a block is a block of one. */
  uint32_t block_first;
  uint32_t block_count;
  /* Set at the header, before checking recursive arguments. */
  int private_inputs;
  int local_truncation;
  int complete;
} FamilyInfo;

typedef struct {
  const char *name;
  Origin origin;
  const Core *checked_type;
  uint64_t universe;
  const Core *body;
  const Value *type;
  const Value *value; /* computed when first used */
  int law_only;
  int line, col;
} DefInfo;

/* The checked program and the evaluation state. No global state: every
   function gets this context. */
typedef struct Machine {
  Arena *arena;
  Diag *diag;
  const char *def; /* the current definition, for diagnostics */
  DefInfo *defs;
  uint32_t def_count;
  uint32_t def_cap;
  FamilyInfo *families;
  uint32_t family_count;
  uint32_t family_cap;
  CtorInfo *ctors;
  uint32_t ctor_count;
  uint32_t ctor_cap;
  unsigned depth;
  uint64_t fuel;
  uint32_t fresh;
  uint32_t values;
  uint32_t synth_level;
  int in_const_check;
  int quote_expand;
  int has_probe;
  uint32_t probe_lvl;
  const Value *ends[2];
  struct ConvEntry *converted;
  struct WallEnv *wall_env;
} Machine;
CoreKind operation_kind(Op op);
int presentations_valid(void);
int quotient_type(const Machine *m, const Value *type);
const char *op_name(const Machine *m, Op op, uint32_t inst, uint32_t field);
const Value *val_dvar(Machine *m, uint32_t level);
const Value *val_fresh(Machine *m, uint32_t level, const Value *type);
const Value *end_face(Machine *m, const Value *position, int side);

/* A Glue type reduced by an active or empty system. Attached directly to
   the reduced Value copy in outermost-to-innermost order. */
typedef struct GlueRec {
  const Value *raw;
  const struct GlueRec *next;
} GlueRec;

/* Each function returns NULL (or 0) after a diagnostic. A NULL input gives a
   NULL result, so a caller can test once at the end. */
const Value *val_nat(Machine *m, uint64_t n);
const Value *val_var(Machine *m, uint32_t level);
/* The interval variable at LEVEL. */
const Value *val_ivar(Machine *m, uint32_t level);
/* i0 when SIDE is 0, else i1. */
const Value *val_iend(Machine *m, int side);
/* 1 when V is the interval value i0 (SIDE 0) or i1 (SIDE 1). */
int ival_is_end(const Value *v, int side);
/* The face normal form of PHI (R1 (a)): each conjunction that holds a
   literal and its negation goes, as the face of such a conjunction is
   empty. Face equality is then interval value equality. */
const Value *face_norm(Machine *m, const Value *phi);
/* The face normal form of A \/ B and of A /\ B. */
const Value *face_join(Machine *m, const Value *a, const Value *b);
const Value *face_meet(Machine *m, const Value *a, const Value *b);
int face_implies_val(Machine *m, const Value *a, const Value *b);
const Value *val_sigma_part(Machine *m, const Value *u, uint32_t field);
const Core *core_shift(Machine *m, const Core *c, uint32_t cutoff, uint32_t delta);
/* The face map: R with the interval variable at LEVEL set to the end SIDE. */
const Value *ival_face(Machine *m, const Value *r, uint32_t level, int side);
/* The face map of the conjunction C on each interval value of ENV. The
   checker context binds only variables, so this is the act of C on the
   context. Returns 0 after a diagnostic. */
int env_face(Machine *m, const Env *env, const IConj *c, const Env **out);
const Value *val_sys_branch_at(Machine *m, const Value *br, const Value *key, const Value *r);
/* P @ R. A and B are the ends of P (NULL only in a value that conversion
   alone reads). A neutral P at i0 gives A, at i1 gives B. */
const Value *path_apply(Machine *m, const Value *p, const Value *r, const Value *a, const Value *b);
const Value *val_univ(Machine *m, uint64_t level);
const Value *val_op(Machine *m, ValKind kind, Op op, uint32_t inst, uint32_t field, const Value *const *args, uint32_t argc);
const Value *val_make(Machine *m, Op op, uint32_t inst, uint32_t argc, const Value *a, const Value *b, const Value *c);
/* The constructor INST at the arguments A: a path constructor
   at a true face of its boundary is the branch. */
const Value *val_ctor(Machine *m, uint32_t inst, const Value *const *a, uint32_t n);
/* A non-dependent function type. */
const Value *val_arrow(Machine *m, const Value *dom, const Value *cod);
const Value *val_closure(Machine *m, ValKind kind, const char *name, const Value *dom, const Env *env, const Core *body);
const Value *val_closure_group(Machine *m, ValKind kind, const char *const *names, uint32_t group, const Value *dom, const Env *env, const Core *body);
int val_is(const Value *v, Op op);
const Env *env_push(Machine *m, const Env *env, const Value *value);
const Value *def_value(Machine *m, uint32_t index);
const Value *eval_core(Machine *m, const Env *env, const Core *core);
const Value *apply_value(Machine *m, const Value *fn, const Value *arg);
/* Transport BASE in LINE with constancy checked on the face PHI. */
const Value *val_transp(Machine *m, const Value *line, const Value *phi, const Value *base);
/* The body of a LAM, PI, SIGMA, PLAM or PATHP value at ARG. */
const Value *closure_apply(Machine *m, const Value *binder, const Value *arg);
/* 1 when A and B have the same normal form. LEVEL is the next free level. */
int conv_values(Machine *m, uint32_t level, const Value *a, const Value *b);
const Core *quote_value(Machine *m, uint32_t level, const Value *v);
/* Writes V in the surface syntax. NAMES gives the names of the levels below
   NAME_COUNT. */
int value_print(Machine *m, const char *const *names, uint32_t name_count, const Value *v, char *buf, size_t cap);

#endif
