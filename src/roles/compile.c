/* Check the guest against the same shared prefix as the M1 adapter.
   Never load the fixed-site declarations or a caller-supplied library. */
#include "roles/compiler.h"
#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"
#include <string.h>

#define domain_source shared_source
#define domain_source_len shared_length
#include "shared.c"
#undef domain_source
#undef domain_source_len

#define domain_source guard_source
#define domain_source_len guard_length
#include "roles-obligations.inc"
#undef domain_source
#undef domain_source_len

static int load(Arena *a, DeclList *d, Diag *diag, const char *name, Origin origin,
                const char *text, size_t len) {
  TokenList tokens;
  return lex_source(a, name, text, len, &tokens, diag) &&
         parse_source(a, name, origin, &tokens, d, diag);
}

static int guest(const Machine *m, const char *name, uint32_t *index) {
  uint32_t i;
  for (i = 0; i < m->def_count; ++i) {
    const DefInfo *d = &m->defs[i];
    if (d->origin == ORIGIN_PROGRAM && !strcmp(name, d->name)) {
      *index = i;
      return 1;
    }
  }
  return 0;
}

/* A marked assertion must mention the intended definition in its checked
   type. This diagnoses a disconnected law. The separate open paths below
   enforce boundary behavior even for words absent from the guest examples. */
static int mentions(const Core *c, uint32_t id, unsigned depth, unsigned *fuel) {
  uint32_t i;
  if (!c || depth >= 256 || !*fuel) return 0;
  --*fuel;
  if (c->kind == CORE_GLOBAL && c->index == id) return 1;
  if (mentions(c->a, id, depth + 1, fuel) ||
      mentions(c->b, id, depth + 1, fuel)) return 1;
  for (i = 0; i < c->argc && *fuel; ++i)
    if (mentions(c->args[i], id, depth + 1, fuel)) return 1;
  return 0;
}

static int contract(Machine *m) {
  static const struct { const char *law, *subject; } laws[] = {
    {"seedOrder","searchGrammar"}, {"editReading","issue"},
    {"boundedEnumeration","proposeAll"}, {"keepObligation","report"},
    {"moveReport","Report"}, {"chooseByEvidence","collect"},
    {"outsideFailures","consider"}, {"keepFailedReadback","retainRow"},
    {"carryLink","retainRow"}, {"scheduleReadings","roleSearch"},
    {"receiptReadings","roleApply"}, {"unprovedEvents","roleApply"},
    {"wholeSearch","roleReplay"}, {"applicationRequest","roleApply"}
  };
  static const char *const tags[] = {"cmpLt","cmpLe","cmpGt","cmpGe","cmpEq","cmpNe"};
  const Value *v, *bound;
  size_t i;
  uint32_t index, subject;
  for (i = 0; i < sizeof laws / sizeof laws[0]; ++i) {
    unsigned fuel = 65536;
    if (!guest(m, laws[i].law, &index) || !m->defs[index].law_only ||
        !guest(m, laws[i].subject, &subject) ||
        !mentions(m->defs[index].checked_type, subject, 0, &fuel))
      return diag_fail(m->diag, "REFUSE_ROLE", laws[i].law,
                       "expected a checked law about %s", laws[i].subject);
  }
  if (!guest(m, "searchBudget", &index) ||
      !val_is(bound = m->defs[index].type, OP_FIN) || bound->argc != 1 ||
      bound->args[0]->kind != VAL_NAT || bound->args[0]->nat != 7 ||
      !(v = def_value(m, index)) || v->kind != VAL_NAT || v->nat != 6)
    return diag_fail(m->diag, "REFUSE_BUDGET", "searchBudget", "expected six with type Fin 7");
  if (!guest(m, "searchGrammar", &index))
    return diag_fail(m->diag, "REFUSE_ROLE", "searchGrammar", "missing schedule");
  v = def_value(m, index);
  for (i = 0; i < sizeof tags / sizeof tags[0]; ++i) {
    const Value *op;
    if (!v || !val_is(v, OP_CONS) || v->argc != 2 || !(op = v->args[0]) ||
        !val_is(op, OP_CTOR) || op->argc || op->inst >= m->ctor_count ||
        strcmp(m->ctors[op->inst].name, tags[i]))
      return diag_fail(m->diag, "REFUSE_ROLE", "searchGrammar", "invalid rule at slot %u", (unsigned)i);
    v = v->args[1];
  }
  if (!v || !val_is(v, OP_NIL) || v->argc)
    return diag_fail(m->diag, "REFUSE_ROLE", "searchGrammar", "expected exactly six rules");
  return !m->diag->set;
}

/* Specialize at fresh word variables after the full scalar safety pass.
   An input may feed equality, never an unbounded result. */
static const Node *lower(Machine *m, RoleImage *image, const Value *v,
                         unsigned depth, int output) {
  Node *n;
  if (!v || m->diag->set) return NULL;
  if (depth >= ROLE_DEPTH || image->nodes >= ROLE_NODES) {
    diag_fail(m->diag, "REFUSE_BUDGET", m->def, "role expression exceeds depth or size bound");
    return NULL;
  }
  n = arena_alloc(m->arena, sizeof *n);
  if (!n) {
    diag_fail(m->diag, "OOM", m->def, "no space for role expression");
    return NULL;
  }
  ++image->nodes;
  if (v->kind == VAL_NAT && v->nat < ROLE_CODES) {
    n->tag = LABEL;
    n->value = (unsigned)v->nat;
  } else if (val_is(v, OP_FLAG_YES) || val_is(v, OP_FLAG_NO)) {
    n->tag = LABEL;
    n->value = val_is(v, OP_FLAG_YES) ? 1u : 0u;
  } else if (!output && v->kind == VAL_VAR && v->nat < role_spec(image->role)->fields) {
    n->tag = INPUT;
    n->value = (unsigned)v->nat;
  } else if (v->kind == VAL_STUCK && v->op == OP_NAT_EQ && v->argc == 2) {
    n->tag = EQUAL;
    n->left = lower(m, image, v->args[0], depth + 1, 0);
    n->right = lower(m, image, v->args[1], depth + 1, 0);
    if (!n->left || !n->right) return NULL;
  } else if (v->kind == VAL_STUCK && v->op == OP_FLAG_IF && v->argc == 3) {
    n->tag = CHOICE;
    n->test = lower(m, image, v->args[0], depth + 1, 0);
    n->left = lower(m, image, v->args[1], depth + 1, output);
    n->right = lower(m, image, v->args[2], depth + 1, output);
    if (!n->test || !n->left || !n->right) return NULL;
  } else {
    diag_fail(m->diag, "REFUSE_TARGET", m->def, "unsupported role residual or unbounded reply");
    return NULL;
  }
  return n;
}

int role_lower(Machine *m, Role role, RoleImage *image) {
  const RoleSpec *spec = role_spec(role);
  const Value *v;
  Entry sig;
  uint32_t i, index;
  if (!spec || !m || !image) return 0;
  m->def = spec->guest;
  if (!guest(m, m->def, &index) || !entry_of(m, m->defs[index].type, &sig) ||
      sig.result_flag || sig.param_count != spec->fields)
    return diag_fail(m->diag, "REFUSE_ROLE", m->def, "expected %u words and a word reply", spec->fields);
  v = def_value(m, index);
  for (i = 0; i < sig.param_count; ++i) {
    const Value *x;
    if (sig.param_flag[i]) return diag_fail(m->diag, "REFUSE_ROLE", m->def, "word required at field %u", i);
    if (!v || !(x = val_var(m, i))) return 0;
    v = apply_value(m, v, x);
  }
  memset(image, 0, sizeof *image);
  image->role = role;
  image->root = lower(m, image, v, 0, 1);
  return image->root && !m->diag->set;
}

static int digest(const void *p, size_t n, StoreHash *hash) {
  Sha256 h;
  sha_init(&h);
  if (!sha_update(&h, p, n)) return 0;
  sha_finish(&h, hash);
  return 1;
}

int role_compile(Arena *a, const char *text, size_t len, RoleBuild *out, Diag *diag) {
  Machine m;
  DeclList d = {0};
  IrProgram scalar;
  WasmModule image;
  unsigned i;
  if (!a || !text || !out || !diag || len > SOURCE_MAX_BYTES) return 0;
  memset(out, 0, sizeof *out);
  if (!load(a, &d, diag, "shared", ORIGIN_DOMAIN, (const char *)shared_source, shared_length) ||
      !load(a, &d, diag, "roles", ORIGIN_PROGRAM, text, len) ||
      !check_program(a, &d, &m, diag) || !contract(&m)) return 0;
  /* No extra name is visible to the submitted definitions. Check the exact
     same prefix plus compiler-owned paths before any proof is erased. */
  if (!load(a, &d, diag, "guards", ORIGIN_PROGRAM, (const char *)guard_source, guard_length) ||
      !check_program(a, &d, &m, diag) || !lower_program(&m, &scalar)) return 0;
  if (!target_encode(&scalar, &image))
    return diag_fail(diag, "REFUSE_WASM", NULL, "scalar profile refused");
  target_release(&image);
  if (!digest(text, len, &out->guest) || !digest(shared_source, shared_length, &out->library) ||
      !digest(guard_source, guard_length, &out->guards))
    return diag_fail(diag, "REFUSE_BUDGET", NULL, "role input exceeds digest bound");
  for (i = 0; i < ROLE_COUNT; ++i) {
    RoleImage *r = &out->images[i];
    if (!role_lower(&m, (Role)i, r)) return 0;
    if (!role_encode(a, r) || !digest(r->bytes, r->size, &r->digest))
      return diag_fail(diag, "REFUSE_WASM", m.def, "uncertified role image");
  }
  if (!role_errand(a, out))
    return diag_fail(diag, "REFUSE_TARGET", NULL, "cannot emit bounded verifier");
  return !diag->set;
}
