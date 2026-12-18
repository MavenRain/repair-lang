/* Only this executable reads programs and private records. */
#include "proof/record.h"
#include "front/front.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

View bytes_of(const char *s) {
  View v = {(const unsigned char *)s, strlen(s)};
  return v;
}

int skip(Cursor *c, const char *s) {
  size_t n = strlen(s);
  if (n > c->n || memcmp(c->p, s, n)) return 0;
  c->p += n;
  c->n -= n;
  return 1;
}

int decimal(Cursor *c, uint64_t *out) {
  uint64_t v = 0;
  unsigned count = 0;
  while (c->n && *c->p >= '0' && *c->p <= '9') {
    unsigned d = *c->p - '0';
    if ((count && v == 0) || v > (UINT64_MAX - d) / 10u) return 0;
    v = v*10u + d;
    ++count;
    ++c->p;
    --c->n;
  }
  if (!count) return 0;
  *out = v;
  return 1;
}

int vector(Cursor *c, unsigned n, uint64_t *out) {
  unsigned i;
  if (!n || n > ROLE_FIELDS+1) return 0;
  for (i = 0; i < n; ++i)
    if (!decimal(c, out+i) || !skip(c, i+1 < n ? "," : "\n")) return 0;
  return 1;
}

int frames(const char *file, unsigned n, uint64_t *out) {
  Buffer raw = {0};
  Cursor c;
  int ok;
  if (!read_bound(file, 512, &raw)) return 0;
  c = (Cursor){raw.p, raw.n};
  ok = vector(&c, n, out) && !c.n;
  free(raw.p);
  return ok;
}

int remember(Recorder *r, const char *tag, View v) {
  return note(r->b.t, tag, v);
}

int identity_of(Recorder *r, ClaimField kind, const char *tag, const View *v, size_t n) {
  return (unsigned)kind < HASH_COUNT && digest(&r->hash, tag, v, n, r->b.t->claim.field+kind);
}

int check_file(const char *dir, const char *name, View v) {
  Buffer b = {0};
  int ok = bound_in(dir, name, v.n, &b) && b.n == v.n && !memcmp(b.p, v.p, b.n);
  free(b.p);
  return ok;
}

static int command(Recorder *r, int n, char **args) {
  Buffer guest = {0}, exe = {0};
  View program, code;
  int ok;
  if ((n != 7 && n != 6) || !read_bound(args[3], SOURCE_MAX_BYTES, &guest)) return 0;
  program = (View){guest.p, guest.n};
  ok = !memchr(guest.p, 0, guest.n) &&
       read_bound(args[0], 16777216, &exe);
  code = (View){exe.p, exe.n};
  ok = ok && identity_of(r, GUEST, "guest", &program, 1) &&
       identity_of(r, GUARDS, "recorder executable", &code, 1) &&
       remember(r, "guest", program) && remember(r, "kind", bytes_of(args[1]));
  free(exe.p);
  if (ok && n == 7 && !strcmp(args[1], "scalar"))
    ok = scalar(r, program, args[4], args[5], args[6]);
  else if (ok && n == 7 && !strcmp(args[1], "role"))
    ok = prepare_roles(r, program, args[4]) && single_role(r, args[5], args[6]);
#ifdef S8_M1
  else if (ok && n == 6 && !strcmp(args[1], "search"))
    ok = prepare_roles(r, program, args[4]) && search_run(r, args[5]);
#endif
  else ok = 0;
  free(guest.p);
  return ok;
}

int record_trace(Trace *t, int argc, char **argv) {
  Recorder r = {0};
  int ok;
  arena_init(&r.arena, (size_t)1 << 30);
  ok = t && start(&r.b, t) && hash_init(&r.hash, SHA2_512) && command(&r, argc, argv);
  arena_release(&r.arena);
  hash_clear(&r.hash);
  return ok;
}
