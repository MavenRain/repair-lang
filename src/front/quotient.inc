/* Closed presentations for the marked cell theory (domain/domain.lang).
   Each row gives a telescope, then the observable point operations.
   The operation label and ALL its arguments are observed. Recursive
   arguments are already classes. A packed word is one exact label.
   The sole invisible operation is mark, with mark . mark = identity.
   The evaluator stores no mark in a class. */

typedef enum {
  NO_DATA,
  WORD_LABEL,
  POINTS,
  TELESCOPE
} Observation;

typedef struct {
  Observation view;
  unsigned parameters;
  unsigned branches;
  Op points[2];
} Presentation;

static const Presentation DATA[OP_FAMILY + 1] = {
  [OP_NAT]      = {WORD_LABEL, 0, 1, {OP_WORD}},
  [OP_FIN]      = {WORD_LABEL, 1, 1, {OP_WORD}},
  [OP_NONZERO]  = {WORD_LABEL, 1, 1, {OP_WORD}},
  [OP_FLAG]     = {POINTS, 0, 2, {OP_FLAG_NO, OP_FLAG_YES}},
  [OP_UNIT]     = {POINTS, 0, 1, {OP_UNIT_VAL}},
  [OP_PROD]     = {POINTS, 2, 1, {OP_PAIR}},
  [OP_SIGMA]    = {POINTS, 2, 1, {OP_PACK}},
  [OP_SUM]      = {POINTS, 2, 2, {OP_INL, OP_INR}},
  [OP_OPTION]   = {POINTS, 1, 2, {OP_NONE, OP_SOME}},
  [OP_LIST]     = {POINTS, 1, 2, {OP_NIL, OP_CONS}},
  [OP_ADD_FITS] = {POINTS, 2, 1, {OP_FITS}},
  [OP_MUL_FITS] = {POINTS, 2, 1, {OP_FITS}},
  [OP_FAMILY]   = {TELESCOPE, 0, 0, {0}}
};

static int quotient_head(Op op) {
  return (size_t)op < sizeof DATA / sizeof DATA[0];
}

/* Dispatch is independent of table contents. A missing signature
   cannot silently turn a data operation into a raw operation. */
CoreKind operation_kind(Op op) {
  if (quotient_head(op))
    return CORE_QUOT;
  if (op >= OP_UNIT_VAL && op <= OP_CTOR)
    return CORE_CELL;
  return CORE_OP;
}

/* Check coverage once per program. Only packed words and the two
   indexed arithmetic witnesses share a point label across rows. */
int presentations_valid(void) {
  unsigned seen[OP_CTOR + 1] = {0};
  unsigned i, j;
  for (i = OP_NAT; i < OP_FAMILY; i++) {
    const Presentation *p = &DATA[i];
    if ((p->view != WORD_LABEL && p->view != POINTS) ||
        p->parameters != (i == OP_SIGMA ? 2u : OP_ARITY[i]) ||
        p->branches == 0 || p->branches > sizeof p->points / sizeof p->points[0])
      return 0;
    for (j = 0; j < p->branches; j++) {
      Op op = p->points[j];
      if (op < OP_UNIT_VAL || op >= OP_CTOR || OP_ARITY[op] == VARIES ||
          (op == OP_WORD) != (p->view == WORD_LABEL) ||
          (j != 0 && op == p->points[0]))
        return 0;
      seen[op]++;
    }
  }
  for (i = OP_UNIT_VAL; i < OP_CTOR; i++)
    if (seen[i] != (i == OP_WORD ? 3u : i == OP_FITS ? 2u : 1u))
      return 0;
  return DATA[OP_FAMILY].view == TELESCOPE && OP_ARITY[OP_FAMILY] == VARIES &&
         OP_ARITY[OP_CTOR] == VARIES && OP_ARITY[OP_SIGMA] == VARIES;
}

static int cell_arity(const Machine *m, Op op, uint32_t inst, uint32_t n) {
  const CtorInfo *c;
  const FamilyInfo *f;
  if (op != OP_CTOR)
    return inst == 0 && (size_t)op < sizeof OP_ARITY / sizeof OP_ARITY[0] && n == OP_ARITY[op];
  if (inst >= m->ctor_count)
    return 0;
  c = &m->ctors[inst];
  if (c->family >= m->family_count)
    return 0;
  f = &m->families[c->family];
  return f->origin == ORIGIN_DOMAIN && inst >= f->first_ctor && inst - f->first_ctor < f->ctor_count &&
         n >= f->param_count && n - f->param_count >= c->field_count &&
         n - f->param_count - c->field_count == c->interval_count;
}

static const Value *refuse_quotient(Machine *m, const char *reason) {
  diag_fail(m->diag, "REFUSE_QUOTIENT", m->def, "%s", reason);
  return NULL;
}

/* During elaboration of a recursive signature the header is available
   before all of its point operations. Only completed signatures have
   an external introduction rule. */
static int quotient_arity(const Machine *m, Op op, uint32_t inst, uint32_t n) {
  const FamilyInfo *f;
  if (!quotient_head(op) || DATA[op].view == NO_DATA || op == OP_SIGMA)
    return 0;
  if (DATA[op].view != TELESCOPE)
    return inst == 0 && n == DATA[op].parameters;
  if (inst >= m->family_count)
    return 0;
  f = &m->families[inst];
  return f->origin == ORIGIN_DOMAIN && n >= f->param_count &&
         n - f->param_count == f->index_count;
}

static int nat_index(const Value *v) {
  return v != NULL && (v->kind == VAL_NAT || scrut_of(v) == SCRUT_NEUTRAL);
}

int quotient_type(const Machine *m, const Value *t) {
  const FamilyInfo *f;
  if (t == NULL)
    return 0;
  if (t->kind == VAL_SIGMA)
    return t->dom != NULL && t->body != NULL;
  if (t->kind != VAL_QUOT || !quotient_arity(m, t->op, t->inst, t->argc))
    return 0;
  if (t->op == OP_NONZERO)
    return val_is(t->args[0], OP_NAT);
  if (t->op == OP_FIN)
    return nat_index(t->args[0]);
  if (t->op == OP_ADD_FITS || t->op == OP_MUL_FITS)
    return nat_index(t->args[0]) && nat_index(t->args[1]);
  if (t->op != OP_FAMILY)
    return 1;
  f = &m->families[t->inst];
  return f->complete && !f->local_truncation;
}

/* Match the observed record, keeping the field telescope intact.
   In particular, an empty list is not a missing option. */
static int visible_point(Machine *m, const Value *t, const Value *x) {
  const Presentation *p = &DATA[t->kind == VAL_SIGMA ? OP_SIGMA : t->op];
  unsigned j;
  if (p->view == WORD_LABEL) {
    if (x->kind != VAL_NAT)
      return 0;
    if (t->op == OP_FIN)
      return t->args[0]->kind == VAL_NAT && x->nat < t->args[0]->nat;
    return t->op != OP_NONZERO || x->nat != 0;
  }
  if (p->view == TELESCOPE) {
    const CtorInfo *op;
    const FamilyInfo *f = &m->families[t->inst];
    uint32_t i, saved_lvl, conv_lvl;
    if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count)
      return 0;
    op = &m->ctors[x->inst];
    if (op->family != t->inst || x->argc < f->param_count ||
        x->argc - f->param_count != op->field_count)
      return 0;
    if (!enter_synth_level(m, &saved_lvl, &conv_lvl))
      return 0;
    for (i = 0; i < f->param_count; i++) {
      if (!conv_values(m, conv_lvl, t->args[i], x->args[i])) {
        m->synth_level = saved_lvl;
        return 0;
      }
    }
    if (f->index_count > 0u) {
      const Env *env = NULL;
      if (op->result == NULL) {
        m->synth_level = saved_lvl;
        return 0;
      }
      for (i = 0; i < x->argc; i++) {
        env = env_push(m, env, x->args[i]);
        if (env == NULL) {
          m->synth_level = saved_lvl;
          return 0;
        }
      }
      for (i = 0; i < f->index_count; i++) {
        const Value *idx = eval_core(m, env, op->result[i]);
        if (idx == NULL || !conv_values(m, conv_lvl, t->args[f->param_count + i], idx)) {
          m->synth_level = saved_lvl;
          return 0;
        }
      }
    }
    m->synth_level = saved_lvl;
    return 1;
  }
  if (t->kind == VAL_QUOT && (t->op == OP_ADD_FITS || t->op == OP_MUL_FITS) &&
      (t->args[0]->kind != VAL_NAT || t->args[1]->kind != VAL_NAT ||
       !nat_fits(t->op == OP_ADD_FITS, t->args[0]->nat, t->args[1]->nat)))
    return 0;
  for (j = 0; j < p->branches; j++)
    if (val_is(x, p->points[j]) && x->argc == OP_ARITY[p->points[j]])
      return 1;
  return 0;
}

/* The ordinary constructors choose the unmarked section. Explicit
   realization admits both marks, including an unknown mark. The full
   index check is in rule_realize. No eliminator receives the mark. */
static const Value *realize(Machine *m, const Value *type, const Value *rep) {
  const Value *x;
  if (!quotient_type(m, type))
    return refuse_quotient(m, "no data presentation for this fiber");
  if (scrut_of(rep) == SCRUT_NEUTRAL)
    return make(m, VAL_STUCK, OP_SECOND, 0, 1, rep, NULL, NULL);
  if (!val_is(rep, OP_PAIR) || rep->argc != 2u)
    return refuse_quotient(m, "invalid cell representative");
  if (scrut_of(rep->args[0]) != SCRUT_NEUTRAL &&
      (rep->args[0]->kind != VAL_NAT || rep->args[0]->nat >= 2u))
    return refuse_quotient(m, "invalid cell mark");
  x = rep->args[1];
  if (scrut_of(x) == SCRUT_NEUTRAL)
    return x;
  if (visible_point(m, type, x))
    return x;
  if (m->diag->set)
    return NULL;
  return refuse_quotient(m, "unexpected observation for this presentation");
}
