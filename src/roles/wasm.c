/* Separate single-function images. Only a total word lookup is imported.
   Every label, local index and call operand here has a one-byte encoding. */
#include "roles/compiler.h"
#include <string.h>

enum { SECTION_TYPE = 1, SECTION_IMPORT = 2, SECTION_FUNCTION = 3,
       SECTION_EXPORT = 7, SECTION_CODE = 10 };

typedef struct {
  unsigned char *p;
  size_t size;
} Buffer;

static int bytes(Buffer *b, const void *p, size_t n) {
  if (!p || n > ROLE_BYTES - b->size) return 0;
  memcpy(b->p + b->size, p, n);
  b->size += n;
  return 1;
}

static int byte(Buffer *b, unsigned x) {
  if (x > 255 || b->size >= ROLE_BYTES) return 0;
  b->p[b->size++] = (unsigned char)x;
  return 1;
}

static int length(Buffer *b, size_t n) {
  if (n > ROLE_BYTES) return 0;
  while (n >= 128) {
    if (!byte(b, 128u | (unsigned)(n & 127u))) return 0;
    n >>= 7;
  }
  return byte(b, (unsigned)n);
}

static int name(Buffer *b, const char *s) {
  size_t n = strlen(s);
  return n < 128 && length(b, n) && bytes(b, s, n);
}

static int flush_section(Buffer *b, unsigned kind, Buffer *part) {
  if (!byte(b, kind) || !length(b, part->size) || !bytes(b, part->p, part->size)) return 0;
  part->size = 0;
  return 1;
}

static int expr(Buffer *b, const Node *n, unsigned depth, unsigned *fuel) {
  if (!n || depth >= ROLE_DEPTH || !*fuel) return 0;
  --*fuel;
  switch (n->tag) {
    case LABEL:
      return n->value < ROLE_CODES && byte(b, 0x42) && byte(b, n->value);
    case INPUT:
      return n->value < ROLE_FIELDS && byte(b, 0x20) && byte(b, n->value);
    case EQUAL:
      return expr(b, n->left, depth + 1, fuel) && expr(b, n->right, depth + 1, fuel) &&
             byte(b, 0x51) && byte(b, 0xad);
    case CHOICE:
      return expr(b, n->test, depth + 1, fuel) && byte(b, 0x42) && byte(b, 1) &&
             byte(b, 0x51) && byte(b, 0x04) && byte(b, 0x7e) &&
             expr(b, n->left, depth + 1, fuel) && byte(b, 0x05) &&
             expr(b, n->right, depth + 1, fuel) && byte(b, 0x0b);
  }
  return 0;
}

static int function(Buffer *body, const RoleSpec *spec, const Node *root) {
  unsigned i, fuel = ROLE_NODES;
  if (!byte(body, 1) || !byte(body, spec->fields) || !byte(body, 0x7e)) return 0;
  for (i = 0; i < spec->fields; ++i) {
    if (!byte(body, 0x42) || !byte(body, i) || !byte(body, 0x10) || !byte(body, 0) ||
        !byte(body, 0x21) || !byte(body, i)) return 0;
  }
  return expr(body, root, 0, &fuel) && byte(body, 0x0b);
}

int role_encode(Arena *a, RoleImage *m) {
  static const unsigned char header[] = {0,97,115,109,1,0,0,0};
  static const unsigned char types[] = {2,0x60,1,0x7e,1,0x7e,0x60,0,1,0x7e};
  const RoleSpec *s;
  Buffer b = {0}, v = {0}, body = {0};
  uint64_t zeros[ROLE_FIELDS] = {0}, reply;
  if (!a || !m || !(s = role_spec(m->role))) return 0;
  b.p = arena_alloc(a, ROLE_BYTES);
  v.p = arena_alloc(a, ROLE_BYTES);
  body.p = arena_alloc(a, ROLE_BYTES);
  if (!b.p || !v.p || !body.p || !bytes(&b, header, sizeof header) ||
      !bytes(&v, types, sizeof types) || !flush_section(&b, SECTION_TYPE, &v) ||
      !byte(&v, 1) || !name(&v, "repair") || !name(&v, s->lookup) ||
      !byte(&v, 0) || !byte(&v, 0) || !flush_section(&b, SECTION_IMPORT, &v) ||
      !byte(&v, 1) || !byte(&v, 1) || !flush_section(&b, SECTION_FUNCTION, &v) ||
      !byte(&v, 1) || !name(&v, s->name) || !byte(&v, 0) || !byte(&v, 1) ||
      !flush_section(&b, SECTION_EXPORT, &v) ||
      !function(&body, s, m->root) || !byte(&v, 1) || !length(&v, body.size) ||
      !bytes(&v, body.p, body.size) || !flush_section(&b, SECTION_CODE, &v)) return 0;
  if (!role_eval(m->role, b.p, b.size, zeros, s->fields, &reply, &m->bounds)) return 0;
  m->bytes = b.p;
  m->size = b.size;
  return 1;
}
