/* First-order IR shared with the pinned Errand kernel.
   In the S2 Wasm subset each immutable expression is a word, a local
   reference or an operation on two atoms. Parameters occupy the first
   locals. Conditions assign their result on both arms. All values
   crossing the ABI are Nat or Flag. Heap use is zero.

   The source checker verifies fit and nonzero evidence. Lowering
   checks guard dominance on the actual operands and refuses everything
   outside the scalar subset. The remaining enum cases are part of the
   common IR interface and are unavailable on this target. */
#ifndef LANG_IR_H
#define LANG_IR_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
  IR_SCALAR_NAT,
  IR_SCALAR_FLAG
} IrScalar;

typedef enum {
  IR_OP_ADD,       /* sum under a checked fit condition */
  IR_OP_SUB,       /* truncates at 0 */
  IR_OP_MUL,       /* product under a checked fit condition */
  IR_OP_EQ,        /* 1 when equal, else 0 */
  IR_OP_LE,        /* 1 when left <= right, else 0 */
  IR_OP_ADD_CARRY, /* 1 when the sum is larger than 2^64 - 1, else 0 */
  IR_OP_DIV,       /* unsigned quotient with a proven nonzero divisor */
  IR_OP_MOD        /* unsigned remainder with a proven nonzero divisor */
} IrOp;

typedef enum {
  IR_EXPR_CONST,  /* value */
  IR_EXPR_LOCAL,  /* local */
  IR_EXPR_BINARY, /* op left right */
  IR_EXPR_LOAD    /* word number field of the block at address left */
} IrExprKind;

typedef struct IrExpr IrExpr;
struct IrExpr {
  IrExprKind kind;
  uint64_t value;
  uint32_t local;
  IrOp op;
  uint32_t field;
  const IrExpr *left;
  const IrExpr *right;
};

typedef struct IrStmt IrStmt;

typedef struct {
  const IrStmt *const *items;
  size_t count;
} IrBlock;

typedef enum {
  IR_STMT_SET,    /* local := expr */
  IR_STMT_ALLOC,  /* local := address of a new block; word k := fields[k] */
  IR_STMT_IF,     /* expr != 0: body, else: otherwise */
  IR_STMT_SWITCH, /* run arms[expr]; a value outside 0 to arm_count - 1 runs the last arm */
  IR_STMT_REPEAT, /* counter := expr, then run body counter times */
  IR_STMT_WHILE,  /* counter := expr; run body while counter > 0 and local != 0,
                     counter decreasing by 1 at each run; body sets local */
  IR_STMT_RETURN  /* return expr */
} IrStmtKind;

struct IrStmt {
  IrStmtKind kind;
  uint32_t local;
  uint32_t counter;
  const IrExpr *expr;
  const IrExpr *const *fields;
  size_t field_count;
  IrBlock body;
  IrBlock otherwise;
  const IrBlock *arms;
  size_t arm_count;
};

/* Maximum in the shared IR. The scalar target requires zero. */
#define IR_HEAP_WORDS_MAX ((uint64_t)1 << 27)

/* One exported entry. The body block ends in RETURN on each path. */
typedef struct {
  const char *name;
  const IrScalar *params;
  size_t param_count;
  IrScalar result;
  uint32_t local_count; /* includes the parameters */
  IrBlock body;
  uint64_t heap_words; /* ALLOC words on the longest path */
} IrFunc;

typedef struct {
  const IrFunc *funcs;
  size_t func_count;
} IrProgram;

#endif
