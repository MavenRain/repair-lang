/* Store format 1. All sizes, indices and labels use big-endian bytes.
   See docs/STORE.md. No native struct or pointer is part of the format. */
#include "store/internal.h"

typedef struct {
  Graph *g;
  unsigned self, edge;
  unsigned char *data;
  uint32_t size, cap;
  const char *locals[TERM_SCOPE];
} Writer;

typedef struct {
  Graph *g;
  unsigned self;
  const unsigned char *p;
  uint32_t left;
} Reader;

enum {
  W_ATOM = 1, W_WORD, W_APP, W_LAM, W_PI, W_SIGMA, W_UNIV, W_PAPP,
  W_MEET, W_JOIN, W_SYSTEM, W_BRANCH, W_LOCAL, W_GLOBAL, W_GLUE_TUBE
};

int same_blob(Blob a, Blob b) {
  return a.size == b.size && (!a.size || memcmp(a.data, b.data, a.size) == 0);
}

int by_name(const Graph *g, const char *name) {
  unsigned i;
  for (i = 0; i < g->count; i++)
    if (strcmp(g->items[i].decl.name, name) == 0) return (int)i;
  return -1;
}

int by_hash(const Graph *g, unsigned limit, const char *key) {
  unsigned i;
  for (i = 0; i < limit; i++)
    if (strcmp(g->items[i].object.key.tag, key) == 0) return (int)i;
  return -1;
}

static int too_large(Writer *w) {
  return problem(w->g->store, "STORE_LIMIT", w->g->machine.def, "term exceeds the store bounds");
}

static int emit(Writer *w, const void *p, size_t n) {
  if (n > TERM_BYTES - w->size) return too_large(w);
  if (n > w->cap - w->size) {
    uint32_t cap = w->cap ? w->cap : 128u;
    unsigned char *buf;
    while (cap < w->size + n) cap *= 2;
    buf = arena_alloc(&w->g->store->arena, cap);
    if (!buf) return problem(w->g->store, "OOM", w->g->machine.def, "no space for a checked term");
    if (w->size) memcpy(buf, w->data, w->size);
    w->data = buf;
    w->cap = cap;
  }
  if (n) memcpy(w->data + w->size, p, n);
  w->size += (uint32_t)n;
  return 1;
}

static int byte(Writer *w, unsigned n) {
  unsigned char b = (unsigned char)n;
  return n <= 255 ? emit(w, &b, 1) : too_large(w);
}

static void big_endian(unsigned char *b, uint32_t n) {
  b[0] = (unsigned char)(n >> 24);
  b[1] = (unsigned char)(n >> 16);
  b[2] = (unsigned char)(n >> 8);
  b[3] = (unsigned char)n;
}

static int number(Writer *w, uint32_t n) {
  unsigned char b[4];
  big_endian(b, n);
  return emit(w, b, 4);
}

static int word(Writer *w, uint64_t n) {
  return number(w, (uint32_t)(n >> 32)) && number(w, (uint32_t)n);
}

static int atom(Writer *w, const char *s) {
  size_t n = s ? strlen(s) : 0;
  return n && n <= NAME_LIMIT ? byte(w, (unsigned)n) && emit(w, s, n) : too_large(w);
}

static int finish(Writer *w, Blob *result) {
  if (w->size > GRAPH_BYTES - w->g->bytes) return too_large(w);
  w->g->bytes += w->size;
  result->data = w->data;
  result->size = w->size;
  w->size = w->cap = 0;
  w->data = NULL;
  return 1;
}

/* Name resolution has the same local-first order as var_core. A symbol
   left after local and program lookup belongs to the sealed kernel. */
static int ref(Writer *w, unsigned index) {
  const char *key;
  int first;
  if (index >= w->self) return too_large(w);
  key = w->g->items[index].object.key.tag;
  first = by_hash(w->g, w->self, key);
  if (first < 0 || !valid_hash(key)) return too_large(w);
  if (w->edge) w->g->refs[w->self][first] |= (unsigned char)w->edge;
  return emit(w, key, HASH_CHARS);
}

/* Glue A phi tube and glue tube require the anonymous binder. Its name
   is a syntax marker. It does not shadow an outer binding named _. */
static int glue_argument(const Term *function, const Term *argument) {
  if (argument->kind != TERM_LAM || argument->name_count != 1 ||
      strcmp(argument->name, "_") || argument->right->kind != TERM_SYSTEM) return 0;
  if (function->kind == TERM_VAR) return !strcmp(function->name, "glue");
  if (function->kind != TERM_APP || function->left->kind != TERM_APP) return 0;
  function = function->left->left;
  return function->kind == TERM_VAR && !strcmp(function->name, "Glue");
}

static int resolved(Writer *w, const Term *t, unsigned level, unsigned depth) {
  unsigned i, n;
  int slot;
  if (!t || depth >= TERM_DEPTH) return too_large(w);
  switch (t->kind) {
  case TERM_VAR:
    for (i = 0; i < level; i++) {
      const char *name = w->locals[level - 1 - i];
      if (name && strcmp(name, t->name) == 0)
        return byte(w, W_LOCAL) && number(w, i);
    }
    slot = by_name(w->g, t->name);
    if (slot >= 0 && (unsigned)slot < w->self)
      return byte(w, W_GLOBAL) && ref(w, (unsigned)slot);
    return byte(w, W_ATOM) && atom(w, t->name);
  case TERM_NAT: case TERM_UNIV:
    return byte(w, t->kind == TERM_NAT ? W_WORD : W_UNIV) && word(w, t->nat);
  case TERM_LAM: case TERM_PI: case TERM_SIGMA:
    if (t->name_count > TERM_SCOPE - level || level == TERM_SCOPE) return too_large(w);
    n = (unsigned)t->name_count;
    if (!byte(w, t->kind == TERM_LAM ? W_LAM : t->kind == TERM_PI ? W_PI : W_SIGMA) ||
        !number(w, n) || !byte(w, t->left != NULL)) return 0;
    if (t->left && !resolved(w, t->left, level, depth + 1)) return 0;
    if (!n) w->locals[level] = NULL;
    /* Check source restrictions before erasing the binder spelling.
       Otherwise a forbidden shadow could look like a reusable term. */
    for (i = 0; i < n; i++) {
      if (!check_binder_name(&w->g->store->diag, w->g->machine.def, t->names[i])) return 0;
      w->locals[level + i] = t->names[i];
    }
    return resolved(w, t->right, level + (n ? n : 1), depth + 1);
  case TERM_SYSTEM:
    if (!byte(w, W_SYSTEM)) return 0;
    for (i = 0; t && t->left; i++, t = t->right) {
      if (i >= FACE_LIMIT) return too_large(w);
      if (!byte(w, 1) || !resolved(w, t->left, level, depth + 1)) return 0;
    }
    return byte(w, 0);
  case TERM_BRANCH: {
    /* system_branches checks the key before pushing the tube dimension. */
    const char *binder;
    if (!level) return too_large(w);
    binder = w->locals[level - 1];
    if (!byte(w, W_BRANCH) || !resolved(w, t->left, level - 1, depth + 1)) return 0;
    w->locals[level - 1] = binder;
    return resolved(w, t->right, level, depth + 1);
  }
  case TERM_APP:
    if (!byte(w, W_APP) || !resolved(w, t->left, level, depth + 1)) return 0;
    if (!glue_argument(t->left, t->right)) return resolved(w, t->right, level, depth + 1);
    if (level >= TERM_SCOPE) return too_large(w);
    t = t->right;
    if (!byte(w, W_GLUE_TUBE) || !number(w, 1) || !byte(w, t->left != NULL)) return 0;
    if (t->left && !resolved(w, t->left, level, depth + 2)) return 0;
    w->locals[level] = NULL;
    return resolved(w, t->right, level + 1, depth + 2);
  case TERM_PAPP: case TERM_IMEET: case TERM_IJOIN:
    if (!byte(w, t->kind == TERM_PAPP ? W_PAPP : t->kind == TERM_IMEET ? W_MEET : W_JOIN)) return 0;
    return resolved(w, t->left, level, depth + 1) && resolved(w, t->right, level, depth + 1);
  }
  return too_large(w);
}

/* Before checking a change, refer to the old hash at each slot. A separate
   dependency walk invalidates references to changed inputs. */
int compare_input(Graph *g, unsigned i, const Graph *old, int *type_same, int *body_same) {
  Writer w;
  const Binding *b = &g->items[i];
  const Object *o = &old->items[i].object;
  Blob v;
  uint32_t saved = g->bytes;
  memset(&w, 0, sizeof w);
  w.g = g;
  w.self = i;
  if (!resolved(&w, b->decl.type, 0, 0) || !finish(&w, &v)) return 0;
  *type_same = same_blob(o->type, v);
  if (!resolved(&w, b->decl.body, 0, 0) || !finish(&w, &v)) return 0;
  *body_same = same_blob(o->body, v);
  g->bytes = saved;
  return 1;
}

static int take(Reader *r, unsigned n, const unsigned char **out) {
  if (n > r->left) return 0;
  *out = r->p;
  r->p += n;
  r->left -= n;
  return 1;
}

static unsigned octet(Reader *r) {
  const unsigned char *p;
  return take(r, 1, &p) ? *p : 256u;
}

static int get_number(Reader *r, uint32_t *x) {
  const unsigned char *b;
  if (!take(r, 4, &b)) return 0;
  *x = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
  return 1;
}

static Term *node(Reader *r, TermKind kind) {
  Term *t = arena_alloc(&r->g->store->arena, sizeof *t);
  if (t) {
    t->kind = kind;
    t->line = t->col = 1;
  }
  return t;
}

static const char *local(Graph *g, unsigned level) {
  char buf[32];
  int n;
  if (g->locals[level]) return g->locals[level];
  n = snprintf(buf, sizeof buf, "s%uv%u", g->prefix, level);
  if (n <= 0 || (size_t)n >= sizeof buf) return NULL;
  return g->locals[level] = arena_strndup(&g->store->arena, buf, (size_t)n);
}

/* Only the bounded syntax below reaches the checker. Stored core trees
   are compared with its output, never executed as trusted input. */
static const Term *decode(Reader *r, unsigned level, unsigned depth, int branch) {
  unsigned tag, present, i;
  uint32_t n, x;
  Term *t;
  const unsigned char *p;
  const char **names;
  int slot;
  StoreHash key;
  if (depth >= TERM_DEPTH) return NULL;
  tag = octet(r);
  if ((tag == W_BRANCH) != branch) return NULL;
  t = node(r, TERM_VAR);
  if (!t) return NULL;
  switch (tag) {
  case W_LOCAL:
    if (!get_number(r, &n) || n >= level) return NULL;
    t->name = local(r->g, level - 1 - n);
    return t->name ? t : NULL;
  case W_GLOBAL:
    if (!take(r, HASH_CHARS, &p)) return NULL;
    memcpy(key.tag, p, HASH_CHARS);
    key.tag[HASH_CHARS] = 0;
    if (!valid_hash(key.tag)) return NULL;
    slot = by_hash(r->g, r->self, key.tag);
    if (slot < 0) return NULL;
    t->name = r->g->items[slot].decl.name;
    return t;
  case W_ATOM:
    n = octet(r);
    if (!n || n > NAME_LIMIT || !take(r, n, &p) || memchr(p, 0, n)) return NULL;
    t->name = arena_strndup(&r->g->store->arena, (const char *)p, n);
    if (!t->name || by_name(r->g, t->name) >= 0 || !check_name(r->g->store, t->name)) return NULL;
    return t;
  case W_UNIV: case W_WORD:
    if (!get_number(r, &n) || !get_number(r, &x)) return NULL;
    t->nat = ((uint64_t)n << 32) | x;
    t->kind = tag == W_WORD ? TERM_NAT : TERM_UNIV;
    return t;
  case W_GLUE_TUBE: case W_LAM: case W_PI: case W_SIGMA:
    if (!get_number(r, &n) || n > TERM_SCOPE - level || level == TERM_SCOPE) return NULL;
    present = octet(r);
    if (present > 1 || (!present && ((tag != W_LAM && tag != W_GLUE_TUBE) || n != 1)) ||
        (!n && tag != W_PI) || (tag == W_GLUE_TUBE && n != 1)) return NULL;
    if (present && !(t->left = decode(r, level, depth + 1, 0))) return NULL;
    if (n) {
      names = arena_alloc(&r->g->store->arena, n * sizeof *names);
      if (!names) return NULL;
      for (i = 0; i < n; i++)
        if (!(names[i] = tag == W_GLUE_TUBE ? "_" : local(r->g, level + i))) return NULL;
      t->name_count = n;
      t->name = names[0];
      t->names = names;
    }
    t->kind = tag == W_PI ? TERM_PI : tag == W_SIGMA ? TERM_SIGMA : TERM_LAM;
    t->right = decode(r, level + (n ? n : 1), depth + 1, 0);
    return t->right ? t : NULL;
  case W_SYSTEM: {
    Term *tail = t;
    t->kind = TERM_SYSTEM;
    for (i = 0; (present = octet(r)) == 1; i++) {
      if (i >= FACE_LIMIT) return NULL;
      if (i) {
        Term *cell = node(r, TERM_SYSTEM);
        if (!cell) return NULL;
        tail->right = cell;
        tail = cell;
      }
      if (!(tail->left = decode(r, level, depth + 1, 1))) return NULL;
    }
    return present == 0 ? t : NULL;
  }
  case W_APP: case W_PAPP: case W_MEET: case W_JOIN: case W_BRANCH:
    t->kind = tag == W_APP ? TERM_APP : tag == W_PAPP ? TERM_PAPP :
              tag == W_MEET ? TERM_IMEET : tag == W_JOIN ? TERM_IJOIN : TERM_BRANCH;
    if (tag == W_BRANCH && level == 0) return NULL;
    t->left = decode(r, tag == W_BRANCH ? level - 1 : level, depth + 1, 0);
    if (!t->left) return NULL;
    t->right = decode(r, level, depth + 1, 0);
    return t->right ? t : NULL;
  default:
    return NULL;
  }
}

static int read_one(Graph *g, unsigned i, Blob b, const Term **t) {
  Reader r;
  r.g = g;
  r.self = i;
  r.p = b.data;
  r.left = b.size;
  *t = decode(&r, 0, 0, 0);
  return (*t && r.left == 0) ||
         problem(g->store, "STORE_CORRUPT", g->items[i].decl.name, "bad resolved term or reference");
}

int restore_terms(Graph *g) {
  unsigned i;
  char prefix[24];
  /* At most count prefixes can be occupied. Avoid capture on every rename. */
  for (g->prefix = 0; g->prefix <= g->count; g->prefix++) {
    int n = snprintf(prefix, sizeof prefix, "s%uv", g->prefix);
    if (n <= 0 || (size_t)n >= sizeof prefix) return 0;
    for (i = 0; i < g->count; i++)
      if (strncmp(g->items[i].decl.name, prefix, (size_t)n) == 0) break;
    if (i == g->count) break;
  }
  for (i = 0; i < g->count; i++) {
    Binding *b = &g->items[i];
    if (!read_one(g, i, b->object.type, &b->decl.type) ||
        !read_one(g, i, b->object.body, &b->decl.body)) return 0;
  }
  return 1;
}

/* CoreKind and Op numbers are frozen by format 1. Encode every semantic
   field, traversing both children and the entire argument vector. */
static int core(Writer *w, const Core *t, unsigned depth) {
  unsigned i;
  if (!t) return byte(w, 0);
  if (depth >= TERM_DEPTH || !byte(w, 1u + (unsigned)t->kind)) return too_large(w);
  if (t->kind == CORE_GLOBAL) {
    if (t->index < w->g->base) {
      const char *tag = w->g->lib_keys[t->index].tag;
      return valid_hash(tag) ? emit(w, tag, HASH_CHARS) : too_large(w);
    }
    return ref(w, t->index - w->g->base);
  }
  if (!number(w, t->index) || !word(w, t->nat) || !byte(w, (unsigned)t->op) ||
      !number(w, t->inst) || !number(w, t->field) || !number(w, t->group) ||
      !core(w, t->a, depth + 1) || !core(w, t->b, depth + 1) || !number(w, t->argc)) return 0;
  for (i = 0; i < t->argc; i++)
    if (!core(w, t->args[i], depth + 1)) return 0;
  return 1;
}

static int digest(StoreHash *out, const char *domain, const StoreHash *kernel,
                  const Blob *parts, unsigned n) {
  Sha256 hash;
  unsigned i;
  sha_init(&hash);
  if (!sha_update(&hash, domain, strlen(domain) + 1) ||
      (kernel && !sha_update(&hash, kernel->tag, HASH_CHARS))) return 0;
  for (i = 0; i < n; i++) {
    unsigned char len[4];
    big_endian(len, parts[i].size);
    if (!sha_update(&hash, len, 4) || !sha_update(&hash, parts[i].data, parts[i].size)) return 0;
  }
  sha_finish(&hash, out);
  return 1;
}

int signature_key(Graph *g, const char *text, StoreHash *out) {
  Store *s = g->store;
  size_t n = strlen(text);
  TokenList tokens;
  const Term *term;
  const Core *type;
  Writer w;
  Blob data;
  uint64_t level;
  if (n > SOURCE_MAX_BYTES) return problem(s, "STORE_LIMIT", NULL, "signature too long");
  if (!lex_source(&s->arena, "signature", text, n, &tokens, &s->diag)) return 0;
  term = parse_expression(&s->arena, &tokens, &s->diag);
  if (!term || !(type = check_signature(&g->machine, term, &level))) return 0;
  memset(&w, 0, sizeof w);
  w.g = g;
  w.self = g->count;
  if (!word(&w, level) || !core(&w, type, 0)) return 0;
  data.data = w.data;
  data.size = w.size;
  return digest(out, "repair/type/1", &g->domain, &data, 1);
}

static int family(Writer *w, const FamilyInfo *f) {
  unsigned i, j;
  if (!atom(w, f->name) || !word(w, f->universe) || !number(w, f->block_first) ||
      !number(w, f->block_count) || !byte(w, f->private_inputs != 0) ||
      !byte(w, f->local_truncation != 0) || !number(w, f->param_count)) return 0;
  for (i = 0; i < f->param_count; i++)
    if (!core(w, f->param_types[i], 0)) return 0;
  if (!number(w, f->index_count)) return 0;
  for (i = 0; i < f->index_count; i++)
    if (!core(w, f->index_types[i], 0)) return 0;
  if (!number(w, f->first_ctor) || !number(w, f->ctor_count)) return 0;
  for (i = 0; i < f->ctor_count; i++) {
    const CtorInfo *c = &w->g->machine.ctors[f->first_ctor + i];
    if (!atom(w, c->name) || !number(w, c->field_count)) return 0;
    for (j = 0; j < c->field_count; j++) {
      const FieldInfo *a = &c->fields[j];
      if (!atom(w, a->name) || !core(w, a->type, 0) || !byte(w, a->recursive != 0) ||
          !byte(w, a->dependent != 0) || !byte(w, a->path != 0) ||
          !number(w, a->fun_arity) || !number(w, a->ends[0]) || !number(w, a->ends[1])) return 0;
    }
    if (!number(w, c->interval_count) || !core(w, c->boundary, 0)) return 0;
    for (j = 0; j < f->index_count; j++)
      if (!core(w, c->result ? c->result[j] : NULL, 0)) return 0;
  }
  return 1;
}

static int library(Writer *w) {
  unsigned i;
  Graph *g = w->g;
  Machine *m = &g->machine;
  if (m->def_count < g->count || m->def_count - g->count > STORE_LIMIT) return too_large(w);
  g->base = m->def_count - g->count;
  if (!number(w, g->base)) return 0;
  for (i = 0; i < g->base; i++) {
    const DefInfo *d = &m->defs[i];
    Blob b;
    uint32_t start;
    m->def = d->name;
    if (!atom(w, d->name)) return 0;
    start = w->size;
    if (!word(w, d->universe) || !byte(w, d->law_only != 0) ||
        !core(w, d->checked_type, 0) || !core(w, d->body, 0)) return 0;
    b.data = w->data + start;
    b.size = w->size - start;
    if (!digest(&g->lib_keys[i], "repair/library-def/1", NULL, &b, 1) ||
        !emit(w, g->lib_keys[i].tag, HASH_CHARS)) return too_large(w);
  }
  if (!number(w, m->family_count)) return 0;
  for (i = 0; i < m->family_count; i++) {
    m->def = m->families[i].name;
    if (!family(w, &m->families[i])) return 0;
  }
  m->def = NULL;
  return finish(w, &g->library) && digest(&g->domain, "repair/library/1", NULL, &g->library, 1);
}

static int encode_object(Writer *w, Binding *b, const DefInfo *d) {
  Object *o = &b->object;
  Blob parts[4];
  w->edge = 1;
  if (!resolved(w, b->decl.type, 0, 0) || !finish(w, &o->type) ||
      !word(w, d->universe) || !core(w, d->checked_type, 0) || !finish(w, &o->type_core)) return 0;
  w->edge = 2;
  if (!resolved(w, b->decl.body, 0, 0) || !finish(w, &o->body) ||
      !core(w, d->body, 0) || !finish(w, &o->body_core)) return 0;
  parts[0] = o->type_core;
  parts[1] = o->body_core;
  parts[2] = o->type;
  parts[3] = o->body;
  return digest(&o->signature, "repair/type/1", &w->g->domain, parts, 1) &&
         digest(&o->key, "repair/definition/1", &w->g->domain, parts, 4);
}

int encode_terms(Graph *g) {
  Writer w;
  unsigned i;
  memset(&w, 0, sizeof w);
  w.g = g;
  g->bytes = 0;
  if (!library(&w)) return 0;
  for (i = 0; i < g->count; i++) {
    Binding *b = &g->items[i];
    g->machine.def = b->decl.name;
    w.self = i;
    if (!encode_object(&w, b, &g->machine.defs[g->base + i])) return 0;
    if (b->pin != PIN_NONE) {
      if (!b->pinned.tag[0]) b->pinned = b->object.key;
      if (strcmp(b->pinned.tag, b->object.key.tag))
        return problem(g->store, "PIN_CHANGED", b->decl.name, "a frozen definition or dependency changed");
    }
  }
  g->machine.def = NULL;
  /* A metadata rename leaves the content revision unchanged. */
  if (!word(&w, (uint64_t)g->revision) || !number(&w, g->count)) return 0;
  for (i = 0; i < g->count; i++) {
    const Binding *b = &g->items[i];
    if (!emit(&w, b->object.key.tag, HASH_CHARS) || !byte(&w, b->decl.is_law != 0) ||
        !byte(&w, b->role) || !byte(&w, b->proof != 0) || !byte(&w, b->pin)) return 0;
  }
  {
    Blob bytes;
    if (!finish(&w, &bytes)) return 0;
    return digest(&g->seal, "repair/revision/1", &g->domain, &bytes, 1);
  }
}

/* The source view is reconstructed from resolved input with fresh binders.
   Only a restored graph can be printed, so decode has bounded the depth.
   Precedence matches src/front/parser.c: 0 = term (fun, Pi, Sigma),
   1 = join (\/), 2 = meet (/\), 3 = papp (@), 4 = app, 5 = atom. */
static int show_prec(FILE *out, const Term *t, unsigned prec, unsigned depth) {
  size_t i;
  const char *separator;
  unsigned own;
  int parens;
  if (!t || depth >= TERM_DEPTH) return 0;
  switch (t->kind) {
  case TERM_VAR: return fputs(t->name, out) >= 0;
  case TERM_NAT: return fprintf(out, "%llu", (unsigned long long)t->nat) > 0;
  case TERM_UNIV: return fprintf(out, "Type %llu", (unsigned long long)t->nat) > 0;
  case TERM_LAM:
    parens = prec > 0u;
    if ((parens && fputc('(', out) == EOF) || fputs("fun", out) < 0) return 0;
    while (t && t->kind == TERM_LAM) {
      if (depth >= TERM_DEPTH || fputc(' ', out) == EOF) return 0;
      if (t->left && fputc('(', out) == EOF) return 0;
      for (i = 0; i < t->name_count; i++)
        if (fprintf(out, "%s%s", i ? " " : "", t->names[i]) < 0) return 0;
      if (t->left && (fputs(" : ", out) < 0 || !show_prec(out, t->left, 0u, depth + 1) ||
                      fputc(')', out) == EOF)) return 0;
      depth++;
      t = t->right;
    }
    return fputs(" => ", out) >= 0 && show_prec(out, t, 0u, depth) &&
           (!parens || fputc(')', out) != EOF);
  case TERM_PI:
  case TERM_SIGMA:
    parens = prec > 0u;
    if (parens && fputc('(', out) == EOF) return 0;
    if (t->name_count) {
      if (fputc('(', out) == EOF) return 0;
      for (i = 0; i < t->name_count; i++)
        if (fprintf(out, "%s%s", i ? " " : "", t->names[i]) < 0) return 0;
      if (fputs(" : ", out) < 0 || !show_prec(out, t->left, 0u, depth + 1) ||
          fputc(')', out) == EOF) return 0;
    } else if (!show_prec(out, t->left, 1u, depth + 1)) return 0;
    separator = t->kind == TERM_PI ? " -> " : " * ";
    return fputs(separator, out) >= 0 && show_prec(out, t->right, 0u, depth + 1) &&
           (!parens || fputc(')', out) != EOF);
  case TERM_SYSTEM:
    if (fputc('[', out) == EOF) return 0;
    for (; t && t->left; t = t->right)
      if (!show_prec(out, t->left, 0u, depth + 1) || (t->right && fputs(", ", out) < 0)) return 0;
    return fputc(']', out) != EOF;
  case TERM_BRANCH:
    return show_prec(out, t->left, 1u, depth + 1) && fputs(" -> ", out) >= 0 &&
           show_prec(out, t->right, 0u, depth + 1);
  case TERM_APP: case TERM_PAPP: case TERM_IMEET: case TERM_IJOIN:
    own = t->kind == TERM_APP ? 4u : t->kind == TERM_PAPP ? 3u :
          t->kind == TERM_IMEET ? 2u : 1u;
    separator = t->kind == TERM_APP ? " " : t->kind == TERM_PAPP ? " @ " :
                t->kind == TERM_IMEET ? " /\\ " : " \\/ ";
    parens = prec > own;
    return (!parens || fputc('(', out) != EOF) &&
           show_prec(out, t->left, own, depth + 1) &&
           fputs(separator, out) >= 0 &&
           show_prec(out, t->right, own + 1u, depth + 1) &&
           (!parens || fputc(')', out) != EOF);
  }
  return 0;
}

int print_term(FILE *out, const Term *t) {
  return show_prec(out, t, 0u, 0);
}
