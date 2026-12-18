/* Private rows are stored by polynomial. A leaf authenticates a full
   column, including a fresh per-tree, per-position blinding digest. */
#include "ligero/private.h"
#include "proof/oracle.h"
#include <stdlib.h>
#include <string.h>

int lg_messages(const Trace *t, LgMessage *m) {
  F *fixed;
  unsigned i, j;
  int ok;
  if (!m || !valid_trace(t)) return 0;
  fixed = calloc((size_t)FIXED*N, sizeof *fixed);
  ok = fixed && fixed_rows(t, fixed, N);
  for (i = 0; ok && i < N; ++i) {
    for (j = 0; j < FIXED; ++j) m[i].fixed[j] = fixed[j*N+i];
    for (j = 0; j < WIRES; ++j)
      m[i].wire[j] = i < t->count ? t->values[t->rows[i].id[j]] : 0;
  }
  free(fixed);
  return ok;
}

int lg_allocate(LgTable *t, LgTree id, Hash blind) {
  if (!t || (unsigned)id >= LG_TREES || t->data || t->nodes) return 0;
  t->id = id;
  t->blind = blind;
  t->data = calloc((size_t)lg_width(id)*LG_COLS, sizeof *t->data);
  t->nodes = calloc(2u*LG_COLS, sizeof *t->nodes);
  return t->data && t->nodes;
}

void lg_release(LgProving *p) {
  unsigned i;
  for (i = 0; i < LG_TREES; ++i) {
    free(p->table[i].data);
    free(p->table[i].nodes);
  }
  free(p->answer);
  lg_hash_clear(&p->h);
  memset(p, 0, sizeof *p);
}

static int serialize(LgHash *h, const LgTable *t, unsigned at, unsigned char *dst) {
  Hash token;
  unsigned j, width = lg_width(t->id);
  if (!width || at >= LG_COLS || !lg_token(h, t->blind, t->id, at, &token)) return 0;
  for (j = 0; j < width; ++j) put32(dst+4*j, t->data[j*LG_COLS+at]);
  memcpy(dst+4*width, token.b, PIN_SIZE);
  return 1;
}

int lg_commit(LgHash *h, LgTable *t, Hash *out) {
  unsigned char b[4*LG_WORDS+PIN_SIZE];
  View column = {b, 4u*lg_width(t->id)+PIN_SIZE};
  unsigned i;
  if (!t->data || !t->nodes || !out) return 0;
  for (i = 0; i < LG_COLS; ++i)
    if (!serialize(h, t, i, b) ||
        !lg_leaf(h, t->id, i, column, t->nodes+LG_COLS+i)) return 0;
  for (i = LG_COLS-1; i > 0; --i)
    if (!lg_node(h, t->id, i, t->nodes[2*i], t->nodes[2*i+1], t->nodes+i)) return 0;
  *out = t->nodes[1];
  return 1;
}

int lg_open(LgHash *h, const LgTable *t, unsigned at, unsigned char *out) {
  unsigned pos;
  if (!serialize(h, t, at, out)) return 0;
  out += 4*lg_width(t->id)+PIN_SIZE;
  for (pos = LG_COLS+at; pos > 1; pos >>= 1) {
    memcpy(out, t->nodes[pos^1u].b, PIN_SIZE);
    out += PIN_SIZE;
  }
  return 1;
}

static E extension_at(const F *data, unsigned k, unsigned at) {
  E a;
  unsigned j;
  for (j = 0; j < EXT; ++j) a.v[j] = data[(k*EXT+j)*LG_COLS+at];
  return a;
}

void lg_load_column(const LgTable *tables, unsigned at, LgColumn *col) {
  unsigned i, j;
  const F *aux = tables[LG_AUX].data;
  for (i = 0; i < LG_ROWS; ++i) {
    for (j = 0; j < FIXED; ++j)
      col->line[i].fixed[j] = tables[LG_INDEX].data[(i*FIXED+j)*LG_COLS+at];
    for (j = 0; j < WIRES; ++j)
      col->line[i].wire[j] = tables[LG_WIRES].data[(i*WIRES+j)*LG_COLS+at];
    col->ratio[i] = extension_at(aux, i, at);
  }
  col->pad_code = extension_at(aux, LG_ROWS, at);
  col->pad_sum = extension_at(aux, LG_ROWS+1, at);
  col->pad_zero = extension_at(aux, LG_ROWS+2, at);
}
