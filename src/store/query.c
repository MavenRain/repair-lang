/* All answers use one verified read transaction. Order by declaration. */
#include "store/internal.h"

static int list_bindings(const Graph *g, const char *verb, const char *filter, FILE *out) {
  static const char *const pins[] = {"", "law", "harness", "grammar"};
  static const char *const checks[] = {"proof", "test", "contract", "claim"};
  unsigned i;
  for (i = 0; i < g->count; i++) {
    const Binding *b = &g->items[i];
    if (!strcmp(verb, "pins")) {
      if (b->pin != PIN_NONE &&
          fprintf(out, "%s\t%s\t%s\n", pins[b->pin], b->decl.name, b->pinned.tag) < 0) return 0;
    } else if (!strcmp(verb, "view")) {
      if (fprintf(out, "%sdef %s : ", b->decl.is_law ? "law " : "", b->decl.name) < 0 ||
          !print_term(out, b->decl.type) || fputs(" := ", out) < 0 ||
          !print_term(out, b->decl.body) || fputc('\n', out) == EOF) return 0;
    } else if (b->proof || b->role != CHECK_NONE) {
      const char *status = b->role == CHECK_OPEN ? "open" : "passed";
      if (strcmp(filter, "all") && strcmp(filter, status)) continue;
      if (fprintf(out, "%s\t%s\t%s\t%s\n", status, checks[b->role], b->decl.name, b->object.key.tag) < 0)
        return 0;
    }
  }
  return 1;
}

static int callers(const Graph *g, const char *key, int recursive, FILE *out) {
  unsigned char seen[STORE_LIMIT] = {0};
  unsigned i, j;
  for (i = 0; i < g->count; i++) {
    const Binding *b = &g->items[i];
    if (!strcmp(key, b->object.key.tag)) {
      seen[i] = 1;
      continue;
    }
    for (j = 0; j < i; j++) {
      if (!seen[j] || !g->refs[i][j]) continue;
      if (fprintf(out, "%s\t%s\n", b->decl.name, b->object.key.tag) < 0) return 0;
      if (recursive) seen[i] = 1;
      break;
    }
  }
  return 1;
}

int query_revision(Graph *g, int argc, char **argv, FILE *out) {
  const char *verb = argc ? argv[0] : "";
  const char *arg = argc == 2 ? argv[1] : "";
  const Binding *b;
  int i;
  if (argc == 1 && !strcmp(verb, "revision"))
    return fprintf(out, "%lld\n", (long long)g->revision) > 0;
  if (argc == 1 && (!strcmp(verb, "pins") || !strcmp(verb, "view")))
    return list_bindings(g, verb, "", out);
  if (argc != 2) return outside(g->store, "USAGE", "query needs a verb and its argument");
  if (!strcmp(verb, "obligations")) {
    if (strcmp(arg, "all") && strcmp(arg, "passed") && strcmp(arg, "open"))
      return outside(g->store, "USAGE", "expected open, passed or all");
    return list_bindings(g, verb, arg, out);
  }
  i = valid_hash(arg) ? by_hash(g, g->count, arg) : by_name(g, arg);
  if (!strcmp(verb, "signature")) {
    const char *sig = i >= 0 ? g->items[i].object.signature.tag : arg;
    unsigned j;
    StoreHash type;
    if (!valid_hash(sig)) {
      if (!signature_key(g, arg, &type)) return 0;
      sig = type.tag;
    }
    for (j = 0; j < g->count; j++) {
      b = &g->items[j];
      if (!strcmp(b->object.signature.tag, sig) &&
          fprintf(out, "%s\t%s\n", b->decl.name, b->object.key.tag) < 0) return 0;
    }
    return 1;
  }
  if (i < 0) return problem(g->store, "NAME_UNKNOWN", arg, "no such definition");
  b = &g->items[i];
  if (!strcmp(verb, "hash")) return fprintf(out, "%s\n", b->object.key.tag) > 0;
  if (!strcmp(verb, "type"))
    return print_term(out, b->decl.type) && fprintf(out, "\t%s\n", b->object.signature.tag) > 0;
  if (!strcmp(verb, "callers") || !strcmp(verb, "dependents"))
    return callers(g, b->object.key.tag, !strcmp(verb, "dependents"), out);
  return outside(g->store, "USAGE", "unknown query");
}
