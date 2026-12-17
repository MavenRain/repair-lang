#include "roles/compiler.h"
#include "front/front.h"
#include <string.h>

static int publish(const char *dir, const char *name, const char *suffix,
                   const void *data, size_t size) {
  char path[4096];
  FILE *file;
  int n = snprintf(path, sizeof path, "%s/%s.%s", dir, name, suffix);
  int ok;
  if (n < 0 || (size_t)n >= sizeof path || !(file = fopen(path, "wb"))) return 0;
  ok = fwrite(data, 1, size, file) == size && !ferror(file);
  return fclose(file) == 0 && ok;
}

static int write_roles(const RoleBuild *build, const char *dir, FILE *out) {
  unsigned i;
  for (i = 0; i < ROLE_COUNT; ++i) {
    const RoleImage *image = &build->images[i];
    const RoleSpec *spec = role_spec(image->role);
    if (!spec || !publish(dir, spec->name, "wasm", image->bytes, image->size)) return 0;
    if (fprintf(out, "%s.wasm %s bytes=%zu imports=1 fields=%u stack=%u depth=%u steps=%u\n",
                spec->name, image->digest.tag, image->size, spec->fields, image->bounds.max_stack,
                image->bounds.max_control, image->bounds.max_steps) < 0) return 0;
  }
  return publish(dir, "verify", "lang", build->verifier, build->length) &&
         fprintf(out, "verify.lang bytes=%zu guest=%s library=%s\n", build->length,
                 build->guest.tag, build->library.tag) >= 0 && !ferror(out);
}

int roles_command(int argc, char **argv, FILE *out, FILE *err) {
  FILE *in;
  Arena a;
  Diag diag;
  size_t n;
  RoleBuild build;
  char *text;
  int status = 0;
  if (argc != 2 || !argv[0][0] || !argv[1][0]) {
    fputs("usage: langc targets PROGRAM DIRECTORY\n", err);
    return 2;
  }
  in = fopen(argv[0], "rb");
  if (!in) {
    fputs("langc: IO: cannot open repair program\n", err);
    return 2;
  }
  arena_init(&a, (size_t)1 << 30);
  diag_init(&diag);
  text = arena_alloc(&a, SOURCE_MAX_BYTES + 1);
  n = text ? fread(text, 1, SOURCE_MAX_BYTES + 1, in) : 0;
  if (!text || ferror(in) || n > SOURCE_MAX_BYTES) status = 2;
  if (fclose(in)) status = 2;
  if (status) {
    fputs("langc: IO: missing or oversized repair program\n", err);
  } else if (!role_compile(&a, text, n, &build, &diag)) {
    if (!diag.set) diag_fail(&diag, "REFUSE_ROLE", NULL, "cannot compile roles");
    diag_print(&diag, err);
    status = 1;
  } else if (!write_roles(&build, argv[1], out)) {
    fputs("langc: IO: cannot write target bundle\n", err);
    status = 2;
  }
  arena_release(&a);
  return status;
}
