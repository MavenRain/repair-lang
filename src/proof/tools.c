/* Check the S7 manifest and the external command envelope. The complete
   bytes, including all opaque arguments, also enter the private tape. */
#include "proof/bundle.h"

static int ends_in(View v, const char *suffix) {
  size_t n = strlen(suffix);
  return v.n >= n && !memcmp(v.p+v.n-n, suffix, n);
}

static int next_line(Cursor *c, View *v) {
  const unsigned char *end = memchr(c->p, '\n', c->n);
  if (!end) return 0;
  v->p = c->p;
  v->n = (size_t)(end-c->p);
  c->p = end+1;
  c->n -= v->n+1;
  return 1;
}

int tool_pins(FileData tools) {
  static const struct { const char *suffix, *digest; } pins[] = {
    {"/bin/charon", "a15d6078729e8861fb9a41469b41b91861d5fbc8dae80c1b9f1d5014366242d4"},
    {"/bin/charon-driver", "3a489f5fd505cecbaaa5f90098cd654a2e2e44b03d1650cdf816c4c5679f1364"},
    {"/bin/langc", "e8daeb2d7b7c00717cb716126390e43c346568aae38242cf85d0f07c9426be9a"},
    {"/bin/rustc", "04088540fd121c2e83ba99d00050127bc6087f9bbe3776934982b69dbd11f677"}
  };
  enum { COUNT = sizeof pins/sizeof pins[0] };
  int seen[COUNT] = {0};
  unsigned i;
  Cursor c = cursor_of(tools);
  while (c.n) {
    View line;
    if (!next_line(&c, &line) || line.n < 68 || memcmp(line.p+64, "  /", 3) ||
        memchr(line.p, 0, line.n)) return 0;
    for (i = 0; i < 64; ++i) if (!strchr("0123456789abcdef", line.p[i])) return 0;
    for (i = 0; i < COUNT; ++i) if (ends_in(line, pins[i].suffix)) {
      if (seen[i] || memcmp(line.p, pins[i].digest, 64)) return 0;
      seen[i] = 1;
    }
  }
  for (i = 0; i < COUNT; ++i) if (!seen[i]) return 0;
  return 1;
}

static int argument(Cursor *c, View *v) {
  size_t i;
  if (!next_line(c, v) || v->n < 2 || v->p[0] != '"' || v->p[v->n-1] != '"') return 0;
  ++v->p;
  v->n -= 2;
  for (i = 0; i < v->n; ++i) {
    if (v->p[i] == '"' || v->p[i] < 32) return 0;
    if (v->p[i] == '\\' && (++i == v->n || v->p[i] < 32)) return 0;
  }
  return 1;
}

int command_kind(Cursor c, const char *name) {
  static const struct { const char *name, *binary, *first; } kinds[] = {
    {"toolchain", "/bin/charon", "toolchain-path"},
    {"executables", "/bin/shasum", "-a"},
    {"sysroot", "/bin/fd", "--absolute-path"},
    {"build", "/bin/fd", "--absolute-path"},
    {"sort", "/bin/sort", NULL},
    {"targets", "/bin/shasum", "-a"},
    {"verify", "/bin/shasum", "-a"},
    {"close", "/bin/shasum", "-a"},
    {"final", "/bin/shasum", "-a"},
    {"plan", "/build/m1", "plan"},
    {"apply", "/build/m1", "apply"},
    {"record", "/build/m1", "record"},
    {"diff", "/bin/diff", "-u"},
    {"patch", "/bin/patch", "-s"},
    {"charon", "/bin/charon", "rustc"},
    {"rust", "/bin/langc", "run"},
    {"direct", "/bin/langc", "run"},
    {"graph", "/bin/langc", "run"},
    {"readings", "/bin/langc", "--engine"},
    {"search", "/build/role-host", "search"},
    {"authorization", "/build/role-host", "apply_check"},
    {"validation", "/build/role-host", "apply_check"},
    {"selection", "/build/role-host", "replay"},
    {"combined", "/build/role-host", "replay"}
  };
  unsigned i;
  View cwd, binary, arg;
  if (!next_line(&c, &cwd) || !cwd.n || cwd.p[0] != '/' ||
      !argument(&c, &binary) || !binary.n || binary.p[0] != '/') return 0;
  for (i = 0; i < sizeof kinds/sizeof kinds[0]; ++i) if (!strcmp(kinds[i].name, name)) {
    if (!ends_in(binary, kinds[i].binary)) return 0;
    if (!kinds[i].first) return !c.n;
    if (!argument(&c, &arg) || !same_data(arg, bytes_of(kinds[i].first))) return 0;
    while (c.n) if (!argument(&c, &arg)) return 0;
    return 1;
  }
  return 0;
}
