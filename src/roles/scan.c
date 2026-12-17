/* A deliberately smaller instruction set than the scalar profile.
   This reader has no access to the compiler tree. Only a straight-line
   prologue can call an import. It reads each slot exactly once. */
#include "roles/roles.h"
#include <string.h>

const RoleSpec *role_spec(Role role) {
  static const RoleSpec specs[] = {
    {"roleSearch", "search", "proposal", "targetSearch", 12},
    {"roleApply", "apply_check", "application", "targetApply", 8},
    {"roleReplay", "replay", "comparison", "targetReplay", 16}
  };
  return (unsigned)role < ROLE_COUNT ? &specs[role] : NULL;
}

typedef struct {
  const unsigned char *data;
  size_t len;
} Input;

static int pop(Input *s, unsigned *v) {
  if (!s->len) return 0;
  *v = *s->data++;
  --s->len;
  return 1;
}

static int expect(Input *s, unsigned want) {
  unsigned b;
  return pop(s, &b) && b == want;
}

static int literal(Input *s, const void *p, size_t n) {
  if (n > s->len || memcmp(s->data, p, n)) return 0;
  s->data += n;
  s->len -= n;
  return 1;
}

/* Only section and body lengths can occupy more than one byte. */
static int span(Input *s, Input *child) {
  size_t n = 0;
  unsigned i;
  for (i = 0; i < 3; ++i) {
    unsigned b;
    if (!pop(s, &b)) return 0;
    n |= (size_t)(b & 127u) << (7u * i);
    if (b < 128u) {
      if (!b || n > s->len) return 0;
      child->data = s->data;
      child->len = n;
      s->data += n;
      s->len -= n;
      return 1;
    }
  }
  return 0;
}

static int name(Input *s, const char *word) {
  size_t n = strlen(word);
  return n < 128 && expect(s, (unsigned)n) && literal(s, word, n);
}

static int section(Input *s, unsigned id, Input *part) {
  return expect(s, id) && span(s, part) && expect(part, 1);
}

static int layout(Input *s, const RoleSpec *spec, Input *body) {
  static const unsigned char prefix[] = {
    0,97,115,109,1,0,0,0,
    1,10,2,0x60,1,0x7e,1,0x7e,0x60,0,1,0x7e
  };
  Input v;
  return literal(s, prefix, sizeof prefix) &&
         section(s, 2, &v) && name(&v, "repair") && name(&v, spec->lookup) &&
         expect(&v, 0) && expect(&v, 0) && !v.len &&
         section(s, 3, &v) && expect(&v, 1) && !v.len &&
         section(s, 7, &v) && name(&v, spec->name) && expect(&v, 0) && expect(&v, 1) && !v.len &&
         section(s, 10, &v) && !s->len && span(&v, body) && !v.len &&
         expect(body, 1) && expect(body, spec->fields) && expect(body, 0x7e);
}

typedef enum { RAW, FINITE, BIT } Kind;
typedef struct { uint64_t word; Kind kind; } Slot;
typedef struct {
  Input body;
  const uint64_t *fields;
  unsigned count, used;
  WasmBounds bounds;
} Reader;

static int prologue(Reader *r) {
  unsigned i;
  for (i = 0; i < r->count; ++i) {
    if (!expect(&r->body, 0x42) || !expect(&r->body, i) ||
        !expect(&r->body, 0x10) || !expect(&r->body, 0) ||
        !expect(&r->body, 0x21) || !expect(&r->body, i)) return 0;
  }
  r->bounds.functions = 1;
  r->bounds.max_locals = r->count;
  r->bounds.max_stack = 1;
  r->bounds.max_steps = 3u * r->count;
  return 1;
}

/* A nested result block must leave one i64 above its entry height.
   Outer operands cannot be consumed inside either arm. BIT is an i32.
   FINITE is an i64 below ROLE_CODES on every path, including dead arms. */
static int block(Reader *r, unsigned base, unsigned depth, unsigned end, Slot *result) {
  Slot stack[WASM_STACK_MAX];
  unsigned n = 0, op;
  if (depth > ROLE_DEPTH || base >= WASM_STACK_MAX) return 0;
  if (depth > r->bounds.max_control) r->bounds.max_control = depth;
  while (r->bounds.max_steps < ROLE_STEPS && pop(&r->body, &op)) {
    unsigned b;
    ++r->bounds.max_steps;
    if (op == end) {
      if (n != 1 || stack[0].kind == BIT) return 0;
      *result = stack[0];
      return 1;
    }
    switch (op) {
      case 0x20: /* local.get */
        if (base + n >= WASM_STACK_MAX || !pop(&r->body, &b) || b >= r->count) return 0;
        r->used |= 1u << b;
        stack[n].kind = RAW;
        stack[n++].word = r->fields[b];
        break;
      case 0x42: /* i64.const, canonical one-byte nonnegative label */
        if (base + n >= WASM_STACK_MAX || !pop(&r->body, &b) || b >= ROLE_CODES) return 0;
        stack[n].kind = FINITE;
        stack[n++].word = b;
        break;
      case 0x51: /* i64.eq */
        if (n < 2 || stack[n-2].kind == BIT || stack[n-1].kind == BIT) return 0;
        stack[n-2].word = stack[n-2].word == stack[n-1].word;
        stack[n-2].kind = BIT;
        --n;
        break;
      case 0xad: /* i64.extend_i32_u */
        if (!n || stack[n-1].kind != BIT) return 0;
        stack[n-1].kind = FINITE;
        break;
      case 0x04: {
        Slot yes, no;
        if (!n || stack[n-1].kind != BIT || !expect(&r->body, 0x7e)) return 0;
        if (!block(r, base + n - 1, depth + 1, 0x05, &yes) ||
            !block(r, base + n - 1, depth + 1, 0x0b, &no)) return 0;
        stack[n-1].word = stack[n-1].word ? yes.word : no.word;
        stack[n-1].kind = yes.kind == FINITE && no.kind == FINITE ? FINITE : RAW;
        break;
      }
      default: return 0;
    }
    if (base + n > r->bounds.max_stack) r->bounds.max_stack = base + n;
  }
  return 0;
}

int role_eval(Role role, const unsigned char *bytes, size_t len, const uint64_t *words,
              size_t count, uint64_t *answer, WasmBounds *bounds) {
  const RoleSpec *spec = role_spec(role);
  Input file = {bytes, len};
  Reader r = {0};
  Slot result;
  if (!spec || !bytes || !words || !answer || !bounds || len > ROLE_BYTES ||
      count != spec->fields || count > ROLE_FIELDS || !layout(&file, spec, &r.body)) return 0;
  r.fields = words;
  r.count = spec->fields;
  if (!prologue(&r) || !block(&r, 0, 0, 0x0b, &result) || r.body.len ||
      r.used != (1u << r.count) - 1u || result.kind != FINITE || result.word >= ROLE_CODES)
    return 0;
  *answer = result.word;
  *bounds = r.bounds;
  return 1;
}
