#ifndef REPAIR_M1_RUST_H
#define REPAIR_M1_RUST_H

#include "store/hash.h"

enum { M1_SOURCE_CAP = 8192, M1_IDENT_CAP = 64, M1_OPERATION_CAP = 2048 };
typedef enum {
  M1_OK, M1_STALE, M1_SCOPE, M1_OVERLAP, M1_SYNTAX, M1_MISMATCH,
  M1_UNSUPPORTED, M1_BUDGET, M1_TOOL, M1_EXTRACTION
} M1Status;

typedef struct { const unsigned char *data; size_t len; } M1Bytes;
typedef struct { size_t start, end; } M1Span;
typedef struct {
  M1Span param, type, use;
  char name[M1_IDENT_CAP], ty[4];
} M1Operand;
typedef struct {
  char file[16], function[M1_IDENT_CAP], kind[24], op[3];
  M1Span decl, expression, token;
  M1Operand left, right;
  StoreHash source, subtree, blocks;
} M1Site;

typedef struct {
  M1Site site;
  char to[3], rule[32];
} M1Edit;

int m1_hash(M1Bytes, StoreHash *);
const char *m1_status(M1Status);
M1Status m1_discover(M1Bytes, const char *, const char *, M1Site *);
M1Status m1_bind(const M1Site *, const char *, M1Edit *);
M1Status m1_apply(M1Bytes, const M1Edit *, size_t, unsigned char *, size_t, size_t *);
M1Status m1_readback(M1Bytes, const M1Edit *, M1Bytes, M1Site *);
M1Status m1_operation(M1Bytes, const M1Edit *, char *, size_t);

#endif
