#ifndef REPAIR_ORACLE_H
#define REPAIR_ORACLE_H
#include "proof/trace.h"

typedef struct {
  unsigned which, n;
  F *data;
  Hash *tree;
  Hash blind;
} Oracle;
typedef struct {
  Hasher *hash;
  Oracle oracle[TREES];
  Commitments commitments;
  Hash state;
  Coins coins;
} Proving;

int oracle_new(Oracle *, unsigned);
void oracle_free(Oracle *);
int commit(Hasher *, Oracle *, Hash, Hash *);
int pair_at(Hasher *, const Oracle *, unsigned, Pair *);
int fixed_rows(const Trace *, F *, unsigned);
int key_tree(Hasher *, const Trace *, Hash, Oracle *, Hash *);
int mask_columns(Hasher *, Oracle *, Hash, unsigned);
void store_element(Oracle *, unsigned, unsigned, E);
E load_element(const Oracle *, unsigned, unsigned);
#endif
