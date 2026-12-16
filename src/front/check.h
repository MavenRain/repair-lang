/* The closed repair checker and its evaluator. */
#ifndef LANG_FRONT_CHECK_H
#define LANG_FRONT_CHECK_H

#include "front/core.h"

#define ENTRY_PARAMS_MAX 16u

/* An entry: a program definition of type Nat, Flag, or a function of Nat and
   Flag arguments to a Nat or Flag result. */
typedef struct {
  uint32_t param_count;
  int param_flag[ENTRY_PARAMS_MAX];
  int result_flag;
} Entry;

/* Checks the domain declarations, then the program, into M. Returns 1, or 0
   after a diagnostic. */
int check_program(Arena *arena, const DeclList *decls, Machine *m, Diag *diag);
/* Return 1 for a scalar entry. A diagnostic distinguishes an
   unsupported scalar signature from a non-entry. */
int entry_of(Machine *m, const Value *type, Entry *out);
/* Evaluate NAME on ARGS and print its result. Return 0 on success,
   1 for a refusal or 2 for an argument or output error. */
int eval_command(Machine *m, const char *name, char *const *args, int arg_count, FILE *out, FILE *err);

#endif
