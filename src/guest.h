/* Standalone checked guests. The caller owns the arena and the module. */
#ifndef REPAIR_GUEST_H
#define REPAIR_GUEST_H

#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"

#define GUEST_ARENA_BYTES ((size_t)1 << 30)

typedef struct {
  DeclList decls;
  Machine machine;
  IrProgram program;
  WasmModule image;
} Guest;

int compile_guest(Guest *g, Arena *arena, Diag *diag, const char *source,
                  const char *text, size_t len);
int format_guest(const Guest *g, Diag *diag, const char *text, size_t len,
                 int compare, FILE *out);
int guest_report(const Guest *g, Diag *diag, int status, FILE *out);
int json_quote(FILE *out, const char *text);

typedef enum { SOURCE_CHECK, SOURCE_JSON, SOURCE_FORMAT } SourceOperation;
int langc_source(SourceOperation op, const char *text, size_t len, FILE *out, Diag *diag);

#endif
