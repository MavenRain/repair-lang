/* Translate the checked residual, retaining both arms. The byte reader
   independently evaluates the exact emitted image on the private frame. */
#include "proof/record.h"
#include "front/front.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define domain_source execution_laws
#define domain_source_len execution_length
#include "roles-execution.inc"
#undef domain_source
#undef domain_source_len

/* The role compiler embeds these exact inputs. Hash the bytes anew
   for this protocol. Its existing store and S7 tags remain separate. */
extern const unsigned char shared_source[], guard_source[];
extern const size_t shared_length, guard_length;

/* The extra laws are checked after the base guest, without changing
   either the search input or the generated verification program. */
static int check_extension(const Recorder *r, View guest) {
  Arena a;
  RoleBuild extra;
  Diag diag;
  char *text;
  unsigned i;
  int ok;
  if (guest.n >= SOURCE_MAX_BYTES || execution_length > SOURCE_MAX_BYTES-guest.n-1) return 0;
  text = malloc(guest.n+1+execution_length);
  if (!text) return 0;
  memcpy(text, guest.p, guest.n);
  text[guest.n] = '\n';
  memcpy(text+guest.n+1, execution_laws, execution_length);
  arena_init(&a, (size_t)1 << 30);
  diag_init(&diag);
  ok = role_compile(&a, text, guest.n+1+execution_length, &extra, &diag);
  for (i = 0; ok && i < ROLE_COUNT; ++i) {
    const RoleImage *m = r->build.images+i;
    ok = m->size == extra.images[i].size && !memcmp(m->bytes, extra.images[i].bytes, m->size);
  }
  arena_release(&a);
  free(text);
  return ok;
}

int prepare_roles(Recorder *r, View guest, const char *dir) {
  RoleBuild *m = &r->build;
  Claim *c = &r->b.t->claim;
  View images[ROLE_COUNT+1], guards[3], library, laws[4];
  Diag diag;
  unsigned i;
  diag_init(&diag);
  if (!role_compile(&r->arena, (const char *)guest.p, guest.n, m, &diag) ||
      !check_extension(r, guest)) return 0;
  for (i = 0; i < ROLE_COUNT; ++i) {
    char name[64];
    int k = snprintf(name, sizeof name, "%s.wasm", role_spec((Role)i)->name);
    images[i] = (View){m->images[i].bytes, m->images[i].size};
    if (k < 0 || (size_t)k >= sizeof name || !check_file(dir, name, images[i]) ||
        !remember(r, name, images[i])) return 0;
  }
  images[ROLE_COUNT] = (View){(const unsigned char *)m->verifier, m->length};
  if (!check_file(dir, "verify.lang", images[ROLE_COUNT]) ||
      !remember(r, "verify.lang", images[ROLE_COUNT])) return 0;
  guards[0] = (View){c->field[GUARDS].b, PIN_SIZE};
  guards[1] = (View){guard_source, guard_length};
  guards[2] = (View){execution_laws, execution_length};
  library = (View){shared_source, shared_length};
  laws[0] = guest;
  laws[1] = guards[2];
  laws[2] = library;
  laws[3] = guards[1];
  r->labels[0] = r->b.zero;
  r->labels[1] = r->b.one;
  for (i = 2; i < ROLE_CODES; ++i) r->labels[i] = fixed_wire(&r->b, i);
  return r->b.ok && remember(r, "shared domain", library) &&
         remember(r, "compiler obligations", guards[1]) &&
         remember(r, "trace laws", guards[2]) &&
         identity_of(r, LIBRARY, "shared", &library, 1) &&
         identity_of(r, GUARDS, "role guards", guards, 3) &&
         identity_of(r, ARTIFACTS, "roles and Errand", images, ROLE_COUNT+1) &&
         identity_of(r, LAWS, "checked role laws", laws, 4);
}

/* The restricted role algebra only compares words. A low 22-bit
   limb and two higher limbs suffice for exact equality on uint64_t. */
typedef struct { Wire lo, mid, hi; } Word;

static Word small(Builder *b, Wire v) {
  Word r = {v, b->zero, b->zero};
  return r;
}

static Word input_word(Builder *b, uint64_t x) {
  Word w;
  w.lo = fixed_wire(b, (F)(x & 4194303u));
  w.mid = x >> 22 ? fixed_wire(b, (F)((x >> 22) & 4194303u)) : b->zero;
  w.hi = x >> 44 ? fixed_wire(b, (F)(x >> 44)) : b->zero;
  return w;
}

static Wire equality(Builder *b, Word a, Word c) {
  Wire eq = equal_wire(b, a.lo, c.lo);
  if (a.mid.id != c.mid.id) {
    Wire e = equal_wire(b, a.mid, c.mid);
    eq = multiply(b, eq, e);
  }
  if (a.hi.id != c.hi.id) {
    Wire e = equal_wire(b, a.hi, c.hi);
    eq = multiply(b, eq, e);
  }
  return eq;
}

static Wire select_limb(Builder *b, Wire test, Wire a, Wire c) {
  return a.id == c.id ? a : choose(b, test, a, c);
}

static Word expression(Recorder *r, const Node *node, const Word *args,
                       unsigned count, unsigned depth, unsigned *fuel) {
  Builder *b = &r->b;
  Word a, c, branch;
  if (!b->ok || !node || depth >= ROLE_DEPTH || !*fuel) {
    b->ok = 0;
    return small(b, b->zero);
  }
  --*fuel;
  switch (node->tag) {
    case LABEL:
      if (node->value < ROLE_CODES) return small(b, r->labels[node->value]);
      break;
    case INPUT:
      if (node->value < count) return args[node->value];
      break;
    case EQUAL:
      a = expression(r, node->left, args, count, depth+1, fuel);
      c = expression(r, node->right, args, count, depth+1, fuel);
      if (b->ok && node->right->tag == LABEL && a.mid.id == b->zero.id && a.hi.id == b->zero.id)
        return small(b, is_value(b, a.lo, node->right->value));
      return small(b, equality(b, a, c));
    case CHOICE: {
      Word guard = expression(r, node->test, args, count, depth+1, fuel);
      Wire yes = b->ok && node->test->tag == EQUAL ? guard.lo : equality(b, guard, small(b, b->one));
      a = expression(r, node->left, args, count, depth+1, fuel);
      c = expression(r, node->right, args, count, depth+1, fuel);
      branch.lo = select_limb(b, yes, a.lo, c.lo);
      branch.mid = select_limb(b, yes, a.mid, c.mid);
      branch.hi = select_limb(b, yes, a.hi, c.hi);
      return branch;
    }
  }
  b->ok = 0;
  return small(b, b->zero);
}

int call_role(Recorder *r, Role role, Call *call) {
  const RoleSpec *spec = role_spec(role);
  const RoleImage *m;
  Builder *b = &r->b;
  unsigned i, j, fuel = ROLE_NODES;
  Word args[ROLE_FIELDS], out;
  WasmBounds bounds;
  unsigned char tape[8*(ROLE_FIELDS+1)];
  uint64_t actual;
  if (!spec || !b->ok) return 0;
  m = r->build.images+role;
  if (!role_eval(role, m->bytes, m->size, call->words, spec->fields, &actual, &bounds) ||
      actual != call->answer || actual >= ROLE_CODES) return 0;
  for (i = 0; i <= spec->fields; ++i) {
    uint64_t x = i == spec->fields ? actual : call->words[i];
    for (j = 0; j < 8; ++j) tape[8*i+j] = (unsigned char)(x >> (8*j));
    if (i < spec->fields) {
      args[i] = input_word(b, x);
      call->input[i] = args[i].lo;
    }
  }
  out = expression(r, m->root, args, spec->fields, 0, &fuel);
  assert_value(b, out.hi, 0);
  assert_value(b, out.mid, 0);
  assert_value(b, out.lo, (F)actual);
  call->result = out.lo;
  return b->ok && remember(r, spec->name, (View){tape, 8*(spec->fields+1u)});
}

int single_role(Recorder *r, const char *name, const char *file) {
  Builder *b = &r->b;
  uint64_t frame[ROLE_FIELDS+1];
  unsigned i, n;
  Wire picked = b->zero, other;
  Call call = {0};
  for (i = 0; i < ROLE_COUNT; ++i) if (!strcmp(name, role_spec((Role)i)->name)) break;
  if (i == ROLE_COUNT) return 0;
  n = role_spec((Role)i)->fields;
  if (!frames(file, n+1, frame)) return 0;
  memcpy(call.words, frame, n*sizeof *frame);
  call.answer = frame[n];
  if (!call_role(r, (Role)i, &call)) return 0;
  for (i = 0; i < 6; ++i) {
    Wire hit = is_value(b, call.result, i);
    picked = linear(b, picked, 1, hit, 1, 0);
  }
  other = linear(b, call.result, 1, b->zero, 0, P-4);
  return finish(b, choose(b, picked, b->one, other));
}
