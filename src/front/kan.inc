/* Position-indexed Kan operations. Included only by eval.c. */
static const Value *coe(Machine *, const Value *, const Value *, const Value *, const Value *);
static const Value *coe_phi(Machine *, const Value *, const Value *, const Value *, const Value *, const Value *);
static const Value *fill(Machine *, const Value *, const Value *, const Value *, const Value *, const Value *, const Value *);
static const Value *comp(Machine *, const Value *, const Value *, const Value *, const Value *, const Value *, const Value *);

static const Value *glue_coe(Machine *m, const Value *line, const Value *from, const Value *to, const Value *x, const Value *dim, const Value *generic, uint32_t skip);
static const Value *glue_fill(Machine *m, const Value *box);
static const Value *universe_fill(Machine *m, const Value *box, int at_cap);
static const Value *find_equiv_along(Machine *m);
static const Value *branch_at(Machine *m, const Value *line, const Value *key, uint32_t level, const Value *s, uint32_t skip);
static const Value *raw_glue_for(Machine *m, const Value *line, const Value *s, const Value *want_phi, uint32_t skip);

static const Value *empty_system(Machine *m) {
  return system_value(m, NULL, 0);
}

static const Value *part(Machine *m, const Value *x, int sigma, uint32_t field) {
  const Value *arg[1];
  if (sigma)
    return sigma_part(m, x, field);
  arg[0] = x;
  return x == NULL ? NULL : reduce_part(m, field ? OP_SECOND : OP_FIRST, arg, 1, OP_PAIR, field);
}

static const Value *box_value(Machine *m, const Value *ty, const Value *phi, const Value *sys,
                              const Value *base, const Value *from, const Value *to) {
  const Value *a[6];
  a[0] = ty;
  a[1] = phi;
  a[2] = sys;
  a[3] = base;
  a[4] = from;
  a[5] = to;
  return val_op(m, VAL_STUCK, OP_HFILL, 0, 0, a, 6);
}

/* Substitution into a neutral operation re-runs the rule on the new
   inputs. In particular an unknown family does not make transport the
   identity simply because its two endpoint types happen to agree. */
static const Value *stuck_coe(Machine *m, const Value *line, const Value *r, const Value *s, const Value *x) {
  const Value *a[4];
  a[0] = line;
  a[1] = r;
  a[2] = s;
  a[3] = x;
  return val_op(m, VAL_STUCK, OP_COE, 0, 0, a, 4);
}

static const Value *coe_part_phi(Machine *m, const Value *line, uint32_t field, const Value *r, const Value *s, const Value *const_phi, const Value *x) {
  const Value *p = kan_closure(m, VAL_PLAM, CLOS_LINE_PART, field, 1, line, NULL, NULL);
  return coe_phi(m, p, r, s, const_phi, x);
}

/* A field type lives under the parameters and all earlier fields.
   At each position use the parameters there and lift the prefix to
   that same position. Each nested lift decreases the field number
   and re-enters the metered Kan evaluator. */
static const Value *lift_field(Machine *m, const Value *line, const Value *r, const Value *s,
                               const Value *phi, const Value *x, const CtorInfo *ctor, uint32_t i) {
  uint32_t p = m->families[ctor->family].param_count;
  const Value *family = ctor->fields[i].recursive ? line :
    kan_closure_face(m, VAL_PLAM, NULL, phi, CLOS_CTOR_FIELD, i, 3, line, r, x, NULL);
  return coe_phi(m, family, r, s, phi, x->args[p + i]);
}

static const Value *field_at(Machine *m, const Value *k, const Value *s) {
  const Value *line = k->args[0], *r = k->args[1], *x = k->args[2];
  const CtorInfo *ctor = &m->ctors[x->inst];
  const FieldInfo *field = &ctor->fields[k->field];
  const Value *t = line_at(m, line, s);
  const Env *env = NULL;
  uint32_t j;
  if (t == NULL)
    return NULL;
  if (!val_is(t, OP_FAMILY) || t->inst != ctor->family ||
      t->argc != m->families[ctor->family].param_count)
    return refuse_quotient(m, "field transport changed data presentation");
  for (j = 0; j < t->argc; j++) {
    env = env_push(m, env, t->args[j]);
    if (env == NULL)
      return NULL;
  }
  for (j = 0; j < k->field; j++) {
    const Value *prior = field->dependent ? lift_field(m, line, r, s, k->face, x, ctor, j)
                                          : x->args[t->argc + j];
    env = env_push(m, env, prior);
    if (env == NULL)
      return NULL;
  }
  return eval_core(m, env, field->type);
}

static const Value *coe_ctor(Machine *m, const Value *line, const Value *r, const Value *s,
                             const Value *const_phi, const Value *x, const Value *head) {
  const CtorInfo *ctor;
  const Value *target;
  const Value **args;
  uint32_t i, p;
  if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count)
    return stuck_coe(m, line, r, s, x);
  ctor = &m->ctors[x->inst];
  p = m->families[head->inst].param_count;
  target = line_at(m, line, s);
  if (target == NULL)
    return NULL;
  if (!val_is(target, OP_FAMILY) || target->inst != head->inst || ctor->family != head->inst ||
      target->argc != p || x->argc < p || x->argc - p < ctor->field_count ||
      x->argc - p - ctor->field_count != ctor->interval_count)
    return stuck_coe(m, line, r, s, x);
  args = arena_alloc(m->arena, ((size_t)x->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (i = 0; i < p; i++)
    args[i] = target->args[i];
  for (i = 0; i < ctor->field_count; i++) {
    const FieldInfo *f = &ctor->fields[i];
    if (f->fun || f->path)
      return stuck_coe(m, line, r, s, x);
    args[p + i] = lift_field(m, line, r, s, const_phi, x, ctor, i);
    if (args[p + i] == NULL)
      return NULL;
  }
  for (i = p + ctor->field_count; i < x->argc; i++)
    args[i] = x->args[i];
  return val_ctor(m, x->inst, args, x->argc);
}

static const Value *coe_body(Machine *m, const Value *line, const Value *r, const Value *s, const Value *const_phi, const Value *x) {
  const Value *i, *a, *b, *p, *q;
  if (ival_equal(r, s) || line->tag == CLOS_CONST || (const_phi != NULL && ival_is_end(const_phi, 1)))
    return x;
  if (const_phi != NULL && ival_is_end(const_phi, 0))
    const_phi = NULL;
  i = fresh_ivar(m);
  a = line_at(m, line, i);
  if (a == NULL)
    return NULL;
  b = line_at(m, line, fresh_ivar(m));
  if (b == NULL)
    return NULL;
  /* Nested regularity checks must not capture the outer comparison's
     generic variables. Each descent uses a disjoint synthetic level band. */
  {
    uint32_t saved_lvl, conv_lvl;
    int same;
    if (!enter_synth_level(m, &saved_lvl, &conv_lvl))
      return NULL;
    same = conv_values(m, conv_lvl, a, b);
    m->synth_level = saved_lvl;
    if (same)
      return x;
  }
  if (m->diag->set)
    return NULL;
  if (a->kind == VAL_PI)
    return kan_closure_face(m, VAL_LAM, a->dom, const_phi, CLOS_TRANSP_PI, 0, 4, line, r, s, x);
  if (a->kind == VAL_SIGMA) {
    p = kan_closure(m, VAL_PLAM, CLOS_BIND_DOM, 0, 1, line, NULL, NULL);
    q = kan_closure_face(m, VAL_PLAM, NULL, const_phi, CLOS_BIND_COD, 0, 3, line, r, sigma_part(m, x, 0), NULL);
    p = coe_phi(m, p, r, s, const_phi, sigma_part(m, x, 0));
    q = coe_phi(m, q, r, s, const_phi, sigma_part(m, x, 1));
    return val_make(m, OP_PACK, 0, 2, p, q, NULL);
  }
  if (a->kind == VAL_PATHP)
    return kan_closure_face(m, VAL_PLAM, NULL, const_phi, CLOS_TRANSP_PATHP, 0, 4, line, r, s, x);
  if (val_is(a, OP_GLUE)) {
    const GlueRec *rec;
    uint32_t skip = 0;
    for (rec = a->glue; rec != NULL; rec = rec->next)
      skip++;
    return glue_coe(m, line, r, s, x, i, a, skip);
  }
  if (val_is(a, OP_PROD)) {
    p = coe_part_phi(m, line, 0, r, s, const_phi, part(m, x, 0, 0));
    q = coe_part_phi(m, line, 1, r, s, const_phi, part(m, x, 0, 1));
    return val_make(m, OP_PAIR, 0, 2, p, q, NULL);
  }
  if (val_is(a, OP_FAMILY))
    return coe_ctor(m, line, r, s, const_phi, x, a);
  if ((val_is(a, OP_OPTION) && val_is(x, OP_NONE)) || (val_is(a, OP_LIST) && val_is(x, OP_NIL)))
    return x;
  if ((val_is(a, OP_SUM) && (val_is(x, OP_INL) || val_is(x, OP_INR))) ||
      (val_is(a, OP_OPTION) && val_is(x, OP_SOME))) {
    p = coe_part_phi(m, line, val_is(x, OP_INR) ? 1u : 0u, r, s, const_phi, x->args[0]);
    return val_make(m, x->op, 0, 1, p, NULL, NULL);
  }
  if (val_is(a, OP_LIST) && val_is(x, OP_CONS)) {
    p = coe_part_phi(m, line, 0, r, s, const_phi, x->args[0]);
    q = coe_phi(m, line, r, s, const_phi, x->args[1]);
    return val_make(m, OP_CONS, 0, 2, p, q, NULL);
  }
  if (val_is(a, OP_FIN) && x->kind == VAL_NAT) {
    const Value *target = line_at(m, line, s);
    if (target == NULL)
      return NULL;
    if (val_is(target, OP_FIN) && target->args[0]->kind == VAL_NAT && x->nat < target->args[0]->nat)
      return x;
  }
  if ((val_is(a, OP_ADD_FITS) || val_is(a, OP_MUL_FITS)) && val_is(x, OP_FITS)) {
    const Value *target = line_at(m, line, s);
    if (target == NULL)
      return NULL;
    if (val_is(target, a->op) && target->args[0]->kind == VAL_NAT && target->args[1]->kind == VAL_NAT &&
        nat_fits(a->op == OP_ADD_FITS, target->args[0]->nat, target->args[1]->nat))
      return x;
  }
  return stuck_coe(m, line, r, s, x);
}

static const Value *coe_phi(Machine *m, const Value *line, const Value *r, const Value *s, const Value *const_phi, const Value *x) {
  const Value *result;
  if (line == NULL || r == NULL || s == NULL || x == NULL || !spend(m, 1) || !enter(m))
    return NULL;
  result = coe_body(m, line, r, s, const_phi, x);
  m->depth--;
  return result;
}

static const Value *coe(Machine *m, const Value *line, const Value *r, const Value *s, const Value *x) {
  return coe_phi(m, line, r, s, NULL, x);
}

const Value *val_transp(Machine *m, const Value *line, const Value *phi, const Value *base) {
  if (line == NULL || phi == NULL || base == NULL)
    return NULL;
  return coe_phi(m, line, val_iend(m, 0), val_iend(m, 1), phi, base);
}

/* The walls of dependent composition arrive at the target fiber
   before filling. On the lid their transports are identities. */
static const Value *comp(Machine *m, const Value *line, const Value *phi, const Value *sys,
                         const Value *base, const Value *r, const Value *s) {
  const Value *walls, *cap;
  uint32_t at;
  if (line == NULL || phi == NULL || sys == NULL || base == NULL || r == NULL || s == NULL)
    return NULL;
  if (ival_equal(r, s))
    return base;
  at = true_branch(m, sys);
  if (at < sys->argc)
    return line_at(m, sys->args[at], s);
  cap = coe(m, line, r, s, base);
  if (cap == NULL || ival_is_end(phi, 0))
    return cap;
  walls = sys_map(m, sys, CLOS_COMP_BRANCH, 0, 2, line, s, NULL);
  return fill(m, line_at(m, line, s), phi, walls, cap, r, s);
}

static const Value *part_fill(Machine *m, const Value *box, uint32_t field, const Value *to) {
  const Value *const *a = box->args;
  int sigma = a[0]->kind == VAL_SIGMA;
  const Value *ty = sigma ? a[0]->dom : a[0]->args[field];
  const Value *sys = sys_map(m, a[2], sigma ? CLOS_SYS_SIGMA : CLOS_SYS_ARG, field, 0, NULL, NULL, NULL);
  return fill(m, ty, a[1], sys, part(m, a[3], sigma, field), a[4], to);
}

static int core_uses_var(const Core *c, uint32_t idx, unsigned depth) {
  uint32_t i, next = idx;
  if (c == NULL)
    return 0;
  if (depth >= EVAL_DEPTH_LIMIT)
    return 1;
  if (c->kind == CORE_VAR)
    return c->index == idx;
  if (c->kind == CORE_LAM || c->kind == CORE_PI || core_sigma(c))
    next += c->group > 1u ? c->group : 1u;
  else if (c->kind == CORE_PLAM || c->kind == CORE_PATHP)
    next++;
  if (c->a != NULL && core_uses_var(c->a, idx, depth + 1u))
    return 1;
  if (c->b != NULL && core_uses_var(c->b, next, depth + 1u))
    return 1;
  for (i = 0; i < c->argc; i++)
    if (core_uses_var(c->args[i], idx, depth + 1u))
      return 1;
  return 0;
}

static int wall_syntactically_constant(const Value *br) {
  if (br == NULL)
    return 0;
  if (br->tag == CLOS_CONST)
    return 1;
  return br->tag == CLOS_CORE && br->body != NULL && !core_uses_var(br->body, 0, 0);
}

static int all_walls_syntactically_constant(const Value *sys) {
  uint32_t k;
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (!wall_syntactically_constant(sys->args[k + 1u]))
      return 0;
  return 1;
}

static int val_mentions_level(const Value *v, uint32_t lvl, unsigned depth) {
  uint32_t i, j;
  const GlueRec *g;
  if (v == NULL)
    return 0;
  if (depth >= 64u)
    return 1;
  for (g = v->glue; g != NULL; g = g->next)
    if (val_mentions_level(g->raw, lvl, depth + 1u))
      return 1;
  switch (v->kind) {
  case VAL_NAT:
  case VAL_UNIV:
    return 0;
  case VAL_VAR:
    return v->nat == lvl;
  case VAL_IVAL:
  case VAL_FACE:
    for (i = 0; i < v->conj_count; i++)
      for (j = 0; j < v->conj[i].count; j++)
        if (v->conj[i].lits[j] / 6u == lvl)
          return 1;
    return 0;
  case VAL_DVAL:
    return val_mentions_level(v->args[0], lvl, depth + 1u) ||
           val_mentions_level(v->args[1], lvl, depth + 1u);
  case VAL_APP:
  case VAL_PAPP:
    if (val_mentions_level(v->dom, lvl, depth + 1u) || val_mentions_level(v->arg, lvl, depth + 1u))
      return 1;
    for (i = 0; i < v->argc; i++)
      if (val_mentions_level(v->args[i], lvl, depth + 1u))
        return 1;
    return 0;
  case VAL_QUOT:
  case VAL_OP:
  case VAL_STUCK:
    for (i = 0; i < v->argc; i++)
      if (val_mentions_level(v->args[i], lvl, depth + 1u))
        return 1;
    return 0;
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP: {
    const Env *e;
    if (val_mentions_level(v->dom, lvl, depth + 1u) ||
        val_mentions_level(v->arg, lvl, depth + 1u) ||
        val_mentions_level(v->face, lvl, depth + 1u))
      return 1;
    for (i = 0; i < v->argc; i++)
      if (val_mentions_level(v->args[i], lvl, depth + 1u))
        return 1;
    for (e = v->env; e != NULL; e = e->next)
      if (val_mentions_level(e->value, lvl, depth + 1u))
        return 1;
    return 0;
  }
  }
  return 1;
}

static int all_walls_constant(Machine *m, const Value *sys) {
  uint32_t k;
  uint32_t j_lvl;
  const Value *j1;
  int ok = 1;
  if (m->in_const_check >= 2)
    return 0;
  j1 = fresh_ivar(m);
  if (j1 == NULL)
    return 0;
  j_lvl = j1->conj[0].lits[0] / 6u;
  m->in_const_check++;
  for (k = 0; k + 1u < sys->argc && ok; k += 2u) {
    const Value *key = sys->args[k];
    const Value *br = sys->args[k + 1u];
    const Value *v1;
    if (wall_syntactically_constant(br))
      continue;
    v1 = sys_branch_at(m, br, key, j1);
    if (v1 == NULL || val_mentions_level(v1, j_lvl, 0))
      ok = 0;
  }
  m->in_const_check--;
  return ok;
}

static const Value *fill_body(Machine *m, const Value *ty, const Value *phi, const Value *sys,
                              const Value *base, const Value *r, const Value *s) {
  const Value *box, *p, *q;
  uint32_t at;
  if (ty->kind == VAL_UNIV && ty->nat == 0) {
    int same = ival_equal(r, s);
    at = true_branch(m, sys);
    if (!same && ival_is_end(phi, 1) && at >= sys->argc)
      return internal(m, "a total box with no lid");
    if (ival_is_end(phi, 0))
      return base;
    box = box_value(m, ty, phi, sys, base, r, s);
    if (box == NULL)
      return NULL;
    if (find_equiv_along(m) != NULL)
      return universe_fill(m, box, same);
    if (m->diag->set)
      return NULL;
    if (same)
      return base;
    if (at < sys->argc)
      return line_at(m, sys->args[at], s);
    return box;
  }
  if (ival_equal(r, s) || ival_is_end(phi, 0))
    return base;
  at = true_branch(m, sys);
  if (at < sys->argc)
    return line_at(m, sys->args[at], s);
  if (ival_is_end(phi, 1))
    return internal(m, "a total box with no lid");
  if (sys->argc > 0 && all_walls_syntactically_constant(sys))
    return base;
  box = box_value(m, ty, phi, sys, base, r, s);
  if (box == NULL)
    return NULL;
  if (ty->kind == VAL_PI)
    return kan_closure_at(m, VAL_LAM, ty->dom, CLOS_HCOMP_PI, 0, 1, box, NULL, NULL, NULL);
  if (ty->kind == VAL_PATHP)
    return kan_closure(m, VAL_PLAM, CLOS_HCOMP_PATHP, 0, 1, box, NULL, NULL);
  if (ty->kind == VAL_SIGMA) {
    const Value *line = kan_closure(m, VAL_PLAM, CLOS_SIGMA_FILL_COD, 0, 1, box, NULL, NULL);
    const Value *walls = sys_map(m, sys, CLOS_SYS_SIGMA, 1, 0, NULL, NULL, NULL);
    p = part_fill(m, box, 0, s);
    q = comp(m, line, phi, walls, sigma_part(m, base, 1), r, s);
    return val_make(m, OP_PACK, 0, 2, p, q, NULL);
  }
  if (val_is(ty, OP_PROD)) {
    p = part_fill(m, box, 0, s);
    q = part_fill(m, box, 1, s);
    return val_make(m, OP_PAIR, 0, 2, p, q, NULL);
  }
  if (val_is(ty, OP_GLUE))
    return glue_fill(m, box);
  if (sys->argc > 0 && all_walls_constant(m, sys))
    return base;
  if (m->diag->set)
    return NULL;
  if (hit_type(m, ty) && ival_is_end(r, 0) && ival_is_end(s, 1))
    return hcomp_formal(m, ty, phi, sys, base);
  return box;
}

static const Value *fill(Machine *m, const Value *ty, const Value *phi, const Value *sys,
                         const Value *base, const Value *r, const Value *s) {
  const Value *result;
  if (ty == NULL || phi == NULL || sys == NULL || base == NULL || r == NULL || s == NULL ||
      !spend(m, 1) || !enter(m))
    return NULL;
  result = fill_body(m, ty, phi, sys, base, r, s);
  m->depth--;
  return result;
}

static const Value *hcomp(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  return fill(m, ty, phi, sys, base, val_iend(m, 0), val_iend(m, 1));
}

static const Value *point(Machine *m, const Value *ty, const Value *p, const Value *j) {
  if (ty == NULL || p == NULL || j == NULL)
    return NULL;
  if (ty->kind != VAL_PATHP)
    return internal(m, "a non-path in a path box");
  return path_apply(m, p, j, ty->args[0], ty->args[1]);
}

/* A path filler has two additional walls. In the dependent case each
   is the corresponding endpoint of the path family at the tube index. */
static const Value *path_fill(Machine *m, const Value *box, const Value *j) {
  const Value *const *a = box->args;
  const Value *sys = sys_map(m, a[2], CLOS_SYS_PAPP, 0, 2, a[0], j, NULL);
  const Value *phi = a[1];
  uint32_t k;
  for (k = 0; k < 2u; k++) {
    const Value *key = end_face(m, j, k != 0);
    phi = face_join(m, phi, key);
    sys = sys_add(m, sys, key, constant_line(m, a[0]->args[k]));
  }
  return fill(m, closure_apply(m, a[0], j), phi, sys, point(m, a[0], a[3], j), a[4], a[5]);
}

static const Value *path_coe(Machine *m, const Value *const *a, const Value *const_phi, const Value *j) {
  const Value *line = kan_closure(m, VAL_PLAM, CLOS_PATHP_LINE, 0, 2, a[0], j, NULL);
  const Value *sys = empty_system(m);
  const Value *phi = val_iend(m, 0);
  const Value *src = line_at(m, a[0], a[1]);
  const Value *base = point(m, src, a[3], j);
  uint32_t k;
  if (const_phi != NULL && !ival_is_end(const_phi, 0)) {
    const Value *pf = face_norm(m, const_phi);
    if (pf == NULL)
      return NULL;
    phi = face_join(m, phi, pf);
    sys = sys_add(m, sys, pf, constant_line(m, base));
  }
  for (k = 0; k < 2u; k++) {
    const Value *key = end_face(m, j, k != 0);
    phi = face_join(m, phi, key);
    sys = sys_add(m, sys, key, kan_closure(m, VAL_PLAM, CLOS_PATHP_END, k, 1, a[0], NULL, NULL));
  }
  return comp(m, line, phi, sys, base, a[1], a[2]);
}

/* Move an argument from the target back to the source. The result
   travels forward in the family of codomains along that same lift. */
static const Value *pi_coe(Machine *m, const Value *const *a, const Value *const_phi, const Value *y) {
  const Value *dom = kan_closure(m, VAL_PLAM, CLOS_BIND_DOM, 0, 1, a[0], NULL, NULL);
  const Value *cod = kan_closure_face(m, VAL_PLAM, NULL, const_phi, CLOS_BIND_COD, 0, 3, a[0], a[2], y, NULL);
  const Value *x = coe_phi(m, dom, a[2], a[1], const_phi, y);
  return coe_phi(m, cod, a[1], a[2], const_phi, apply_value(m, a[3], x));
}

static const Value *pi_fill(Machine *m, const Value *box, const Value *x) {
  const Value *const *a = box->args;
  const Value *sys = sys_map(m, a[2], CLOS_SYS_APP, 0, 1, x, NULL, NULL);
  return fill(m, closure_apply(m, a[0], x), a[1], sys, apply_value(m, a[3], x), a[4], a[5]);
}

/* Glue reductions keep their unreduced presentation in outermost-to-innermost
   stack order. SKIP skips outer Glue reductions that already fired at generic
   i, and WANT_PHI ensures we never fall through to a face-mismatched GlueRec. */
static const Value *raw_glue_for(Machine *m, const Value *line, const Value *s, const Value *want_phi, uint32_t skip) {
  const GlueRec *rec;
  const Value *t = line_at(m, line, s);
  uint32_t seen = 0;
  if (t == NULL)
    return NULL;
  for (rec = t->glue; rec != NULL; rec = rec->next) {
    if (seen < skip) {
      seen++;
      continue;
    }
    if (want_phi == NULL || ival_equal(rec->raw->args[1], want_phi))
      return rec->raw;
    break;
  }
  if (val_is(t, OP_GLUE) && (want_phi == NULL || ival_equal(t->args[1], want_phi)))
    return t;
  if (want_phi != NULL && ival_is_end(want_phi, 0)) {
    const Value *args[3];
    args[0] = t;
    args[1] = want_phi;
    args[2] = empty_system(m);
    return glue_op(m, VAL_OP, OP_GLUE, args, 3, 1);
  }
  return NULL;
}

/* Substitute in a face. A zero test uses the zero face of s. */
static const Value *face_subst(Machine *m, const Value *key, uint32_t level, const Value *s) {
  const Value *out = val_iend(m, 0);
  uint32_t i, j;
  for (i = 0; i < key->conj_count && out != NULL; i++) {
    const IConj *c = &key->conj[i];
    const Value *term = val_iend(m, 1);
    for (j = 0; j < c->count && term != NULL; j++) {
      uint32_t lit = c->lits[j];
      const Value *test = lit / 6u == level ? end_face(m, s, !(lit & 1u)) : ival_lit(m, lit);
      term = face_meet(m, term, test);
    }
    out = face_join(m, out, term);
  }
  return out;
}

static const Value *branch_in_sys(Machine *m, const Value *sys, const Value *want) {
  uint32_t k;
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (ival_equal(sys->args[k], want))
      return sys_branch_at(m, sys->args[k + 1u], want->conj_count == 1u ? want : sys->args[k], val_iend(m, 1));
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (face_implies(m, want, sys->args[k]))
      return sys_branch_at(m, sys->args[k + 1u], want->conj_count == 1u ? want : sys->args[k], val_iend(m, 1));
  return NULL;
}

static const Value *branch_at(Machine *m, const Value *line, const Value *key, uint32_t level, const Value *s, uint32_t skip) {
  const GlueRec *rec;
  const Value *t = line_at(m, line, s);
  const Value *want = face_subst(m, key, level, s);
  const Value *found;
  uint32_t seen = 0;
  if (t == NULL || want == NULL)
    return NULL;
  for (rec = t->glue; rec != NULL; rec = rec->next) {
    if (seen < skip) {
      seen++;
      continue;
    }
    found = branch_in_sys(m, rec->raw->args[2], want);
    if (found != NULL || m->diag->set)
      return found;
    break;
  }
  if (val_is(t, OP_GLUE)) {
    found = branch_in_sys(m, t->args[2], want);
    if (found != NULL || m->diag->set)
      return found;
  }
  return internal(m, "a missing Glue branch along a stable face");
}

static const Value *glue_element(Machine *m, const Value *phi, const Value *sys, const Value *x) {
  const Value *args[3];
  if (phi == NULL || sys == NULL || x == NULL)
    return NULL;
  args[0] = phi;
  args[1] = sys;
  args[2] = x;
  return reduce_glue_elem(m, args, 3);
}

static const Value *sys_restrict_face(Machine *m, const Value *sys, const Value *key) {
  const Value **args;
  uint32_t k;
  if (sys == NULL || key == NULL)
    return NULL;
  args = arena_alloc(m->arena, ((size_t)sys->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k + 1u < sys->argc; k += 2u) {
    args[k] = face_meet(m, sys->args[k], key);
    if (args[k] == NULL)
      return NULL;
    args[k + 1u] = sys->args[k + 1u];
  }
  return system_value(m, args, sys->argc);
}

static const Value *glue_part_fill(Machine *m, const Value *box, const Value *key, const Value *t, const Value *s) {
  const Value *const *a = box->args;
  const Value *phi = face_meet(m, a[1], key);
  const Value *restricted = sys_restrict_face(m, a[2], key);
  const Value *sys = sys_map(m, restricted, CLOS_SYS_RESTRICT, 0, 1, key, NULL, NULL);
  return fill(m, t, phi, sys, glue_restrict_deep(m, a[3], key), a[4], s);
}

/* First fill in each partial type. Its image under the equivalence
   supplies an additional wall in the base type. */
static const Value *glue_fill(Machine *m, const Value *box) {
  const Value *const *a = box->args;
  const Value *g = a[0];
  const Value *gs = g->args[2];
  const Value *walls = sys_map(m, a[2], CLOS_SYS_UNGLUE, 0, 1, g, NULL, NULL);
  const Value *parts = empty_system(m);
  const Value *base;
  uint32_t k;
  for (k = 0; k + 1u < gs->argc; k += 2u) {
    const Value *key = gs->args[k];
    const Value *b = sys_branch_at(m, gs->args[k + 1u], key, val_iend(m, 1));
    const Value *t = sigma_part(m, b, 0);
    const Value *f = sigma_part(m, sigma_part(m, b, 1), 0);
    const Value *part_end = glue_part_fill(m, box, key, t, a[5]);
    if (part_end == NULL || f == NULL)
      return NULL;
    parts = sys_add(m, parts, key, constant_line(m, part_end));
    walls = sys_add(m, walls, key, kan_closure4(m, VAL_PLAM, CLOS_GLUE_HFILL, 0, 4, box, key, t, f));
  }
  base = fill(m, g->args[0], face_join(m, a[1], g->args[1]), walls, unglue_value(m, g, a[3]), a[4], a[5]);
  return glue_element(m, g->args[1], parts, base);
}

/* A lift at a target branch extends the prescribed partial lifts by
   contraction of the checked fiber. With no persistent face the lift
   is its center, which computes the inverse map. */
static const Value *extend_fiber(Machine *m, const Value *branch, const Value *base_ty,
                                 const Value *y, const Value *key, const Value *stable, const Value *lifts) {
  const Value *e = sigma_part(m, branch, 1);
  const Value *f = sigma_part(m, e, 0);
  const Value *contraction = apply_value(m, sigma_part(m, e, 1), y);
  const Value *center = sigma_part(m, contraction, 0);
  const Value *r_stable = face_meet(m, stable, key);
  const Value *contr, *walls, *fiber;
  uint32_t k;
  if (center == NULL || r_stable == NULL || lifts == NULL)
    return NULL;
  if (ival_is_end(r_stable, 0))
    return center;
  contr = sigma_part(m, contraction, 1);
  walls = empty_system(m);
  for (k = 0; k + 1u < lifts->argc; k += 2u) {
    const Value *lk = face_meet(m, lifts->args[k], key);
    const Value *u, *z, *tube;
    if (lk == NULL)
      return NULL;
    if (ival_is_end(lk, 0))
      continue;
    u = glue_restrict_deep(m, sys_branch_at(m, lifts->args[k + 1u], lk, val_iend(m, 1)), key);
    z = val_make(m, OP_PACK, 0, 2, u, constant_line(m, y), NULL);
    tube = kan_closure(m, VAL_PLAM, CLOS_CONTR_AT, 0, 3, contr, z, center);
    walls = sys_add(m, walls, lk, tube);
  }
  fiber = fiber_type(m, sigma_part(m, branch, 0), base_ty, f, y);
  return hcomp(m, fiber, r_stable, walls, center);
}

/* Only a face independent of the varying position supplies a tube
   throughout transport. At the target the fiber paths point from f t
   to y. Fill that box from 1 to 0, leaving the positions unchanged. */
static const Value *glue_coe(Machine *m, const Value *line, const Value *from, const Value *to,
                             const Value *x, const Value *dim, const Value *generic, uint32_t skip) {
  uint32_t level = dim->conj[0].lits[0] / 6u;
  const Value *phi0 = face_subst(m, generic->args[1], level, from);
  const Value *phi1 = face_subst(m, generic->args[1], level, to);
  const Value *g0 = phi0 == NULL ? NULL : raw_glue_for(m, line, from, phi0, skip);
  const Value *g1 = phi1 == NULL ? NULL : raw_glue_for(m, line, to, phi1, skip);
  const Value *skip_val = val_nat(m, skip);
  const Value *gs = generic->args[2];
  const Value *stable = val_iend(m, 0);
  const Value *walls = empty_system(m);
  const Value *lifts = empty_system(m);
  const Value *parts = empty_system(m);
  const Value *corrections = empty_system(m);
  const Value *base, *y, *target, *fixed;
  uint32_t k;
  if (g0 == NULL || g1 == NULL || skip_val == NULL)
    return m->diag->set ? NULL : stuck_coe(m, line, from, to, x);
  for (k = 0; k + 1u < gs->argc; k += 2u) {
    const Value *key = gs->args[k];
    const Value *delta = ival_forall(m, key, level);
    const Value *u, *t, *v, *tube;
    if (delta == NULL)
      return NULL;
    if (ival_is_end(delta, 0))
      continue;
    stable = face_join(m, stable, delta);
    u = glue_restrict_deep(m, x, delta);
    t = kan_closure(m, VAL_PLAM, CLOS_GLUE_T, level, 3, line, key, skip_val);
    v = coe(m, t, from, to, u);
    tube = kan_closure(m, VAL_PLAM, CLOS_GLUE_FILL, level, 3, t, from, u);
    if (v == NULL || tube == NULL)
      return NULL;
    walls = sys_add(m, walls, delta, tube);
    lifts = sys_add(m, lifts, delta, constant_line(m, v));
  }
  base = kan_closure(m, VAL_PLAM, CLOS_GLUE_BASE, level, 3, line, generic->args[1], skip_val);
  y = comp(m, base, stable, walls, unglue_value(m, g0, x), from, to);
  if (y == NULL || ival_is_end(g1->args[1], 0))
    return y;
  target = g1->args[2];
  for (k = 0; k + 1u < target->argc; k += 2u) {
    const Value *key = target->args[k];
    if (ival_is_end(key, 1)) {
      const Value *b = sys_branch_at(m, target->args[k + 1u], key, val_iend(m, 1));
      const Value *ext = extend_fiber(m, b, g1->args[0], y, key, stable, lifts);
      return sigma_part(m, ext, 0);
    }
  }
  for (k = 0; k + 1u < target->argc; k += 2u) {
    const Value *key = target->args[k];
    const Value *b = sys_branch_at(m, target->args[k + 1u], key, val_iend(m, 1));
    const Value *ext = extend_fiber(m, b, g1->args[0], y, key, stable, lifts);
    const Value *u = sigma_part(m, ext, 0);
    const Value *f, *tube;
    if (u == NULL)
      return NULL;
    f = sigma_part(m, sigma_part(m, b, 1), 0);
    tube = kan_closure(m, VAL_PLAM, CLOS_BOUND_PATH, 0, 3, sigma_part(m, ext, 1), apply_value(m, f, u), y);
    parts = sys_add(m, parts, key, constant_line(m, u));
    corrections = sys_add(m, corrections, key, tube);
  }
  fixed = fill(m, g1->args[0], g1->args[1], corrections, y, val_iend(m, 1), val_iend(m, 0));
  return glue_element(m, g1->args[1], parts, fixed);
}

static const Value *find_equiv_along(Machine *m) {
  uint32_t i;
  for (i = 0; i < m->def_count; i++)
    if (m->defs[i].name != NULL && strcmp(m->defs[i].name, "equivAlong") == 0 &&
        m->defs[i].body != NULL)
      return def_value(m, i);
  return NULL;
}

/* In the small universe a tube of types gives an equivalence from its
   lid to its cap. The checked library derives it from two transports and
   their cancellations. When AT_CAP holds (r == s), return a fresh copy
   of base preserving definitional equality while recording the Glue
   presentation on top of all existing GlueRecs of base. */
static const Value *universe_fill(Machine *m, const Value *box, int at_cap) {
  const Value *const *a = box->args;
  const Value *along = find_equiv_along(m);
  const Value *sys = empty_system(m);
  const Value *args[3];
  uint32_t i;
  if (along == NULL)
    return m->diag->set ? NULL : box;
  for (i = 0; i + 1u < a[2]->argc; i += 2u) {
    const Value *face = a[2]->args[i];
    const Value *wall = a[2]->args[i + 1u];
    const Value *dim = val_make(m, OP_INTERVAL, 0, 0, NULL, NULL, NULL);
    const Value *family = dim == NULL ? NULL : kan_closure_face(m, VAL_LAM, dim, face, CLOS_EQUIV_LINE, 0, 1, wall, NULL, NULL, NULL);
    const Value *e = apply_value(m, apply_value(m, apply_value(m, along, family), a[5]), a[4]);
    const Value *b = val_make(m, OP_PACK, 0, 2, sys_branch_at(m, wall, face, a[5]), e, NULL);
    if (b == NULL)
      return NULL;
    sys = sys_add(m, sys, face, constant_line(m, b));
  }
  if (sys == NULL)
    return NULL;
  args[0] = a[3];
  args[1] = a[1];
  args[2] = sys;
  if (!at_cap)
    return reduce_glue(m, args, 3);
  {
    const Value *raw = glue_op(m, VAL_OP, OP_GLUE, args, 3, 1);
    Value *out = arena_alloc(m->arena, sizeof *out);
    GlueRec *rec = arena_alloc(m->arena, sizeof *rec);
    if (raw == NULL || out == NULL || rec == NULL)
      return raw == NULL ? NULL : oom(m);
    *out = *a[3];
    rec->raw = raw;
    rec->next = a[3]->glue;
    out->glue = rec;
    return out;
  }
}

static const Value *restrict_fold_pack(Machine *m, const Value *pack, const Value *face) {
  const Value **args = NULL;
  uint32_t i, j;
  if (pack == NULL || face == NULL || face->conj_count != 1u || face->conj[0].count == 0u || pack->argc < 2u)
    return pack;
  for (i = 0; i + 1u < pack->argc; i++) {
    const Value *sub = restrict_val(m, pack->args[i], face);
    if (sub == NULL)
      return NULL;
    if (args == NULL && sub != pack->args[i]) {
      args = arena_alloc(m->arena, (size_t)pack->argc * sizeof *args);
      if (args == NULL)
        return oom(m);
      for (j = 0; j < i; j++)
        args[j] = pack->args[j];
    }
    if (args != NULL)
      args[i] = sub;
  }
  if (args == NULL)
    return pack;
  args[pack->argc - 1u] = pack->args[pack->argc - 1u];
  return val_op(m, VAL_STUCK, pack->op, pack->inst, pack->field, args, pack->argc);
}

static const Value *fold_at(Machine *m, uint32_t family, const Value *pack, const Value *x) {
  if (pack == NULL || x == NULL || pack->argc < 2u)
    return NULL;
  if (pack->op == OP_ELIM)
    return elim_at(m, family, pack->args, pack->argc, x);
  return fold_family(m, family, pack->args, pack->argc - 2u, x);
}

static const Value *kan_body_on(Machine *m, const Value *k, const Value *eff, const Value *r) {
  const Value *const *a = k->args;
  const Value *t, *v, *p;
  switch (k->tag) {
  case CLOS_CORE:
    return internal(m, "a core closure in a Kan rule");
  case CLOS_CONST:
    return restrict_val(m, a[0], eff);
  case CLOS_LINE_PART:
    t = line_at(m, a[0], r);
    return t != NULL && k->field < t->argc ? t->args[k->field] : internal(m, "a missing type component");
  case CLOS_CTOR_FIELD:
    return field_at(m, k, r);
  case CLOS_BIND_DOM:
    t = line_at(m, a[0], r);
    return t == NULL ? NULL : t->dom;
  case CLOS_BIND_COD:
    t = line_at(m, a[0], r);
    v = kan_closure(m, VAL_PLAM, CLOS_BIND_DOM, 0, 1, a[0], NULL, NULL);
    return closure_apply(m, t, coe_phi(m, v, a[1], r, k->face, a[2]));
  case CLOS_TRANSP_PI:
    return pi_coe(m, a, k->face, r);
  case CLOS_SYS_APP:
    return apply_value(m, sys_branch_at(m, a[0], eff, r), restrict_val(m, a[1], eff));
  case CLOS_SYS_PAPP:
    return point(m, restrict_val(m, a[1], eff), sys_branch_at(m, a[0], eff, r), restrict_val(m, a[2], eff));
  case CLOS_SYS_SIGMA:
  case CLOS_SYS_ARG:
    return part(m, sys_branch_at(m, a[0], eff, r), k->tag == CLOS_SYS_SIGMA, k->field);
  case CLOS_COMP_BRANCH:
    return coe(m, restrict_val(m, a[1], eff), r, restrict_val(m, a[2], eff), sys_branch_at(m, a[0], eff, r));
  case CLOS_HCOMP_PI:
    return pi_fill(m, a[0], r);
  case CLOS_HCOMP_PATHP:
    return path_fill(m, a[0], r);
  case CLOS_SIGMA_FILL_COD:
    return closure_apply(m, a[0]->args[0], part_fill(m, a[0], 0, r));
  case CLOS_TRANSP_PATHP:
    return path_coe(m, a, k->face, r);
  case CLOS_PATHP_LINE:
    return closure_apply(m, line_at(m, a[0], r), a[1]);
  case CLOS_PATHP_END:
    t = line_at(m, a[0], r);
    return t != NULL && t->kind == VAL_PATHP && k->field < 2u ? t->args[k->field] :
        internal(m, "a missing path endpoint");
  case CLOS_SYS_FOLD:
    return fold_at(m, k->field, restrict_fold_pack(m, a[1], eff), sys_branch_at(m, a[0], eff, r));
  case CLOS_FOLD_PATH:
    return fold_at(m, k->field, a[3], path_apply(m, a[0], r, a[1], a[2]));
  case CLOS_FOLD_FACE:
    return fold_at(m, k->field, a[2], ctor_at2(m, a[0], a[1], r));
  case CLOS_GLUE_BASE:
    t = raw_glue_for(m, a[0], r, face_subst(m, a[1], k->field, r), (uint32_t)a[2]->nat);
    return t == NULL ? NULL : t->args[0];
  case CLOS_GLUE_T:
    return sigma_part(m, branch_at(m, a[0], a[1], k->field, r, (uint32_t)a[2]->nat), 0);
  case CLOS_GLUE_FILL:
    v = coe(m, a[0], a[1], r, a[2]);
    p = branch_at(m, a[0]->args[0], a[0]->args[1], k->field, r, (uint32_t)a[0]->args[2]->nat);
    return apply_value(m, sigma_part(m, sigma_part(m, p, 1), 0), v);
  case CLOS_CONTR_AT:
    return path_apply(m, apply_value(m, a[0], a[1]), r, a[2], a[1]);
  case CLOS_SYS_UNGLUE:
    t = restrict_val(m, a[1], eff);
    if (t != NULL && t->glue != NULL)
      t = t->glue->raw;
    return unglue_value(m, t, sys_branch_at(m, a[0], eff, r));
  case CLOS_GLUE_HFILL:
    return apply_value(m, a[3], glue_part_fill(m, a[0], a[1], a[2], r));
  case CLOS_SYS_RESTRICT:
    return glue_restrict_deep(m, sys_branch_at(m, a[0], eff, r), restrict_val(m, a[1], eff));
  case CLOS_EQUIV_LINE:
    return sys_branch_at(m, a[0], eff, r);
  case CLOS_BOUND_PATH:
    return path_apply(m, a[0], r, a[1], a[2]);
  }
  return internal(m, "an invalid Kan closure");
}

static const Value *kan_apply_on(Machine *m, const Value *k, const Value *eff, const Value *r) {
  const Value *out;
  if (!spend(m, 1) || !enter(m))
    return NULL;
  out = kan_body_on(m, k, eff, r);
  m->depth--;
  if (out == NULL && !m->diag->set)
    return internal(m, "an undefined Kan component");
  return out;
}

static const Value *kan_apply(Machine *m, const Value *k, const Value *r) {
  return kan_apply_on(m, k, k->face, r);
}
