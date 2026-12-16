#ifndef REPAIR_STORE_INTERNAL_H
#define REPAIR_STORE_INTERNAL_H

#include <sqlite3.h>
#include <string.h>
#include "store.h"
#include "store/hash.h"
#include "front/check.h"
#include "front/front.h"

#define STORE_FORMAT 1
#define STORE_LIMIT 512u
#define NAME_LIMIT 255u
#define TERM_DEPTH 384u
#define TERM_SCOPE 512u
#define TERM_BYTES (8u << 20)
#define GRAPH_BYTES (32u << 20)
#define STORE_MIB ((size_t)1 << 20)

typedef struct {
  Arena arena;
  Diag diag;
  int outside;
  sqlite3 *db;
  unsigned progress;
} Store;

typedef struct {
  const unsigned char *data;
  uint32_t size;
} Blob;

/* The resolved inputs preserve evidence needed to repeat elaboration.
   The two checked cores preserve its result, including implicit arguments. */
typedef struct {
  StoreHash key, signature;
  Blob type, body, type_core, body_core;
} Object;

typedef enum { CHECK_NONE, CHECK_TEST, CHECK_CONTRACT, CHECK_OPEN } Role;
typedef enum { PIN_NONE, PIN_LAW, PIN_HARNESS, PIN_GRAMMAR } Pin;

typedef struct {
  Decl decl;
  Object object;
  Role role;
  Pin pin;
  StoreHash pinned;
  int proof;
  int affected;
  int supplied;
} Binding;

typedef struct {
  Store *store;
  sqlite3_int64 revision;
  StoreHash domain, seal;
  Blob library;
  StoreHash lib_keys[STORE_LIMIT];
  unsigned base, count;
  uint32_t bytes;
  Binding items[STORE_LIMIT];
  /* A resolved reference selects the first earlier binding of the hash. */
  unsigned char refs[STORE_LIMIT][STORE_LIMIT];
  const char *locals[TERM_SCOPE];
  unsigned prefix;
  Machine machine;
  unsigned reused, checked, tests, contracts, proofs;
} Graph;

int problem(Store *s, const char *code, const char *name, const char *message);
int outside(Store *s, const char *code, const char *message);
int db_error(Store *s, const char *action);
int db_exec(Store *s, const char *sql);
int db_open(Store *s, const char *path, int mode);
int db_close(Store *s);
int db_begin(Store *s, int update, int rename_only, int *empty);
int db_end(Store *s, int commit);
int db_load(Graph *g);
int db_save(Graph *g);
int db_rename(Store *s, const char *from, const char *to);
int db_snapshot(Graph *g, const char *path);
int db_same(const Graph *source, const Graph *copy);

Graph *new_graph(Store *s);
int check_name(Store *s, const char *name);
int by_name(const Graph *g, const char *name);
int by_hash(const Graph *g, unsigned limit, const char *key);
int restore_terms(Graph *g);
int encode_terms(Graph *g);
int same_blob(Blob x, Blob y);
int compare_input(Graph *g, unsigned i, const Graph *old, int *type_same, int *body_same);
int print_term(FILE *out, const Term *t);
int verify_revision(Graph *g);
int update_revision(Graph *g, const Graph *old, const char *source, int argc, char **argv);
int signature_key(Graph *g, const char *text, StoreHash *out);
int query_revision(Graph *g, int argc, char **argv, FILE *out);

#endif
