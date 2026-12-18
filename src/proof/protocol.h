#ifndef REPAIR_PROTOCOL_H
#define REPAIR_PROTOCOL_H
#include "proof/field.h"
#include "proof/proof.h"

/* One shape for all statements. N trace roots, M evaluation points.
   D bounds the number of coefficients before the first fold. */
enum {
  LOG_N = 14, N = 1u << LOG_N, EXPAND = 32, M = EXPAND * N,
  D = 4 * N, QUERIES = 1024, MASK = 4 * QUERIES, DEG = N + MASK,
  LAST = 16, FOLDS = LOG_N - 2, LOG_LEAVES = LOG_N + 4,
  QL = 0, QR, QM, QO, QC, SIG_A, SIG_B, SIG_C
};
enum { FIXED = 8, WIRES = 3, WIDTH = WIRES + EXT, MAX_ROW = WIDTH,
       COLS = FIXED + WIRES + 1, MIXES = 2 * COLS + 4 };
enum { KEY_TREE = 0, WIRE_TREE = 1, PERM_TREE = 2, FIRST_FOLD = 3,
       TREES = FIRST_FOLD + FOLDS - 1 };

typedef struct { Suite suite; struct evp_md_ctx_st *ctx; } Hasher;
typedef struct {
  Hash seed, block;
  unsigned domain, pos;
  uint32_t count;
  Hasher *h;
} Stream;
typedef struct {
  F fixed[FIXED], wire[WIRES];
  E z, next, pad;
} Point;
typedef struct { E beta, gamma, mix[MIXES]; } Coins;
typedef struct {
  F v[2][MAX_ROW];
  Hash token;
} Pair;
typedef struct {
  Hash roots[TREES];
  E last[LAST];
} Commitments;

void put32(unsigned char *, uint32_t);
uint32_t get32(const unsigned char *);
void put_ext(unsigned char *, E);
int get_ext(const unsigned char *, E *);
int hash_init(Hasher *, Suite);
void hash_clear(Hasher *);
int digest(Hasher *, const char *, const View *, size_t, Hash *);
int seed_private(Hash *);
int stream_init(Stream *, Hasher *, Hash, unsigned);
int sample(Stream *, F *);
int challenge(Stream *, E *);
int query(Stream *, unsigned *);
int hash_pair(Hasher *, unsigned, unsigned, const Pair *, Hash *);
int hash_node(Hasher *, unsigned, unsigned, Hash, Hash, Hash *);
int token_at(Hasher *, Hash, unsigned, unsigned, Hash *);
int initial(Hasher *, View, Hash, Hash *, Coins *);
int mixing(Hasher *, Hash *, Hash, Coins *);
int fold_coin(Hasher *, Hash *, unsigned, Hash, E *);
int positions(Hasher *, Hash, const E *, Stream *);
int claim_type(View, View, Claim *, Suite *);
void pack_claim(const Claim *, unsigned char *);
unsigned width(unsigned tree);
unsigned height(unsigned tree);
unsigned layer(unsigned tree);
E quotient_mix(const Point *, const Coins *, Verdict, F);
E product(const F *, const F *, const Coins *);
E fold_pair(E, E, E, F);
void identities(F, F *);
#endif
