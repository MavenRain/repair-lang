#ifndef REPAIR_M4_SPEC_H
#define REPAIR_M4_SPEC_H

#include "m2/locate.h"

enum {
  M4_ISSUE = 8192, M4_LINES = 64, M4_PROPOSALS = 8, M4_DUTIES = 12,
  M4_POINTS = M4_DUTIES + 3, M4_WIRE = 262144, M4_OUTPUT = 131072
};

typedef enum {
  M4_OK, M4_INVALID, M4_BUDGET, M4_UNSUPPORTED, M4_STALE, M4_OPEN, M4_TOOL
} M4Status;

/* All inputs are values. Only the CLI has stream effects. */
M4Status m4_request(const char *, M1Bytes, M2Buffer *);
const char *m4_status(M4Status);

#endif
