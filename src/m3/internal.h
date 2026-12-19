#ifndef REPAIR_M3_INTERNAL_H
#define REPAIR_M3_INTERNAL_H

#include "m3/mine.h"
#include <tree_sitter/api.h>

/* A tree owns all node handles. Only copied spans and atoms survive. */
typedef struct {
  M1Bytes src;
  TSTree *tree;
  TSNode root;
} M3Tree;
typedef struct {
  M1Span before[M3_HUNKS], after[M3_HUNKS];
  size_t count;
} M3Hunks;

typedef struct { M3Node node; StoreHash owner; } M3Historical;
int m3_resolved(M1Bytes, TSNode, TSNode, M3Historical *);

M3Status m3_parse(M1Bytes, M3Tree *);
int m3_is(TSNode, const char *);
TSNode m3_field(TSNode, const char *);
int m3_span(M1Bytes, TSNode, M1Span *);
int m3_text(M1Bytes, TSNode, char *, size_t);
int m3_name(M1Bytes, TSNode, char *);
M3Status m3_node(M1Bytes, TSNode, TSNode, M3Role, M3Node *);
M3Status m3_shapes(M3Grammar *, size_t, const M3Tree *, const M3Tree *, M1Bytes,
                   M3Hunks *);
M3Status m3_align(M3Grammar *, size_t, const M3Tree *, const M3Tree *,
                  const M3Hunks *);
int m3_same(const M3Atom *, const M3Atom *);
int m3_number(M1Bytes, uint32_t *);
int m3_hash_text(M1Bytes, StoreHash *);
int m3_record(const M3Grammar *, const M3Example *, M3Buffer *);
int m3_baseline(const M3Grammar *, M3Buffer *);
int m3_prediction(const M3Grammar *, const char *, M3Buffer *);
int m3_terms(const M3Grammar *, M3Buffer *);
int m3_selected(const M3Grammar *, const M3Edit *, M3Buffer *);
M3Status m3_check(M1Bytes, M1Bytes);
#endif
