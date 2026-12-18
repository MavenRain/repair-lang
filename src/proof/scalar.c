#include "proof/record.h"
#include "proof/word.h"
#include "front/front.h"
#include "front/check.h"
#include "front/lower.h"
#include "target.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  Builder *b;
  const IrFunc *fn;
  ScalarWord *locals;
  unsigned left;
  int returned;
  ScalarWord result;
} Frame;

static ScalarWord atom(Frame *f, const IrExpr *e) {
  if (e && e->kind == IR_EXPR_CONST) return constant_word(f->b, e->value);
  if (e && e->kind == IR_EXPR_LOCAL && e->local < f->fn->local_count)
    return f->locals[e->local];
  f->b->ok = 0;
  return flag_word(f->b, f->b->zero);
}

static ScalarWord evaluate(Frame *f, const IrExpr *e) {
  ScalarWord x, y;
  if (!e || e->kind != IR_EXPR_BINARY) return atom(f, e);
  x = atom(f, e->left);
  y = atom(f, e->right);
  return arithmetic(f->b, e->op, x, y);
}

/* Both blocks contribute constraints. Writes in the inactive block
   preserve the local, even for nested branches with shared destinations. */
static int run_block(Frame *f, IrBlock block, Wire active, unsigned depth) {
  Builder *b = f->b;
  size_t i;
  if (depth > WASM_CONTROL_MAX || !block.count || !block.items) return 0;
  for (i = 0; i < block.count; ++i) {
    const IrStmt *s = block.items[i];
    if (!s || !f->left || !b->ok || f->returned) return 0;
    --f->left;
    switch (s->kind) {
      case IR_STMT_SET: {
        ScalarWord x;
        if (s->local < f->fn->param_count || s->local >= f->fn->local_count) return 0;
        x = evaluate(f, s->expr);
        f->locals[s->local] = mux_word(b, active, x, f->locals[s->local]);
        break;
      }
      case IR_STMT_IF: {
        ScalarWord condition = atom(f, s->expr);
        Wire empty = word_equal(b, condition, flag_word(b, b->zero));
        Wire no = multiply(b, active, empty);
        Wire yes = linear(b, active, 1, no, P-1, 0);
        if (!run_block(f, s->otherwise, no, depth+1) ||
            !run_block(f, s->body, yes, depth+1)) return 0;
        break;
      }
      case IR_STMT_RETURN:
        if (depth || i+1 != block.count) return 0;
        f->result = atom(f, s->expr);
        f->returned = 1;
        break;
      case IR_STMT_ALLOC:
      case IR_STMT_SWITCH:
      case IR_STMT_REPEAT:
      case IR_STMT_WHILE: return 0;
    }
  }
  return b->ok;
}

static int scalar_frame(Recorder *r, const IrFunc *fn, const char *file) {
  Builder *b = &r->b;
  Frame f = {0};
  uint64_t args[WASM_PARAMS_MAX+1];
  unsigned char raw[8*(WASM_PARAMS_MAX+1)];
  unsigned i, j;
  int ok;
  if (fn->local_count > WASM_LOCALS_MAX || fn->param_count > WASM_PARAMS_MAX ||
      fn->param_count > fn->local_count || fn->heap_words ||
      !frames(file, (unsigned)fn->param_count+1, args)) return 0;
  f.locals = calloc(fn->local_count+1, sizeof *f.locals);
  if (!f.locals) return 0;
  f.fn = fn;
  f.b = b;
  f.left = WASM_STEPS_MAX;
  for (i = 0; i <= fn->param_count; ++i) {
    for (j = 0; j < 8; ++j) raw[i*8+j] = (unsigned char)(args[i] >> (8*j));
    if (i < fn->param_count) {
      ScalarWord x = constant_word(b, args[i]);
      if (fn->params[i] == IR_SCALAR_FLAG) {
        Wire is_one = word_equal(b, x, flag_word(b, b->one));
        x = flag_word(b, is_one);
      }
      f.locals[i] = x;
    }
  }
  ok = remember(r, "entry", bytes_of(fn->name)) &&
       remember(r, "arguments and return", (View){raw, 8*(fn->param_count+1)}) &&
       run_block(&f, fn->body, b->one, 0) && f.returned;
  if (ok) {
    for (i = 0; i < 8; ++i)
      assert_value(b, f.result.digit[i], (F)(args[fn->param_count] >> (8*i)) & 255u);
    ok = finish(b, b->zero);
  }
  free(f.locals);
  return ok;
}

int scalar(Recorder *r, View guest, const char *wasm, const char *entry, const char *file) {
  Diag diag;
  DeclList d = {0};
  Machine m;
  IrProgram ir;
  WasmModule image;
  Buffer stored = {0};
  View code, library, guards[2], laws[2];
  size_t i;
  int ok;
  diag_init(&diag);
  if (!front_load(&r->arena, "scalar", (const char *)guest.p, guest.n, &d, &diag) ||
      !check_program(&r->arena, &d, &m, &diag) || !lower_program(&m, &ir) ||
      !target_encode(&ir, &image)) return 0;
  for (i = 0; i < ir.func_count; ++i) if (!strcmp(entry, ir.funcs[i].name)) break;
  code = (View){image.bytes, image.size};
  library = (View){domain_source, domain_source_len};
  guards[0] = (View){r->b.t->claim.field[GUARDS].b, PIN_SIZE};
  guards[1] = bytes_of("checked scalar IR and no-trap scanner v1");
  laws[0] = guest;
  laws[1] = library;
  ok = i < ir.func_count && read_bound(wasm, WASM_BYTES_MAX, &stored) &&
       stored.n == code.n && !memcmp(stored.p, code.p, code.n) &&
       remember(r, "scalar domain", library) &&
       identity_of(r, LIBRARY, "closed domain", &library, 1) &&
       identity_of(r, GUARDS, "scalar guards", guards, 2) &&
       identity_of(r, ARTIFACTS, "scalar Wasm", &code, 1) &&
       identity_of(r, LAWS, "checked scalar declarations", laws, 2) &&
       remember(r, "scalar Wasm", code) && scalar_frame(r, ir.funcs+i, file);
  free(stored.p);
  target_release(&image);
  return ok;
}
