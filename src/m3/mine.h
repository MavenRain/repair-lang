/* Bounded, pure data adapter. No filesystem, Git or proof privileges. */
#ifndef REPAIR_M3_MINE_H
#define REPAIR_M3_MINE_H

#include "m1/rust.h"

enum {
  M3_FILES = 8, M3_PATH = 160, M3_BLOB = 131072, M3_PACKET = 1048576,
  M3_SITES = 256, M3_EXAMPLES = 32, M3_RULES = 16, M3_HUNKS = 128,
  M3_KIND = 64, M3_KEY = 96, M3_OUTPUT = 262144
};

typedef enum {
  M3_OK, M3_INVALID, M3_STALE, M3_TYPE, M3_SCOPE, M3_BINDING, M3_NO_MATCH,
  M3_UNSUPPORTED, M3_SYNTAX, M3_BUDGET, M3_TOOL, M3_OVERLAP
} M3Status;
typedef enum {
  M3_LT, M3_LE, M3_GT, M3_GE, M3_EQ, M3_NE, M3_AND, M3_OR, M3_CALL
} M3Op;
typedef enum { M3_KEEP, M3_LEFT, M3_RIGHT, M3_SWAP } M3Move;
typedef enum { M3_WORD, M3_TRUTH, M3_I32 } M3Sort;
typedef enum { M3_NAME, M3_LITERAL, M3_DEFAULT } M3Form;
typedef enum { M3_IF, M3_WHILE, M3_TAIL } M3Role;
typedef enum { M3_INSERT, M3_DELETE, M3_REPLACE } M3Change;

typedef struct { char hex[41]; } M3Commit;
typedef struct { char text[M3_PATH]; } M3Path;
typedef struct {
  uint32_t time;
  M3Commit parent, commit;
  M3Path path;
  StoreHash before, after;
} M3File;
typedef struct {
  uint32_t cutoff, time;
  M3Commit tip;
  M3File file[M3_FILES];
  size_t count;
} M3History;
typedef struct {
  M3Form form;
  M3Sort sort;
  char name[M1_IDENT_CAP];
  uint32_t value;
  M1Span use;
} M3Atom;
typedef struct {
  M3Role role;
  M3Op op;
  char function[M1_IDENT_CAP], callee[M1_IDENT_CAP];
  M1Span decl, expr, token;
  M3Atom atom[2];
} M3Node;
typedef struct {
  M3Op from, to;
  M3Move move;
  M3Form first, second;
  int repeated;
} M3Pattern;
typedef struct {
  size_t file;
  M3Node old_node, new_node;
  StoreHash old_tree, new_tree, evidence;
  M3Pattern pattern;
} M3Example;
typedef struct {
  M3Pattern pattern;
  char key[M3_KEY];
  unsigned cost, votes;
  size_t support[M3_EXAMPLES], count;
} M3Rule;
typedef struct {
  size_t file;
  M3Change change;
  M1Span old_lines, new_lines, old_anchor, new_anchor;
  char before[M3_KIND], after[M3_KIND];
} M3Shape;
typedef struct {
  M3History history;
  StoreHash packet;
  M3Example examples[M3_EXAMPLES];
  M3Rule rules[M3_RULES];
  M3Shape shapes[M3_HUNKS];
  size_t nexamples, nrules, nshapes, skipped;
} M3Grammar;

typedef struct {
  char name[M1_IDENT_CAP];
  M3Sort sort;
  M1Span decl, type;
} M3Parameter;
typedef struct {
  M3Path path;
  StoreHash source, subtree, callee;
  M3Node node;
  M3Parameter params[2];
  unsigned arity, slot[2];
} M3Site;
typedef struct {
  M3Site site, readback;
  StoreHash profile, anchor;
  size_t matches[M3_RULES], count;
  unsigned char output[M1_SOURCE_CAP];
  size_t len;
  char operation[M1_OPERATION_CAP];
} M3Edit;

typedef struct { unsigned char *data; size_t len, cap; } M3Buffer;
typedef enum { M3_LEDGER, M3_TERMS, M3_BASELINE, M3_SELECTED, M3_PLAN } M3View;

const char *m3_status(M3Status);
const char *m3_token(M3Op);
const char *m3_role(M3Role);
int m3_write(M3Buffer *, const char *, ...);
int m3_equal(M1Bytes, M1Bytes);
int m3_digest(M1Bytes, M1Span, StoreHash *);
int m3_ident(const char *);
int m3_path(const char *);
int m3_frame(M1Bytes *, M1Bytes *);
M3Status m3_manifest(M1Bytes, M3History *);
M3Status m3_mine(M1Bytes, M3Grammar *);
M3Status m3_file(M3Grammar *, size_t, M1Bytes, M1Bytes, M1Bytes);
M3Status m3_generalize(const M3Node *, const M3Node *, M3Pattern *);
M3Status m3_group(M3Grammar *);
M3Status m3_locate(M1Bytes, const char *, const char *, M3Site *);
M3Status m3_propose(const M3Grammar *, M1Bytes, const char *, const char *,
                    const StoreHash *, M3Edit *);
M3Status m3_render(M3View, const M3Grammar *, const M3Edit *, M3Buffer *);
M3Status m3_dispatch(const char *, M1Bytes, M3Buffer *);
#endif
