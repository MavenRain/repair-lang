/* Use format 1 resolution and the same declaration view as query view.
   No database is opened. Recheck the whole buffer before emitting a byte. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "guest.h"
#include "store/internal.h"

static Graph *resolve(Store *s, const Guest *guest) {
  Graph *g = new_graph(s);
  size_t i;
  if (!g) return NULL;
  g->machine = guest->machine;
  g->machine.diag = &s->diag;
  for (i = 0; i < guest->decls.count; i++) {
    const Decl *d = &guest->decls.items[i];
    if (d->origin != ORIGIN_PROGRAM) continue;
    if (g->count == STORE_LIMIT) {
      problem(s, "FMT_LIMIT", d->name, "too many bindings for the format 1 view");
      return NULL;
    }
    if (!check_name(s, d->name)) return NULL;
    g->items[g->count++].decl = *d;
  }
  return encode_terms(g) ? g : NULL;
}

static int equivalent(const Graph *a, const Graph *b) {
  unsigned i;
  if (a->count != b->count || strcmp(a->domain.tag, b->domain.tag) ||
      !same_blob(a->library, b->library) || strcmp(a->seal.tag, b->seal.tag)) return 0;
  for (i = 0; i < a->count; i++) {
    const Binding *x = &a->items[i], *y = &b->items[i];
    const Object *u = &x->object, *v = &y->object;
    if (strcmp(x->decl.name, y->decl.name) || x->decl.is_law != y->decl.is_law ||
        strcmp(u->key.tag, v->key.tag) || strcmp(u->signature.tag, v->signature.tag) ||
        !same_blob(u->type, v->type) || !same_blob(u->body, v->body) ||
        !same_blob(u->type_core, v->type_core) || !same_blob(u->body_core, v->body_core) ||
        memcmp(a->refs[i], b->refs[i], a->count)) return 0;
  }
  return 1;
}

static int render(Graph *g, char *buffer, size_t *n) {
  char *view[] = {"view"};
  FILE *stream;
  long end;
  int ok;
  if (!restore_terms(g)) return 0;
  stream = fmemopen(buffer, SOURCE_MAX_BYTES + 2, "w");
  if (!stream) return outside(g->store, "IO", "cannot open the format buffer");
  ok = query_revision(g, 1, view, stream) && !fflush(stream) && !ferror(stream);
  end = ftell(stream);
  if (fclose(stream)) ok = 0;
  if (!ok || end < 0 || (size_t)end > SOURCE_MAX_BYTES)
    return problem(g->store, "FMT_LIMIT", NULL, "cannot render a view within 1 MiB");
  *n = (size_t)end;
  return 1;
}

static int recheck(Store *s, const Graph *initial, const char *buffer, size_t n) {
  Arena fresh_arena;
  Guest guest;
  Graph *fresh;
  int ok;
  arena_init(&fresh_arena, GUEST_ARENA_BYTES);
  ok = compile_guest(&guest, &fresh_arena, &s->diag, "formatted", buffer, n);
  if (ok) {
    target_release(&guest.image);
    fresh = resolve(s, &guest);
    ok = fresh && (equivalent(initial, fresh) ||
      problem(s, "FMT_MISMATCH", NULL, "printing changed a checked declaration"));
  }
  arena_release(&fresh_arena);
  return ok;
}

int format_guest(const Guest *guest, Diag *diag, const char *text, size_t len,
                 int compare, FILE *out) {
  Store s = {0};
  Graph *initial;
  char *buffer;
  size_t n = 0;
  int status = 0;
  arena_init(&s.arena, GUEST_ARENA_BYTES);
  buffer = arena_alloc(&s.arena, SOURCE_MAX_BYTES + 2);
  if (!buffer) outside(&s, "OOM", "no space for the format buffer");
  initial = buffer ? resolve(&s, guest) : NULL;
  if (!initial || !render(initial, buffer, &n) || !recheck(&s, initial, buffer, n)) {
    if (!s.diag.set) problem(&s, "FMT_MISMATCH", NULL, "cannot verify the canonical view");
    *diag = s.diag;
    status = s.outside ? 2 : 1;
  } else if (compare) {
    if (len != n || (n && memcmp(text, buffer, n))) {
      diag_fail(diag, "FMT_DIFF", NULL, "run langc fmt and review the canonical source");
      status = 1;
    }
  } else if (fwrite(buffer, 1, n, out) != n) {
    diag_fail(diag, "IO", NULL, "cannot write formatted source");
    status = 2;
  }
  arena_release(&s.arena);
  return status;
}
