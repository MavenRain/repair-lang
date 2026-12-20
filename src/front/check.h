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

/* Trusted, in-memory results from this checker at the same global slots.
   A caller must establish equality of the resolved input and all referenced
   definitions separately for the type and the body. Never deserialize these. */
typedef struct {
  const DefInfo *prior;
  int use_body;
} CheckReuse;

int check_incremental(Arena *arena, const DeclList *decls, Machine *m, Diag *diag,
                      const CheckReuse *reuse);
int check_available(Machine *m, const char *name);
int check_binder_name(Diag *diag, const char *def, const char *name);
int check_proposition(Machine *m, const Value *type);
/* Observation of an already checked definition only. Law and store
   admission always use check_proposition and its original scope limit. */
int report_checked_path(Machine *m, const Value *type);
const Core *check_signature(Machine *m, const Term *term, uint64_t *level);
/* Return 1 for a scalar entry. A diagnostic distinguishes an
   unsupported scalar signature from a non-entry. */
int entry_of(Machine *m, const Value *type, Entry *out);
/* Evaluate NAME on ARGS and print its result. Return 0 on success,
   1 for a refusal or 2 for an argument or output error. */
int eval_command(Machine *m, const char *name, char *const *args, int arg_count, FILE *out, FILE *err);

#endif
