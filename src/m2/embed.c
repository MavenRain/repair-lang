/* Both encoders return signed coordinates. Search has no model effects.
   Use frozen CodeRankEmbed vectors or the specified local subword map. */
#include "m2/locate.h"
#include <math.h>
#include <string.h>

static const char dense_model[] =
  "sha256:54c020b986839edfebc904b59119bfc78b5e9d34b400e6e5135f42586c2c0201";
static const char subword[] =
  "repair/m2/subword/1:ascii-lower;word-trigrams;fnv1a32;768;count-cap127";

typedef struct { int x[M2_DIM]; } Vector;

static void features(Vector *v, const unsigned char *b, size_t size) {
  size_t i;
  unsigned a = 0, prev = 0;
  for (i = 0; i < size; ++i) {
    unsigned c = b[i];
    uint32_t h;
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if ((c < 'a' || c > 'z') && (c < '0' || c > '9')) {
      a = prev = 0;
      continue;
    }
    if (a) {
      unsigned slot;
      h = (UINT32_C(2166136261) ^ a) * UINT32_C(16777619);
      h = (h ^ prev) * UINT32_C(16777619);
      h = (h ^ c) * UINT32_C(16777619);
      slot = h % M2_DIM;
      if (v->x[slot] < 127) ++v->x[slot];
    }
    a = prev;
    prev = c;
  }
}

/* rust-tool _embed supplies signed i16 LE coordinates at scale 32767.
   Reject non-unit and partial rows before any cosine reaches ranking. */
static int load_vector(Vector *v, const unsigned char *src) {
  unsigned i;
  int64_t norm = 0;
  for (i = 0; i < M2_DIM; ++i) {
    unsigned b = src[2 * i] + 256u * src[2 * i + 1];
    if (b == 32768) return 0;
    v->x[i] = b > 32767 ? (int)b - 65536 : (int)b;
    norm += (int64_t)v->x[i] * v->x[i];
  }
  return norm >= 1052202763 && norm <= 1095149815;
}

/* Even 768 products of 32767 by 32767 fit in 64 bits. */
static uint32_t similarity(const Vector *a, const Vector *b) {
  int64_t dot = 0, aa = 0, bb = 0;
  unsigned i;
  for (i = 0; i < M2_DIM; ++i) {
    dot += a->x[i] * b->x[i];
    aa += a->x[i] * a->x[i];
    bb += b->x[i] * b->x[i];
  }
  if (dot <= 0 || !aa || !bb) return 0;
  return (uint32_t)(0.5 + 1000000.0 * dot / sqrt((double)aa * bb));
}

static int commit(Sha256 *h, const Vector *v) {
  unsigned i;
  unsigned char row[M2_DIM];
  for (i = 0; i < M2_DIM; ++i) row[i] = (unsigned char)v->x[i];
  return sha_update(h, row, sizeof row);
}

M2Status m2_embed(M2Index *ix, M1Bytes input) {
  M1Bytes table = {NULL, 0};
  Vector query = {{0}};
  Sha256 h;
  unsigned i;
  if (!ix || ix->phase != M2_PREPARED) return M2_INVALID;
  if (!m2_revision(ix)) return M2_STALE;
  sha_init(&h);
  if (input.len) {
    M1Bytes model, docs, checksum;
    StoreHash hash;
    if (!m2_frame(&input, &model) || model.len != HASH_CHARS ||
        memcmp(model.data, dense_model, HASH_CHARS) ||
        !m2_frame(&input, &docs) || !m2_matches(docs, &ix->documents) ||
        !m2_frame(&input, &table) || table.len != (ix->chunks + 1u) * 2u * M2_DIM ||
        !m2_frame(&input, &checksum) || input.len ||
        !m2_digest(table, &hash) || !m2_matches(checksum, &hash) ||
        !load_vector(&query, table.data)) return M2_VECTORS;
    ix->encoder = M2_CODERANK;
    ix->vectors = hash;
    memcpy(ix->model.tag, dense_model, sizeof dense_model);
  } else {
    M1Bytes label = {(const unsigned char *)subword, sizeof subword - 1};
    ix->encoder = M2_SUBWORD;
    if (!m2_digest(label, &ix->model)) return M2_TOOL;
    features(&query, (const unsigned char *)ix->query, strlen(ix->query));
  }
  if (!table.data && !commit(&h, &query)) return M2_TOOL;
  for (i = 0; i < ix->chunks; ++i) {
    Vector v = {{0}};
    M2Chunk *chunk = &ix->chunk[i];
    M2Definition *d = &ix->def[chunk->owner];
    const M2File *f = &ix->file[d->file];
    if (table.data) {
      if (!load_vector(&v, table.data + (i + 1u) * 2u * M2_DIM)) return M2_VECTORS;
    } else {
      features(&v, (const unsigned char *)f->path, strlen(f->path));
      features(&v, f->src.data + chunk->range.start, chunk->range.end - chunk->range.start);
    }
    if (!table.data && !commit(&h, &v)) return M2_TOOL;
    chunk->cosine = similarity(&query, &v);
    if (chunk->cosine > d->score.cosine) d->score.cosine = chunk->cosine;
  }
  if (!table.data) sha_finish(&h, &ix->vectors);
  return M2_OK;
}
