/* Private preprocessing and one-shot proof generation. */
#ifndef REPAIR_LIGERO_PRIVATE_H
#define REPAIR_LIGERO_PRIVATE_H
#include "ligero/internal.h"
#include "proof/trace.h"

typedef struct {
  LgTree id;
  Hash blind, *nodes;
  F *data;
} LgTable;
typedef struct {
  LgHash h;
  LgHeader header;
  LgTable table[LG_TREES];
  LgCoins coins;
  Hash state;
  E *answer;
} LgProving;

int lg_messages(const Trace *, LgMessage *);
int lg_allocate(LgTable *, LgTree, Hash);
int lg_commit(LgHash *, LgTable *, Hash *);
int lg_open(LgHash *, const LgTable *, unsigned, unsigned char *);
void lg_release(LgProving *);
void lg_load_column(const LgTable *, unsigned, LgColumn *);
int lg_encode_rows(LgStream *, F *, unsigned);
int lg_bind(LgProving *, Suite, const Trace *, LgMessage *, View, Hash, Hash *);
int lg_prepare(LgProving *, const LgMessage *, View, View, Hash, Hash *);
int lg_index(Suite, const Trace *, View, Hash, Hash *);
int lg_commit_witness(LgProving *, const LgMessage *, View, Hash);
int lg_prove(Suite, const Trace *, View, Hash, Hash, const char *, Buffer *);
int ligero_record(const Trace *, const char *, int);
int ligero_prove_files(const char *, const char *);
#endif
