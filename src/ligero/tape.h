/* Private views into the canonical RXT1 bytes. */
#ifndef REPAIR_LIGERO_TAPE_H
#define REPAIR_LIGERO_TAPE_H
#include "proof/trace.h"
#include "roles/roles.h"

typedef struct {
  uint64_t word[ROLE_FIELDS+1], answer;
} LgCall;

int lg_item(View *, const char *, View *);
int lg_call(View *, const View *, Role, LgCall *);
int lg_search(View *, const View *, Hasher *, Hash, const Hash *);
int lg_supported(const Trace *);
#endif
