#ifndef REPAIR_M1_POLICY_H
#define REPAIR_M1_POLICY_H

#include "m1/rust.h"

enum { M1_ROWS = 6 };
typedef struct {
  const M1Site *input;
  StoreHash profile, anchor;
  unsigned budget;
} M1Policy;

typedef struct {
  const M1Site *parsed;
  const char *rule;
  StoreHash law, harness, evidence;
  char verdict;
} M1Readback;

typedef struct {
  char token[M1_ROWS][3];
  char selected[3];
  unsigned pending;
} M1Output;

/* A result tag is an external input, never a Step or Satisfies value.
   A readback checks one material destination. A ballot is the six
   independently retained event digests in the checked grammar order. */
M1Status m1_policy(const M1Policy *, const M1Readback *, const char *const *, M1Output *);

#endif
