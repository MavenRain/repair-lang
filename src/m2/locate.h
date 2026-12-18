/* Bounded, read-only localization. The only effect is the CLI byte stream. */
#ifndef REPAIR_M2_LOCATE_H
#define REPAIR_M2_LOCATE_H
#include "m1/rust.h"

enum {
  M2_FILES = 8, M2_DEFS = 64, M2_NODES = 128, M2_CHUNKS = 128,
  M2_CHUNK_SIZE = 1536, M2_EDGES = 512, M2_SEEDS = 12, M2_HOPS = 2,
  M2_ISSUE = 4800, M2_TERMS = 128, M2_WORD = 65, M2_PATH = 128,
  M2_DEPTH = 64, M2_VISITS = 16384, M2_PARSE_TICKS = 4096,
  M2_DIM = 768, M2_WIRE = 1048576, M2_REPORT = 262144
};
typedef enum {
  M2_OK, M2_INVALID, M2_LIMIT, M2_GRAPH, M2_STALE, M2_VECTORS,
  M2_SYNTAX, M2_UNSUPPORTED, M2_EMPTY, M2_AMBIGUOUS, M2_TOOL
} M2Status;
typedef enum { M2_CALL, M2_REFERENCE, M2_UNKNOWN } M2EdgeKind;
typedef enum { M2_DISCOVERED, M2_CITED } M2Origin;
typedef enum { M2_SUBWORD, M2_CODERANK } M2Model;
typedef enum { M2_NEW, M2_PARSED, M2_CLEANED, M2_PREPARED, M2_RANKED } M2Phase;
typedef enum { M2_DETACHED, M2_JOINED } M2GraphState;
typedef struct { char *data; size_t len, cap; } M2Buffer;
typedef struct {
  uint32_t lexical, cosine, name, link, seed, total;
  unsigned seed_end;
} M2Score;
typedef struct {
  char path[M2_PATH];
  M1Bytes src;
  StoreHash hash, llbc, graph, projection;
  M2Origin origin;
  uint32_t best;
} M2File;
typedef struct {
  unsigned file;
  char symbol[M1_IDENT_CAP];
  M1Span decl;
  StoreHash hash;
  M2Score score;
} M2Definition;
typedef struct {
  unsigned owner;
  M1Span expression, token;
  StoreHash hash;
  uint32_t local, total;
} M2Anchor;
typedef struct {
  unsigned owner;
  M1Span range;
  StoreHash hash;
  uint32_t cosine;
} M2Chunk;
typedef struct { unsigned from, to; M2EdgeKind kind; } M2Edge;
typedef struct {
  unsigned files, defs, nodes, chunks, edges;
  M2File file[M2_FILES];
  M2Definition def[M2_DEFS];
  M2Anchor node[M2_NODES];
  M2Chunk chunk[M2_CHUNKS];
  M2Edge edge[M2_EDGES];
  M1Bytes snapshot;
  StoreHash tree, documents, model, vectors;
  M2Model encoder;
  M2Phase phase;
  M2GraphState dependencies;
  char query[M2_ISSUE + 1];
  unsigned order[M2_NODES], ties;
  M2Status decision;
} M2Index;

M2Status m2_append(M2Buffer *, const char *, ...);
int m2_frame(M1Bytes *, M1Bytes *);
int m2_digest(M1Bytes, StoreHash *);
int m2_matches(M1Bytes, const StoreHash *);
int m2_revision(const M2Index *);
M2Status m2_sources(M2Index *, M1Bytes);
M2Status m2_graphs(M2Index *, M1Bytes);
M2Status m2_issue(M2Index *, M1Bytes);
M2Status m2_documents(M2Index *, M2Buffer *);
M2Status m2_embed(M2Index *, M1Bytes);
M2Status m2_rank(M2Index *, M1Bytes);
M2Status m2_report(const M2Index *, M2Buffer *);
M2Status m2_bind(const M2Index *, M1Site *);
M2Status m2_request(const char *, M1Bytes, M2Buffer *);
const char *m2_status(M2Status);
#endif
