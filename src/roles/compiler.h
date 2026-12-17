#ifndef REPAIR_ROLE_COMPILER_H
#define REPAIR_ROLE_COMPILER_H

#include "roles/roles.h"
#include "front/core.h"
#include "store/hash.h"

/* Only equality, full words and non-recursive choices survive. A label
   in a checked result is below ROLE_CODES. A read is never a result. */
typedef enum { LABEL, INPUT, EQUAL, CHOICE } NodeTag;
typedef struct Node Node;
struct Node {
  NodeTag tag;
  unsigned value;
  const Node *left, *right, *test;
};

typedef struct {
  Role role;
  const Node *root;
  unsigned nodes;
  unsigned char *bytes;
  size_t size;
  WasmBounds bounds;
  StoreHash digest;
} RoleImage;

typedef struct {
  RoleImage images[ROLE_COUNT];
  StoreHash guest, library, guards;
  char *verifier;
  size_t length;
} RoleBuild;

int role_lower(Machine *, Role, RoleImage *);
int role_encode(Arena *, RoleImage *);
int role_errand(Arena *, RoleBuild *);
int role_compile(Arena *, const char *, size_t, RoleBuild *, Diag *);
int roles_command(int, char **, FILE *, FILE *);

#endif
