/* Independent check of the known M0 span. Read the planted input as data.
   No Rust tools, site search, candidate files or proof driver run here. */
#include "front/check.h"
#include "front/front.h"
#include "store/hash.h"
#include <stdio.h>
#include <string.h>

enum { BEGIN_DECL = 118, BEGIN_SITE = 169, BEGIN_OP = 171, END_OP = 173,
       END_SITE = 179, END_DECL = 232 };
static const char profile[] = "2021+overflow";

typedef struct {
  char *data;
  size_t length;
} Input;

static int read_input(Arena *arena, const char *path, Input *out) {
  FILE *f;
  int ok;
  out->data = arena_alloc(arena, SOURCE_MAX_BYTES + 1u);
  if (!out->data || !(f = fopen(path, "rb"))) return 0;
  out->length = fread(out->data, 1, SOURCE_MAX_BYTES + 1u, f);
  ok = !ferror(f) && feof(f) && out->length <= SOURCE_MAX_BYTES;
  return fclose(f) == 0 && ok;
}

static const Value *named(Machine *m, const char *name) {
  uint32_t i;
  for (i = 0; i < m->def_count; i++)
    if (strcmp(m->defs[i].name, name) == 0) return def_value(m, i);
  return NULL;
}

static int point(const Machine *m, const Value *v, const char *name, uint32_t n) {
  return val_is(v, OP_CTOR) && v->inst < m->ctor_count && v->argc == n &&
         strcmp(m->ctors[v->inst].name, name) == 0;
}

static int read_bytes(const Machine *m, const Value *v, unsigned char *out, size_t n) {
  size_t i;
  if (!point(m, v, "bytes", 1)) return 0;
  v = v->args[0];
  for (i = 0; i < n; i++) {
    const Value *b;
    if (!val_is(v, OP_CONS) || v->argc != 2u) return 0;
    b = v->args[0];
    if (!b || b->kind != VAL_NAT || b->nat > 255u) return 0;
    out[i] = (unsigned char)b->nat;
    v = v->args[1];
  }
  return val_is(v, OP_NIL);
}

static int digest_is(const unsigned char *bytes, const char *tag) {
  static const char digits[] = "0123456789abcdef";
  size_t i;
  if (!valid_hash(tag)) return 0;
  for (i = 0; i < 32; i++) {
    if (digits[bytes[i] >> 4] != tag[7 + i * 2] ||
        digits[bytes[i] & 15u] != tag[8 + i * 2]) return 0;
  }
  return 1;
}

static int digest_of(const char *start, size_t n, const unsigned char *expected) {
  Sha256 hash;
  StoreHash out;
  sha_init(&hash);
  if (!sha_update(&hash, start, n)) return 0;
  sha_finish(&hash, &out);
  return digest_is(expected, out.tag);
}

/* Both occurrences must match. This fixture has two parameters and no
   shadowing. A real resolver must establish those facts for fresh Rust. */
static int argument(const Machine *m, const Value *expr, const char *declared,
                    size_t n, const char *used, const char *ty) {
  const Value *tree;
  unsigned char name[5], type[3], label[3];
  if (n > sizeof name || !point(m, expr, "scoped", 5) ||
      !point(m, expr->args[3], "targetTy", 2)) return 0;
  tree = expr->args[4];
  return point(m, tree, "fork", 3) &&
         point(m, tree->args[1], "leaf", 2) && point(m, tree->args[2], "leaf", 2) &&
         read_bytes(m, tree->args[1]->args[1], name, n) &&
         read_bytes(m, tree->args[2]->args[1], type, sizeof type) &&
         read_bytes(m, expr->args[3]->args[1], label, sizeof label) &&
         memcmp(name, declared, n) == 0 && memcmp(name, used, n) == 0 &&
         memcmp(type, ty, sizeof type) == 0 && memcmp(label, "u32", sizeof label) == 0 &&
         memcmp(type, label, sizeof type) == 0;
}

static int check_bindings(Machine *m, const Input *input) {
  unsigned char scope[7], target[4];
  const char *d = input->data + BEGIN_DECL;
  const Value *site = named(m, "m0Location");
  return point(m, site, "writable", 5) &&
         point(m, site->args[2], "scopeAt", 3) && point(m, site->args[3], "targetTy", 2) &&
         read_bytes(m, site->args[2]->args[2], scope, sizeof scope) &&
         read_bytes(m, site->args[3]->args[1], target, sizeof target) &&
         memcmp(scope, d + 7, sizeof scope) == 0 && memcmp(target, "bool", sizeof target) == 0 &&
         argument(m, named(m, "m0Left"), d + 15, 1, input->data + BEGIN_SITE, d + 18) &&
         argument(m, named(m, "m0Right"), d + 23, 5, input->data + END_OP + 1, d + 30);
}

static int check_pins(Machine *m, const Input *input, const Input *laws) {
  unsigned char assumptions[64 + sizeof profile - 1], driver[32], claim[32], site[4], law[10];
  const Value *frozen = named(m, "boundedClaim");
  const Value *open = named(m, "requiredCheck");
  return point(m, frozen, "frozenSpec", 3) && point(m, open, "checkWith", 4) &&
         read_bytes(m, frozen->args[1], claim, sizeof claim) &&
         read_bytes(m, frozen->args[2], assumptions, sizeof assumptions) &&
         read_bytes(m, open->args[2], law, sizeof law) && memcmp(law, "lawBounded", sizeof law) == 0 &&
         val_is(open->args[3], OP_PACK) && open->args[3]->argc == 2u &&
         read_bytes(m, open->args[3]->args[0], driver, sizeof driver) &&
         read_bytes(m, named(m, "m0Range"), site, sizeof site) &&
         site[0] == BEGIN_SITE && site[1] == END_SITE && site[2] == BEGIN_OP && site[3] == END_OP &&
         digest_of(laws->data, laws->length, claim) &&
         digest_of(input->data, input->length, assumptions) &&
         digest_of(input->data + BEGIN_SITE, END_SITE - BEGIN_SITE, assumptions + 32) &&
         memcmp(assumptions + 64, profile, sizeof profile - 1) == 0 &&
         digest_is(driver, "sha256:14cec639b62630c62dcddc86cc1210315149a375702d5db8ecfe63c01a2a5d31");
}

/* Check the real revision, including all bytes on both sides of the hole. */
static int declaration(const Machine *m, const Value *program, const Input *input,
                       const char *token) {
  unsigned char body[END_DECL - BEGIN_DECL], config[sizeof profile - 1];
  const size_t left = BEGIN_OP - BEGIN_DECL, right = END_DECL - END_OP;
  size_t n = strlen(token);
  const Value *revision;
  if (n > END_OP - BEGIN_OP || !point(m, program, "programAt", 3)) return 0;
  revision = program->args[1];
  return point(m, revision, "revisionAt", 3) &&
         read_bytes(m, revision->args[1], body, left + n + right) &&
         read_bytes(m, revision->args[2], config, sizeof config) &&
         memcmp(config, profile, sizeof config) == 0 &&
         memcmp(body, input->data + BEGIN_DECL, left) == 0 &&
         memcmp(body + left, token, n) == 0 &&
         memcmp(body + left + n, input->data + END_OP, right) == 0;
}

static int check_rows(Machine *m, const Input *input) {
  static const char *const tokens[] = {"<", "<=", ">", ">=", "==", "!="};
  const Value *rows = named(m, "candidates");
  const Value *original = named(m, "m0Source");
  size_t i, baseline = 0;
  if (!declaration(m, original, input, "<=")) return 0;
  for (i = 0; i < sizeof tokens / sizeof tokens[0]; i++) {
    const Value *record, *result, *q;
    if (!val_is(rows, OP_CONS) || rows->argc != 2u) return 0;
    record = rows->args[0];
    if (!val_is(record, OP_PACK) || record->argc != 2u) return 0;
    result = record->args[1];
    if (!val_is(result, OP_PACK) || result->argc != 2u) return 0;
    result = result->args[0];
    if (!val_is(result, OP_PACK) || result->argc != 2u) return 0;
    q = result->args[0];
    if (!point(m, result->args[1], "stillOwes", 6) || !declaration(m, q, input, tokens[i])) {
      fprintf(stderr, "bounded row %zu differs for %s\n", i, tokens[i]);
      return 0;
    }
    if (conv_values(m, 0, original, q)) baseline++;
    if (m->diag->set) return 0;
    rows = rows->args[1];
  }
  return val_is(rows, OP_NIL) && baseline == 1u;
}

int main(void) {
  Arena arena;
  Machine m;
  Diag diag;
  DeclList decls = {0};
  Input input, laws, guest;
  const char *path = "examples/bounded.lang";
  int ok;
  arena_init(&arena, (size_t)1u << 30);
  diag_init(&diag);
  ok = read_input(&arena, "test/fixtures/m1/counter.rs", &input) &&
       input.length >= END_DECL && memcmp(input.data + BEGIN_SITE, "n <= limit", 10) == 0 &&
       read_input(&arena, "test/fixtures/m1/counter.lang", &laws) &&
       read_input(&arena, path, &guest) &&
       front_load(&arena, path, guest.data, guest.length, &decls, &diag) &&
       check_program(&arena, &decls, &m, &diag) && check_pins(&m, &input, &laws) &&
       check_bindings(&m, &input) && check_rows(&m, &input) && !diag.set;
  if (diag.set) diag_print(&diag, stderr);
  arena_release(&arena);
  if (!ok) {
    fputs("M0 source, pins or comparison rows differ\n", stderr);
    return 1;
  }
  return puts("M0 declaration and pins: six rows, one unchanged, all open") < 0 ? 2 : 0;
}
