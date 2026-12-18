/* Interleaved Reed-Solomon proof. No witness or compiler dependency. */
#ifndef REPAIR_LIGERO_INTERNAL_H
#define REPAIR_LIGERO_INTERNAL_H
#include "ligero/ligero.h"
#include "proof/protocol.h"

#ifndef LG_CALIBRATION
#define LG_SUITE SHA2_512
#endif

typedef enum { LG_INDEX, LG_WIRES, LG_AUX, LG_TREES } LgTree;
enum {
  LG_ROWS = 16, LG_PACK = N/LG_ROWS, LG_MASK = LG_PACK,
  LG_K = LG_PACK+LG_MASK, LG_BOUND = 4*LG_K, LG_DEPTH = 15,
  LG_COLS = 1u << LG_DEPTH, LG_QUERIES = 768,
  LG_BASE = FIXED+WIRES, LG_ROWS_TOTAL = LG_ROWS*(LG_BASE+1),
  LG_AUX_WIDTH = (LG_ROWS+3)*EXT,
  LG_WORDS = LG_ROWS*LG_BASE+LG_AUX_WIDTH,
  LG_E_BYTES = 4*EXT, LG_COEFS = 2*LG_K+LG_BOUND,
  LG_HEAD_BYTES = (LG_TREES+1)*PIN_SIZE,
  LG_RESPONSE_BYTES = LG_COEFS*LG_E_BYTES,
  LG_OPEN_BYTES = 4*LG_WORDS+LG_TREES*(LG_DEPTH+1)*PIN_SIZE,
  LG_BYTES = LG_HEAD_BYTES+LG_RESPONSE_BYTES+LG_QUERIES*LG_OPEN_BYTES
};

typedef struct { Suite suite; struct evp_md_ctx_st *ctx; } LgHash;
typedef struct {
  LgHash *h;
  Hash seed, block;
  unsigned domain, next, at;
} LgStream;
typedef struct { Hash seal, root[LG_TREES]; } LgHeader;
typedef struct {
  E pole, code[LG_ROWS_TOTAL], gate[LG_ROWS], copy[LG_ROWS], verdict, sum;
} LgCoins;
typedef struct { F fixed[FIXED], wire[WIRES]; } LgMessage;
typedef struct {
  LgMessage line[LG_ROWS];
  E ratio[LG_ROWS], pad_code, pad_sum, pad_zero;
} LgColumn;
typedef struct { E code, sum, zero; } LgCheck;
typedef struct { E num, den; } LgRatio;

unsigned lg_width(LgTree);
int lg_hash_init(LgHash *, Suite);
void lg_hash_clear(LgHash *);
int lg_digest(LgHash *, const char *, const View *, unsigned, Hash *);
void lg_stream(LgStream *, LgHash *, Hash, unsigned);
int lg_sample(LgStream *, F *);
int lg_challenge(LgStream *, E *);
int lg_position(LgStream *, unsigned *);
int lg_token(LgHash *, Hash, LgTree, unsigned, Hash *);
int lg_leaf(LgHash *, LgTree, unsigned, View, Hash *);
int lg_node(LgHash *, LgTree, unsigned, Hash, Hash, Hash *);
int lg_pin(LgHash *, View, const LgHeader *, Hash *);
int lg_first(LgHash *, View, const LgHeader *, Hash *, LgCoins *);
int lg_mix(LgHash *, Hash *, const LgHeader *, LgCoins *);
int lg_queries(LgHash *, Hash, View, LgStream *);

LgRatio lg_ratio(const LgMessage *, F, E);
LgCheck lg_column(const LgColumn *, const LgCoins *, Verdict, F);
int lg_terminal(const E *);
int lg_verify_with(Suite, View, View, View, Verdict *);
#endif
