/* Encode the bounded scalar part of Errand's total IR. Values are i64.
   All subexpressions are atoms or a single operation on atoms. Locals
   replace a runtime value stack. The module has no allocator or imports. */
#include "target.h"

#include <stdlib.h>
#include <string.h>

const char target_name[] = "wasm";

typedef struct {
  unsigned char *bytes;
  size_t count;
} Sink;

typedef int (*Part)(Sink *, const void *);

static int put_byte(Sink *s, unsigned v) {
  if (v > 255u || s->count >= WASM_BYTES_MAX)
    return 0;
  if (s->bytes != NULL)
    s->bytes[s->count] = (unsigned char)v;
  s->count++;
  return 1;
}

static int put_uleb(Sink *s, uint64_t v) {
  int ok = 1;
  for (; ok && v >= 0x80u; v >>= 7) ok = put_byte(s, (unsigned)(v & 0x7Fu) | 0x80u);
  return ok && put_byte(s, (unsigned)v);
}

/* Signed LEB128 of the two's complement value of V. */
static int put_sleb(Sink *s, uint64_t v) {
  uint64_t fill = (v >> 63) != 0 ? ~(~(uint64_t)0 >> 7) : 0;
  unsigned low = (unsigned)(v & 0x7Fu);
  uint64_t rest = (v >> 7) | fill;
  int last = (rest == 0 && (low & 0x40u) == 0) || (rest == ~(uint64_t)0 && (low & 0x40u) != 0);
  int ok = put_byte(s, last ? low : low | 0x80u);
  return ok && (last || put_sleb(s, rest));
}

static int put_name(Sink *s, const char *name) {
  size_t i;
  size_t len = strlen(name);
  int ok = put_uleb(s, len);
  for (i = 0; i < len && ok; i++) ok = put_byte(s, (unsigned char)name[i]);
  return ok;
}

/* Writes the byte size of PART, then PART. */
static int sized(Sink *s, Part part, const void *arg) {
  Sink size = {0};
  return part(&size, arg) && put_uleb(s, size.count) && part(s, arg);
}

static int section(Sink *s, unsigned id, Part part, const IrProgram *p) {
  return put_byte(s, id) && sized(s, part, p);
}

static int local(Sink *s, unsigned op, uint32_t i) {
  return put_byte(s, op) && put_uleb(s, i);
}

static int word(Sink *s, uint64_t n) {
  return put_byte(s, 0x42) && put_sleb(s, n);
}

static int atom(Sink *s, const IrExpr *e, const IrFunc *fn) {
  if (e == NULL)
    return 0;
  if (e->kind == IR_EXPR_CONST)
    return word(s, e->value);
  return e->kind == IR_EXPR_LOCAL && e->local < fn->local_count && local(s, 0x20, e->local);
}

/* For a variable divisor the checked branch already excludes zero.
   Emit d | extend(d == 0) as well, so a byte-level verifier can prove
   division total without recovering the source-level control flow. */
static int divisor(Sink *s, const IrExpr *d, const IrFunc *fn) {
  if (!atom(s, d, fn))
    return 0;
  if (d->kind == IR_EXPR_CONST)
    return d->value != 0;
  return atom(s, d, fn) && put_byte(s, 0x50) && put_byte(s, 0xad) && put_byte(s, 0x84);
}

static int expr(Sink *s, const IrExpr *e, const IrFunc *fn) {
  const IrExpr *x, *y;
  if (e == NULL)
    return 0;
  if (e->kind != IR_EXPR_BINARY)
    return atom(s, e, fn);
  x = e->left;
  y = e->right;
  if (!atom(s, x, fn))
    return 0;
  switch (e->op) {
    case IR_OP_ADD:
    case IR_OP_MUL:
      return atom(s, y, fn) && put_byte(s, e->op == IR_OP_ADD ? 0x7c : 0x7e);
    case IR_OP_SUB:
      /* Subtract min(x,y) from x. Both arms are in range. */
      return atom(s, y, fn) && atom(s, x, fn) && atom(s, x, fn) && atom(s, y, fn) &&
             put_byte(s, 0x5a) && put_byte(s, 0x1b) && put_byte(s, 0x7d);
    case IR_OP_EQ:
    case IR_OP_LE:
      return atom(s, y, fn) && put_byte(s, e->op == IR_OP_EQ ? 0x51 : 0x58) && put_byte(s, 0xad);
    case IR_OP_DIV:
    case IR_OP_MOD:
      return divisor(s, y, fn) && put_byte(s, e->op == IR_OP_DIV ? 0x80 : 0x82);
    case IR_OP_ADD_CARRY:
      /* !(x <= MAX - y) */
      return word(s, UINT64_MAX) && atom(s, y, fn) && put_byte(s, 0x7d) && put_byte(s, 0x58) &&
             put_byte(s, 0xad) && put_byte(s, 0x50) && put_byte(s, 0xad);
  }
  return 0;
}

static int block(Sink *s, const IrFunc *fn, IrBlock body, unsigned depth) {
  size_t i;
  if (depth > WASM_CONTROL_MAX || body.count == 0 || body.count > WASM_STEPS_MAX || body.items == NULL)
    return 0;
  for (i = 0; i < body.count; i++) {
    const IrStmt *stmt = body.items[i];
    if (stmt == NULL)
      return 0;
    switch (stmt->kind) {
      case IR_STMT_SET:
        if (stmt->local < fn->param_count || stmt->local >= fn->local_count ||
            !expr(s, stmt->expr, fn) || !local(s, 0x21, stmt->local))
          return 0;
        break;
      case IR_STMT_IF:
        /* eqz places the false arm first. */
        if (!atom(s, stmt->expr, fn) || !put_byte(s, 0x50) || !put_byte(s, 0x04) ||
            !put_byte(s, 0x40) || !block(s, fn, stmt->otherwise, depth + 1u) ||
            !put_byte(s, 0x05) || !block(s, fn, stmt->body, depth + 1u) || !put_byte(s, 0x0b))
          return 0;
        break;
      case IR_STMT_RETURN:
        return depth == 0 && i + 1u == body.count && atom(s, stmt->expr, fn);
      case IR_STMT_ALLOC:
      case IR_STMT_SWITCH:
      case IR_STMT_REPEAT:
      case IR_STMT_WHILE:
      default:
        return 0;
    }
  }
  return depth != 0;
}

static int entry(Sink *s, const void *arg) {
  const IrFunc *fn = arg;
  uint32_t count, j;
  if (fn->heap_words != 0 || fn->local_count > WASM_LOCALS_MAX || fn->local_count < fn->param_count)
    return 0;
  count = fn->local_count - (uint32_t)fn->param_count;
  if (!put_uleb(s, count != 0) || (count != 0 && (!put_uleb(s, count) || !put_byte(s, 0x7e))))
    return 0;
  for (j = 0; j < fn->param_count; j++) {
    if (fn->params[j] == IR_SCALAR_FLAG) {
      /* In the raw ABI only the entire word 1 denotes flagYes. */
      if (!local(s, 0x20, j) || !word(s, 1) || !put_byte(s, 0x51) ||
          !put_byte(s, 0xad) || !local(s, 0x21, j))
        return 0;
    } else if (fn->params[j] != IR_SCALAR_NAT) {
      return 0;
    }
  }
  return block(s, fn, fn->body, 0) && put_byte(s, 0x0b);
}

static int types(Sink *s, const void *arg) {
  const IrProgram *p = arg;
  size_t i, j;
  if (!put_uleb(s, p->func_count))
    return 0;
  for (i = 0; i < p->func_count; i++) {
    const IrFunc *fn = &p->funcs[i];
    if (fn->param_count > WASM_PARAMS_MAX || (fn->param_count != 0 && fn->params == NULL) ||
        (fn->result != IR_SCALAR_NAT && fn->result != IR_SCALAR_FLAG) ||
        !put_byte(s, 0x60) || !put_uleb(s, fn->param_count))
      return 0;
    for (j = 0; j < fn->param_count; j++)
      if (!put_byte(s, 0x7e))
        return 0;
    if (!put_byte(s, 1) || !put_byte(s, 0x7e))
      return 0;
  }
  return 1;
}

static int functions(Sink *s, const void *arg) {
  const IrProgram *p = arg;
  size_t i;
  if (!put_uleb(s, p->func_count))
    return 0;
  for (i = 0; i < p->func_count; i++)
    if (!put_uleb(s, i))
      return 0;
  return 1;
}

static int exports(Sink *s, const void *arg) {
  const IrProgram *p = arg;
  size_t i;
  if (!put_uleb(s, p->func_count))
    return 0;
  for (i = 0; i < p->func_count; i++)
    if (p->funcs[i].name == NULL || !put_name(s, p->funcs[i].name) || !put_byte(s, 0) || !put_uleb(s, i))
      return 0;
  return 1;
}

static int code(Sink *s, const void *arg) {
  const IrProgram *p = arg;
  size_t i;
  if (!put_uleb(s, p->func_count))
    return 0;
  for (i = 0; i < p->func_count; i++)
    if (!sized(s, entry, &p->funcs[i]))
      return 0;
  return 1;
}

static int module(Sink *s, const IrProgram *p) {
  static const unsigned char header[] = {0,97,115,109,1,0,0,0};
  size_t i;
  for (i = 0; i < sizeof header; i++)
    if (!put_byte(s, header[i]))
      return 0;
  return section(s, 1, types, p) && section(s, 3, functions, p) &&
         section(s, 7, exports, p) && section(s, 10, code, p);
}

int target_encode_checked(const IrProgram *prog, WasmModule *out, int *oom) {
  Sink size = {0}, s = {0};
  WasmBounds bounds;
  if (oom != NULL) *oom = 0;
  if (prog == NULL || out == NULL || prog->func_count > WASM_FUNCTIONS_MAX ||
      (prog->func_count != 0 && prog->funcs == NULL))
    return 0;
  if (!module(&size, prog))
    return 0;
  s.bytes = malloc(size.count);
  if (s.bytes == NULL) {
    if (oom != NULL) *oom = 1;
    return 0;
  }
  if (!module(&s, prog) || s.count != size.count ||
      !wasm_certify(s.bytes, s.count, &bounds) || bounds.functions != prog->func_count) {
    free(s.bytes);
    return 0;
  }
  out->bytes = s.bytes;
  out->size = s.count;
  out->bounds = bounds;
  return 1;
}

int target_encode(const IrProgram *prog, WasmModule *out) {
  return target_encode_checked(prog, out, NULL);
}

void target_release(WasmModule *image) {
  free(image->bytes);
  memset(image, 0, sizeof *image);
}

int target_abi_line(const IrFunc *fn, FILE *out) {
  return fprintf(out, "%s\n", fn->name) >= 0;
}

int target_write(const IrProgram *prog, FILE *out, FILE *err) {
  WasmModule image;
  int ok;
  if (!target_encode(prog, &image)) {
    fputs("langc: REFUSE_WASM: -: module outside the certified scalar profile\n", err);
    return 0;
  }
  ok = fwrite(image.bytes, 1, image.size, out) == image.size && !ferror(out);
  target_release(&image);
  if (!ok)
    fputs("langc: IO: -: cannot write Wasm\n", err);
  return ok;
}
