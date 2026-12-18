/* Checked private view of one completed S7 exchange. */
#ifndef REPAIR_BUNDLE_H
#define REPAIR_BUNDLE_H
#include "proof/record.h"
#include "m1/rust.h"
#include <string.h>

enum { ALTERNATIVES = 6, CHECKS = 3 };
typedef struct { View body; StoreHash key; } FileData;
typedef struct { FileData record, output, error; } Invocation;
typedef struct { uint32_t left, right, required; } LawPoint;
typedef struct { uint32_t word; int panic; } Observation;
typedef struct {
  M1Edit edit;
  M1Site destination;
  FileData request, applied, evidence, receipt, readings;
  Observation observed[CHECKS];
  unsigned from, to, verdict, direct, pending;
} Attempt;
typedef struct {
  FileData source, specification, harness;
  M1Site site;
  LawPoint point[CHECKS];
  FileData preflight, plan, diff, selection, results, scope, rows;
  Attempt row[ALTERNATIVES], patch;
  Call search[ALTERNATIVES+1], auth[ALTERNATIVES], check[ALTERNATIVES], select;
  unsigned winner;
} Pass;
typedef struct {
  Recorder *rec;
  const char *root;
  FileData profile, tools, reader, assumptions;
  Pass pass[2];
  Call combined, review;
} Bundle;

int file_data(Bundle *, const char *, const char *, size_t, FileData *);
int command_data(Bundle *, const char *, const char *, View, unsigned, Invocation *);
int tool_pins(FileData);
int command_kind(Cursor, const char *);
int same_data(View, View);
int matches(FileData, const char *);
int read_attempt(Bundle *, Pass *, const char *, unsigned, int, Attempt *);
int proof_status(const Invocation *, int);
int pair_readings(Pass *, FileData);
int run_constraints(Bundle *);

static inline M1Bytes source_of(FileData f) {
  M1Bytes src = {f.body.p, f.body.n};
  return src;
}

static inline Cursor cursor_of(FileData f) {
  Cursor text = {f.body.p, f.body.n};
  return text;
}

static inline int consume(Cursor *c, View v) {
  if (c->n < v.n || (v.n && memcmp(c->p, v.p, v.n))) return 0;
  if (v.n) c->p += v.n;
  c->n -= v.n;
  return 1;
}
#endif
