/* A closed Wasm profile. Decode instructions, keep their stack types
   and prove the divisor of each unsigned divide or remainder nonzero.
   Unknown sections, instructions and encodings fail closed. */
#include "notrap.h"

#include <string.h>

typedef struct {
  const unsigned char *at;
  size_t left;
} Bytes;

static int byte(Bytes *src, unsigned *out) {
  if (src->left == 0)
    return 0;
  *out = *src->at++;
  src->left--;
  return 1;
}

static int take(Bytes *src, unsigned value) {
  unsigned b;
  return byte(src, &b) && b == value;
}

static int u32(Bytes *src, uint32_t *out) {
  uint32_t value = 0;
  unsigned i;
  for (i = 0; i < 5u; i++) {
    unsigned b;
    if (!byte(src, &b) || (i == 4u && b > 15u))
      return 0;
    value |= (uint32_t)(b & 127u) << (7u * i);
    if (b < 128u) {
      if (i != 0 && b == 0)
        return 0;
      *out = value;
      return 1;
    }
  }
  return 0;
}

/* For an i64 constant only zero versus nonzero matters. The tenth
   byte has one payload bit and six copies of its sign bit. */
static int signed_word(Bytes *src, int *nonzero) {
  unsigned i, previous = 0;
  for (i = 0; i < 10u; i++) {
    unsigned b;
    if (!byte(src, &b) || (i == 9u && b != 0 && b != 127u))
      return 0;
    if (b < 128u) {
      if (i != 0 && ((b == 0 && !(previous & 64u)) || (b == 127u && (previous & 64u))))
        return 0;
      *nonzero = i != 0 || b != 0;
      return 1;
    }
    previous = b;
  }
  return 0;
}

static int span(Bytes *src, Bytes *part) {
  uint32_t n;
  if (!u32(src, &n) || n > src->left)
    return 0;
  part->at = src->at;
  part->left = n;
  src->at += n;
  src->left -= n;
  return 1;
}

static int section(Bytes *src, unsigned id, Bytes *part, uint32_t count) {
  uint32_t n;
  return take(src, id) && span(src, part) && u32(part, &n) && n == count;
}

typedef enum {
  WORD,
  LOCAL_WORD,
  NONZERO_WORD,
  ZERO_BIT,
  BOOL32,
  ZERO_TEST32
} Kind;

typedef struct {
  Kind kind;
  uint32_t local;
} Operand;

static int word(Operand slot) {
  return slot.kind != BOOL32 && slot.kind != ZERO_TEST32;
}

static int binary(Operand *s, uint32_t *height, unsigned op) {
  Operand left, right;
  Kind kind = WORD;
  if (*height < 2u)
    return 0;
  left = s[*height - 2u];
  right = s[*height - 1u];
  if (!word(left) || !word(right))
    return 0;
  switch (op) {
    case 0x51: /* i64.eq */
    case 0x58: /* i64.le_u */
    case 0x5a: /* i64.ge_u */
      kind = BOOL32;
      break;
    case 0x7c: /* i64.add */
    case 0x7d: /* i64.sub */
    case 0x7e: /* i64.mul */
      break;
    case 0x80: /* i64.div_u */
    case 0x82: /* i64.rem_u */
      if (right.kind != NONZERO_WORD)
        return 0;
      break;
    case 0x84: /* d | extend(d == 0) */
      if (left.kind != LOCAL_WORD || right.kind != ZERO_BIT || left.local != right.local)
        return 0;
      kind = NONZERO_WORD;
      break;
    default:
      return 0;
  }
  (*height)--;
  s[*height - 1u].kind = kind;
  return 1;
}

/* Only structured, two-arm ifs with empty boundaries may branch.
   Local assignments consume the whole stack. A saved local operand
   therefore cannot survive a write that invalidates its zero test. */
static int instructions(Bytes *src, uint32_t locals, WasmBounds *bounds) {
  Operand stack[WASM_STACK_MAX];
  unsigned char seen_else[WASM_CONTROL_MAX];
  uint32_t height = 0, depth = 0, steps = 0;
  while (src->left != 0) {
    unsigned op;
    uint32_t index;
    int nz;
    if (steps >= WASM_STEPS_MAX || !byte(src, &op))
      return 0;
    steps++;
    switch (op) {
      case 0x20: /* local.get */
        if (height >= WASM_STACK_MAX || !u32(src, &index) || index >= locals)
          return 0;
        stack[height].kind = LOCAL_WORD;
        stack[height++].local = index;
        break;
      case 0x21: /* local.set */
        if (height != 1 || !word(stack[0]) || !u32(src, &index) || index >= locals)
          return 0;
        height = 0;
        break;
      case 0x42: /* i64.const */
        if (height >= WASM_STACK_MAX || !signed_word(src, &nz))
          return 0;
        stack[height].local = 0;
        stack[height++].kind = nz ? NONZERO_WORD : WORD;
        break;
      case 0x50: /* i64.eqz */
        if (height == 0 || !word(stack[height - 1u]))
          return 0;
        stack[height - 1u].kind = stack[height - 1u].kind == LOCAL_WORD ? ZERO_TEST32 : BOOL32;
        break;
      case 0xad: /* i64.extend_i32_u */
        if (height == 0 || word(stack[height - 1u]))
          return 0;
        stack[height - 1u].kind = stack[height - 1u].kind == ZERO_TEST32 ? ZERO_BIT : WORD;
        break;
      case 0x1b: /* select */
        if (height < 3u || word(stack[height - 1u]) || !word(stack[height - 2u]) || !word(stack[height - 3u]))
          return 0;
        height -= 2u;
        stack[height - 1u].kind = WORD;
        break;
      case 0x04: /* if */
        if (height != 1 || word(stack[0]) || depth >= WASM_CONTROL_MAX || !take(src, 0x40))
          return 0;
        seen_else[depth++] = 0;
        height = 0;
        break;
      case 0x05: /* else */
        if (depth == 0 || seen_else[depth - 1u] || height != 0)
          return 0;
        seen_else[depth - 1u] = 1;
        break;
      case 0x0b: /* end */
        if (depth == 0) {
          if (steps > bounds->max_steps)
            bounds->max_steps = steps;
          return height == 1u && word(stack[0]) && src->left == 0;
        }
        if (!seen_else[depth - 1u] || height != 0)
          return 0;
        depth--;
        break;
      default:
        if (!binary(stack, &height, op))
          return 0;
        break;
    }
    if (height > bounds->max_stack)
      bounds->max_stack = height;
    if (depth > bounds->max_control)
      bounds->max_control = depth;
  }
  return 0;
}

static int signatures(Bytes *module, uint32_t *params, uint32_t *count) {
  Bytes v;
  uint32_t i, j;
  if (!take(module, 1) || !span(module, &v) || !u32(&v, count) || *count > WASM_FUNCTIONS_MAX)
    return 0;
  for (i = 0; i < *count; i++) {
    if (!take(&v, 0x60) || !u32(&v, &params[i]) || params[i] > WASM_PARAMS_MAX)
      return 0;
    for (j = 0; j < params[i]; j++)
      if (!take(&v, 0x7e))
        return 0;
    if (!take(&v, 1) || !take(&v, 0x7e))
      return 0;
  }
  if (v.left != 0 || !section(module, 3, &v, *count))
    return 0;
  for (i = 0; i < *count; i++)
    if (!u32(&v, &j) || j != i)
      return 0;
  return v.left == 0;
}

static int exports(Bytes *module, uint32_t count, const uint32_t *params,
                   const WasmCall *call) {
  Bytes v, names[WASM_FUNCTIONS_MAX];
  uint32_t i, j;
  int matched = call == NULL;
  if (!section(module, 7, &v, count))
    return 0;
  for (i = 0; i < count; i++) {
    if (!span(&v, &names[i]) || names[i].left == 0 || names[i].left > WASM_NAME_MAX)
      return 0;
    for (j = 0; j < names[i].left; j++)
      if (names[i].at[j] < 33u || names[i].at[j] > 126u)
        return 0;
    for (j = 0; j < i; j++)
      if (names[j].left == names[i].left && memcmp(names[j].at, names[i].at, names[i].left) == 0)
        return 0;
    if (!take(&v, 0) || !u32(&v, &j) || j != i)
      return 0;
    if (call && call->arity == params[i] && call->length == names[i].left &&
        !memcmp(call->name, names[i].at, names[i].left))
      matched = 1;
  }
  return matched && v.left == 0;
}

static int certify(const unsigned char *bytes, size_t size, WasmBounds *bounds,
                   const WasmCall *call) {
  static const unsigned char header[] = {0,97,115,109,1,0,0,0};
  Bytes src, code;
  WasmBounds result = {0};
  uint32_t params[WASM_FUNCTIONS_MAX], i;
  if (bytes == NULL || bounds == NULL || size < sizeof header || size > WASM_BYTES_MAX ||
      memcmp(bytes, header, sizeof header) != 0)
    return 0;
  src.at = bytes + sizeof header;
  src.left = size - sizeof header;
  if (!signatures(&src, params, &result.functions) ||
      !exports(&src, result.functions, params, call) ||
      !section(&src, 10, &code, result.functions) || src.left != 0)
    return 0;
  for (i = 0; i < result.functions; i++) {
    Bytes body;
    uint32_t groups, extra = 0;
    if (!span(&code, &body) || !u32(&body, &groups) || groups > 1u)
      return 0;
    if (groups == 1u && (!u32(&body, &extra) || extra == 0 || !take(&body, 0x7e)))
      return 0;
    if (extra > WASM_LOCALS_MAX - params[i])
      return 0;
    if (params[i] + extra > result.max_locals)
      result.max_locals = params[i] + extra;
    if (!instructions(&body, params[i] + extra, &result))
      return 0;
  }
  if (code.left != 0)
    return 0;
  *bounds = result;
  return 1;
}

int wasm_certify(const unsigned char *bytes, size_t size, WasmBounds *bounds) {
  return certify(bytes, size, bounds, NULL);
}

int wasm_certify_call(const unsigned char *bytes, size_t size, WasmCall call) {
  WasmBounds bounds;
  return call.name && call.length && call.length <= WASM_NAME_MAX &&
         call.arity <= WASM_PARAMS_MAX && certify(bytes, size, &bounds, &call);
}
