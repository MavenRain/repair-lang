/* Compile the same checked tree into ordinary Errand definitions.
   Only bounded integer labels and fixed identifiers enter generated text. */
#include "roles/compiler.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define domain_source abi
#define domain_source_len abi_size
#include "roles-abi.inc"
#undef domain_source
#undef domain_source_len
#define domain_source laws
#define domain_source_len laws_size
#include "roles-laws.inc"
#undef domain_source
#undef domain_source_len
#define domain_source runtime
#define domain_source_len runtime_size
#include "roles-verify.inc"
#undef domain_source
#undef domain_source_len
#define domain_source library
#define domain_source_len library_size
#include "roles-run.inc"
#undef domain_source
#undef domain_source_len

enum { VERIFIER_CAP = 1048576 };
typedef struct { char *data; size_t n; } Text;

static int append(Text *s, const void *data, size_t n) {
  if (n > VERIFIER_CAP - s->n || memchr(data, 0, n)) return 0;
  memcpy(s->data + s->n, data, n);
  s->n += n;
  s->data[s->n] = 0;
  return 1;
}

static int emit(Text *s, const char *fmt, ...) {
  va_list ap;
  int n;
  va_start(ap, fmt);
  n = vsnprintf(s->data + s->n, VERIFIER_CAP + 1 - s->n, fmt, ap);
  va_end(ap);
  if (n < 0 || (size_t)n > VERIFIER_CAP - s->n) return 0;
  s->n += (size_t)n;
  return 1;
}

static int expr(Text *s, const Node *n, unsigned depth, unsigned *fuel) {
  if (!n || depth >= ROLE_DEPTH || !*fuel) return 0;
  --*fuel;
  switch (n->tag) {
    case LABEL:
      return n->value < ROLE_CODES && emit(s, "%u", n->value);
    case INPUT:
      return n->value < ROLE_FIELDS && emit(s, "(slotInput xs %u)", n->value);
    case EQUAL:
      return emit(s, "(boolIf (intEq ") && expr(s, n->left, depth + 1, fuel) &&
             emit(s, " ") && expr(s, n->right, depth + 1, fuel) && emit(s, ") 1 0)");
    case CHOICE:
      return emit(s, "(boolIf (intEq 1 ") && expr(s, n->test, depth + 1, fuel) &&
             emit(s, ") ") && expr(s, n->left, depth + 1, fuel) &&
             emit(s, " ") && expr(s, n->right, depth + 1, fuel) && emit(s, ")");
  }
  return 0;
}

/* Link the pinned effects and diff operations. Exclude the hand-written
   scheduler, selector, entry point and comparison. No acceptance table. */
static int effects(Text *s) {
  const char *start = (const char *)library;
  const char *end = strstr(start, "\ndef Batch :");
  const char *diff = strstr(start, "\ndef diffVector :");
  const char *once = strstr(start, "\ndef runOnce :");
  if (memchr(start, 0, library_size) || !end || !diff || !once || end >= diff || diff >= once)
    return 0;
  return append(s, start, (size_t)(end - start)) && append(s, diff, (size_t)(once - diff)) &&
         emit(s, "\n");
}

int role_errand(Arena *a, RoleBuild *out) {
  unsigned i;
  Text s = {0};
  s.data = arena_alloc(a, VERIFIER_CAP + 1);
  if (!s.data || !append(&s, abi, abi_size) ||
      !emit(&s, "\ndef guestDigest : Text := \"%s\"\ndef sharedDigest : Text := \"%s\"\n",
            out->guest.tag, out->library.tag) ||
      !emit(&s, "def guardDigest : Text := \"%s\"\n", out->guards.tag)) return 0;
  for (i = 0; i < ROLE_COUNT; ++i) {
    const RoleImage *r = &out->images[i];
    const RoleSpec *spec = role_spec(r->role);
    unsigned fuel = ROLE_NODES;
    if (!spec || !emit(&s, "def %sDigest : Text := \"%s\"\n", spec->errand, r->digest.tag) ||
        !emit(&s, "def %s : List Int -> Int := fun (xs : List Int) => boolIf (hasArity %u xs) ",
              spec->errand, spec->fields) ||
        !expr(&s, r->root, 0, &fuel) || !emit(&s, " 15\n")) return 0;
  }
  if (!append(&s, laws, laws_size) || !emit(&s, "\n") || !effects(&s) ||
      !append(&s, runtime, runtime_size)) return 0;
  out->verifier = s.data;
  out->length = s.n;
  return 1;
}
