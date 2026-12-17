#ifndef REPAIR_ROLES_H
#define REPAIR_ROLES_H

#include "notrap.h"

typedef enum { ROLE_SEARCH, ROLE_APPLY, ROLE_REPLAY, ROLE_COUNT } Role;

enum {
  ROLE_FIELDS = 16, ROLE_CODES = 17, ROLE_BYTES = 65536,
  ROLE_NODES = 2048, ROLE_DEPTH = 48, ROLE_STEPS = 16384
};

typedef struct {
  const char *guest, *name, *lookup, *errand;
  unsigned fields;
} RoleSpec;

const RoleSpec *role_spec(Role);

/* Validate every section and instruction, evaluating both sides of every
   branch on one immutable host frame. Never publish a partial result. */
int role_eval(Role, const unsigned char *, size_t, const uint64_t *, size_t,
              uint64_t *, WasmBounds *);

#endif
