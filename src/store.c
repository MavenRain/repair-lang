/* The store is part of the TinyCC host. It never runs an outside tool. */
#include "store/internal.h"

int problem(Store *s, const char *code, const char *name, const char *message) {
  return diag_fail(&s->diag, code, name, "%s", message);
}

int outside(Store *s, const char *code, const char *message) {
  s->outside = 1;
  return problem(s, code, NULL, message);
}

static int report(Store *s, Graph *g, const char *verb, FILE *out) {
  int ok;
  if (!strcmp(verb, "rename")) ok = fputs("renamed\n", out) >= 0;
  else if (!strcmp(verb, "update"))
    ok = fprintf(out, "revision=%lld definitions=%u reused=%u checked=%u tests=%u contracts=%u proofs=%u\n",
                 (long long)g->revision, g->count, g->reused, g->checked, g->tests,
                 g->contracts, g->proofs) > 0;
  else if (!strcmp(verb, "query")) ok = 1;
  else ok = fprintf(out, "%s revision=%lld definitions=%u format=%d %s\n",
                    !strcmp(verb, "verify") ? "verified" : "snapshot",
                    (long long)g->revision, g->count, STORE_FORMAT, g->seal.tag) > 0;
  if (!ok || fflush(out) != 0) return outside(s, "STORE_IO", "cannot write command result");
  return 1;
}

static int execute(Store *s, int argc, char **argv, FILE *out) {
  const char *verb = argc >= 2 ? argv[1] : "";
  int update = !strcmp(verb, "update"), rename_only = !strcmp(verb, "rename");
  int query = !strcmp(verb, "query"), snapshot = !strcmp(verb, "snapshot");
  int empty, ok, mode = SQLITE_OPEN_READONLY;
  Graph *old = NULL, *g = NULL;
  if (!((update && argc >= 3 && argc <= 3 + 4 * (int)STORE_LIMIT && argc % 2 == 1) ||
        (rename_only && argc == 4) || (query && (argc == 3 || argc == 4)) ||
        (snapshot && argc == 3) || (!strcmp(verb, "verify") && argc == 2)))
    return outside(s, "USAGE", "--db DB update FILE [ROLE NAME ...] | rename OLD NEW | query FORM [ARG] | verify | snapshot FILE");
  if (update) mode = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
  else if (rename_only) mode = SQLITE_OPEN_READWRITE;
  ok = db_open(s, argv[0], mode) && db_begin(s, update, rename_only, &empty);
  if (ok && rename_only) {
    ok = db_rename(s, argv[2], argv[3]);
  } else if (ok) {
    old = new_graph(s);
    ok = old && (empty || db_load(old));
    g = old;
    if (ok && update) {
      g = new_graph(s);
      ok = g && update_revision(g, old, argv[2], argc - 3, argv + 3) && db_save(g);
    } else if (ok && query) {
      ok = query_revision(g, argc - 2, argv + 2, out);
      if (!ok && !s->diag.set) outside(s, "STORE_IO", "cannot print query");
    } else if (ok && snapshot) {
      ok = db_snapshot(g, argv[2]);
    }
  }
  if (s->diag.set) ok = 0;
  if (!db_end(s, ok)) ok = 0;
  if (!db_close(s)) ok = 0;
  return ok && report(s, g, verb, out);
}

int store_command(int argc, char **argv, FILE *out, FILE *err) {
  Store s;
  int ok;
  memset(&s, 0, sizeof s);
  arena_init(&s.arena, 1024 * STORE_MIB);
  diag_init(&s.diag);
  ok = execute(&s, argc, argv, out);
  if (!ok) {
    if (!s.diag.set) problem(&s, "STORE_CHECK", NULL, "checked revision refused");
    diag_print(&s.diag, err);
  }
  arena_release(&s.arena);
  return ok ? 0 : s.outside ? 2 : 1;
}
