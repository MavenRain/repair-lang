/* Admission is a call to the ordinary checker, lowerer and byte scanner.
   The only reusable evidence comes from an already verified revision. */
#include "store/internal.h"
#include "front/lower.h"
#include "target.h"

Graph *new_graph(Store *s) {
  Graph *g = arena_alloc(&s->arena, sizeof *g);
  if (g) g->store = s;
  else problem(s, "OOM", NULL, "no space for the checked revision");
  return g;
}

int check_name(Store *s, const char *name) {
  size_t n = strlen(name);
  if (n <= NAME_LIMIT && identifier_valid(name, n)) return 1;
  return problem(s, "REFUSE_NAME", name, "expected one identifier of at most 255 bytes");
}

static int configure(Graph *g, int argc, char **argv) {
  int j;
  if (argc % 2) return outside(g->store, "USAGE", "an update role needs a definition");
  for (j = 0; j < argc; j += 2) {
    const char *role = argv[j], *name = argv[j + 1];
    int i = by_name(g, name);
    Binding *b;
    Role obligation = CHECK_NONE;
    Pin pin = PIN_NONE;
    if (i < 0) return problem(g->store, "NAME_UNKNOWN", name, "unknown update binding");
    b = &g->items[i];
    if (!strcmp(role, "test")) obligation = CHECK_TEST;
    else if (!strcmp(role, "contract")) obligation = CHECK_CONTRACT;
    else if (!strcmp(role, "open")) obligation = CHECK_OPEN;
    else if (!strcmp(role, "law")) pin = PIN_LAW;
    else if (!strcmp(role, "grammar")) pin = PIN_GRAMMAR;
    else if (!strcmp(role, "harness")) pin = PIN_HARNESS;
    else return outside(g->store, "USAGE", "expected test, contract, open, law, harness or grammar");
    if (obligation != CHECK_NONE) {
      if (b->role != CHECK_NONE && b->role != obligation)
        return problem(g->store, "CHECK_ROLE", name, "cannot change an obligation's role");
      b->role = obligation;
    }
    if (pin != PIN_NONE) {
      if (b->pin != PIN_NONE && b->pin != pin)
        return problem(g->store, "PIN_CHANGED", name, "cannot change a pin's role");
      b->pin = pin;
    }
  }
  return 1;
}

static int overlay(Graph *g, const Graph *old, const DeclList *delta) {
  unsigned i, j;
  size_t k;
  Store *s = g->store;
  g->count = old->count;
  memcpy(g->items, old->items, g->count * sizeof *g->items);
  for (k = 0; k < delta->count; k++) {
    const Decl *d = &delta->items[k];
    int at;
    Binding *b;
    if (d->origin != ORIGIN_PROGRAM) continue;
    if (d->kind == DECL_FAMILY) return problem(s, "REFUSE_DATA", d->name, "the domain is closed");
    if (d->kind == DECL_AXIOM) return problem(s, "REFUSE_AXIOM", d->name, "an axiom has no proof");
    if (d->is_rec) return problem(s, "REFUSE_REC", d->name, "use a bounded fold or unfold");
    if (!check_name(s, d->name)) return 0;
    at = by_name(g, d->name);
    if (at < 0) {
      if (g->count == STORE_LIMIT) return problem(s, "STORE_LIMIT", d->name, "too many bindings");
      at = (int)g->count++;
    }
    b = &g->items[at];
    if (b->supplied) return problem(s, "REFUSE_NAME", d->name, "duplicate definition in update");
    b->supplied = 1;
    b->decl = *d;
  }
  /* A reference to one hash cannot distinguish aliases. A replacement
     therefore moves the entire alias class, keeping all names and roles. */
  for (i = 0; i < old->count; i++) {
    Binding *b = &g->items[i];
    if (b->supplied) continue;
    for (j = 0; j < old->count; j++) {
      if (g->items[j].supplied &&
          !strcmp(old->items[i].object.key.tag, old->items[j].object.key.tag)) {
        b->decl.type = g->items[j].decl.type;
        b->decl.body = g->items[j].decl.body;
        b->supplied = 1;
        break;
      }
    }
  }
  return g->count > 0 || problem(s, "STORE_EMPTY", NULL, "no program definitions");
}

/* The immutable graph is topologically ordered. Mark the transitive
   closure in that order, including edges that only occur in types. */
static int plan(Graph *g, const Graph *old, CheckReuse *cache) {
  unsigned i, j;
  for (i = 0; i < g->count; i++) {
    Binding *b = &g->items[i];
    int type_same = 1, body_same = 1;
    b->affected = 1;
    g->machine.def = b->decl.name;
    if (!old || i >= old->count) continue;
    if (b->supplied && !compare_input(g, i, old, &type_same, &body_same)) return 0;
    for (j = 0; j < i; j++) {
      if (!old->refs[i][j] || !g->items[j].affected) continue;
      if (old->refs[i][j] & 1u) type_same = 0;
      body_same = 0;
    }
    if (type_same) {
      cache[i].prior = &old->machine.defs[old->base + i];
      g->reused++;
      cache[i].use_body = body_same;
    }
    b->affected = !cache[i].use_body;
    if (b->decl.is_law != old->items[i].decl.is_law || b->role != old->items[i].role)
      b->affected = 1;
    if (b->affected) cache[i].use_body = 0;
  }
  g->machine.def = NULL;
  return 1;
}

static int check_roles(Graph *g, const Graph *old) {
  Machine *m = &g->machine;
  unsigned i;
  g->base = m->def_count - g->count;
  for (i = 0; i < g->count; i++) {
    Binding *b = &g->items[i];
    const Value *type = m->defs[g->base + i].type;
    m->def = b->decl.name;
    b->proof = check_proposition(m, type);
    if (m->diag->set) return 0;
    if (b->affected) {
      g->checked++;
      if (b->proof) g->proofs++;
    }
    if (old && i < old->count && old->items[i].proof && !b->proof)
      return problem(g->store, "CHECK_ROLE", m->def, "an existing proof must still prove a path");
    if (b->pin == PIN_LAW && !b->proof)
      return problem(g->store, "CHECK_ROLE", m->def, "only a checked path can be a frozen law");
    if (b->role == CHECK_OPEN) {
      if (!val_is(type, OP_FAMILY) || type->inst >= m->family_count ||
          strcmp(m->families[type->inst].name, "Specification") != 0)
        return problem(g->store, "CHECK_ROLE", m->def, "open requires a Specification");
    } else if (b->role == CHECK_TEST || b->role == CHECK_CONTRACT) {
      const Value *v;
      if (!val_is(type, OP_FLAG))
        return problem(g->store, "CHECK_ROLE", m->def, "expected a closed Flag check");
      if (!b->affected) continue;
      v = def_value(m, g->base + i);
      if (!v || m->diag->set) return 0;
      if (!val_is(v, OP_FLAG_YES))
        return problem(g->store, b->role == CHECK_TEST ? "TEST_FAILED" : "CONTRACT_FAILED",
                       m->def, "the result must compute to flagYes");
      if (b->role == CHECK_TEST) g->tests++;
      else g->contracts++;
    }
  }
  m->def = NULL;
  return 1;
}

/* Check the export section at the longest admissible spelling of every
   name. A later metadata rename need never walk the program or recompile. */
static int reserve_names(Graph *g, const IrProgram *program) {
  Store *s = g->store;
  IrProgram worst = *program;
  IrFunc *functions;
  WasmModule image;
  size_t i;
  if (!program->func_count) return 1;
  if (program->func_count > WASM_FUNCTIONS_MAX || NAME_LIMIT > WASM_NAME_MAX) return 0;
  functions = arena_alloc(&s->arena, program->func_count * sizeof *functions);
  if (!functions) return problem(s, "OOM", NULL, "no space for the export check");
  for (i = 0; i < program->func_count; i++) {
    char *name = arena_alloc(&s->arena, NAME_LIMIT + 1);
    int n;
    if (!name) return problem(s, "OOM", NULL, "no space for an export name");
    n = snprintf(name, NAME_LIMIT + 1, "export%u", (unsigned)i);
    if (n < 0 || (unsigned)n > NAME_LIMIT) return 0;
    memset(name + n, 'x', NAME_LIMIT - (unsigned)n);
    name[NAME_LIMIT] = 0;
    functions[i] = program->funcs[i];
    functions[i].name = name;
  }
  worst.funcs = functions;
  if (!target_encode(&worst, &image))
    return problem(s, "REFUSE_BUDGET", NULL, "insufficient room for maximum export names");
  target_release(&image);
  return 1;
}

static int compile_revision(Graph *g, const Graph *old) {
  DeclList list;
  CheckReuse *cache;
  size_t i, domain;
  Store *s = g->store;
  Machine *m = &g->machine;
  IrProgram program;
  WasmModule image;
  if (!front_load(&s->arena, "store", "", 0, &list, &s->diag)) return 0;
  domain = list.count;
  list.count = list.cap = domain + g->count;
  cache = arena_alloc(&s->arena, list.count * sizeof *cache);
  {
    Decl *items = arena_alloc(&s->arena, list.count * sizeof *items);
    if (!cache || !items) return problem(s, "OOM", NULL, "no space for the check plan");
    memcpy(items, list.items, domain * sizeof *items);
    list.items = items;
  }
  for (i = 0; i < g->count; i++) list.items[domain + i] = g->items[i].decl;
  if (!plan(g, old, cache + domain) ||
      !check_incremental(&s->arena, &list, m, &s->diag, cache)) return 0;
  if (m->def_count < g->count || !check_roles(g, old) || !lower_program(m, &program)) return 0;
  if (!target_encode(&program, &image))
    return problem(s, "REFUSE_WASM", m->def, "module outside the certified scalar profile");
  target_release(&image);
  return reserve_names(g, &program) && encode_terms(g) && !s->diag.set;
}

int verify_revision(Graph *g) {
  unsigned i;
  StoreHash domain = g->domain, seal = g->seal;
  Blob library = g->library;
  Binding *saved = arena_alloc(&g->store->arena, g->count * sizeof *saved);
  if (!saved) return problem(g->store, "OOM", NULL, "no space for the verification record");
  memcpy(saved, g->items, g->count * sizeof *saved);
  if (!restore_terms(g) || !compile_revision(g, NULL)) return 0;
  if (strcmp(g->domain.tag, domain.tag) || !same_blob(g->library, library))
    return problem(g->store, "STORE_DOMAIN", NULL, "the closed domain has changed");
  for (i = 0; i < g->count; i++) {
    const Object *a = &g->items[i].object, *b = &saved[i].object;
    if (strcmp(a->key.tag, b->key.tag) || strcmp(a->signature.tag, b->signature.tag) ||
        !same_blob(a->type, b->type) || !same_blob(a->body, b->body) ||
        !same_blob(a->type_core, b->type_core) || !same_blob(a->body_core, b->body_core) ||
        saved[i].proof != g->items[i].proof)
      return problem(g->store, "STORE_CORRUPT", saved[i].decl.name, "the checked object does not match");
  }
  return !strcmp(g->seal.tag, seal.tag) ||
         problem(g->store, "STORE_CORRUPT", NULL, "revision digest mismatch");
}

int update_revision(Graph *g, const Graph *old, const char *source, int argc, char **argv) {
  DeclList delta;
  char *text;
  size_t len;
  unsigned i, j;
  Store *s = g->store;
  if (old->revision == INT64_MAX)
    return problem(s, "STORE_LIMIT", NULL, "revision counter exhausted");
  g->revision = old->revision + 1;
  if (!read_source(&s->arena, source, &text, &len, &s->diag)) {
    s->outside = 1;
    return 0;
  }
  if (!front_load(&s->arena, source, text, len, &delta, &s->diag) ||
      !overlay(g, old, &delta) || !configure(g, argc, argv) || !compile_revision(g, old)) return 0;
  for (i = 0; i < old->count; i++) {
    for (j = 0; j < i; j++) {
      if (!strcmp(old->items[i].object.key.tag, old->items[j].object.key.tag) &&
          strcmp(g->items[i].object.key.tag, g->items[j].object.key.tag))
        return problem(s, "ALIAS_CONFLICT", g->items[i].decl.name, "one hash has two proposed replacements");
    }
  }
  return 1;
}
