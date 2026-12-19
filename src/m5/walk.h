#ifndef REPAIR_M5_WALK_H
#define REPAIR_M5_WALK_H

#include "m3/mine.h"
#include "m5/wire.h"

#define WALK_FILE "crates/state-sync/src/consensus.rs"
#define WALK_DECL "get_consensus_header_range"
#define WALK_REV "b70e685c1d88cdf3a9d2fdcd40431bbf0cab61a0"
#define WALK_BLOB "dab5d9f213bddb76e894c99e2f11aefdd4785171"

enum { STATIONS = 2, ORDERS = 6, MAX_EDITS = STATIONS * (ORDERS - 1) };
typedef enum { ENTRY_GUARD, CONTINUE_GUARD } Station;
typedef struct {
  M1Span expression, token, left, right;
  M3Op op;
  StoreHash tree;
} GuardAt;
typedef struct {
  StoreHash file;
  M1Span function, number, end_number, shadow, update;
  GuardAt site[STATIONS];
} Readback;
typedef struct {
  Station where;
  M3Op replacement;
} Proposal;
typedef struct {
  unsigned char data[M3_BLOB + 1];
  size_t size;
  Readback read;
} Application;

M5Status discover(M1Bytes, Readback *);
M5Status rewrite(M1Bytes, const Readback *, Proposal, Application *);
M5Status describe(const Readback *, Report *);
int token_op(const char *, M3Op *);

#endif
