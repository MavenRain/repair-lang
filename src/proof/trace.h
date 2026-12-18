#ifndef REPAIR_TRACE_H
#define REPAIR_TRACE_H
#include "proof/protocol.h"

/* RXT1 private arithmetic trace. Wire zero is the constant zero.
   The index contains selectors and copy cycles. Values are witnesses. */
enum { TAPE_LIMIT = 8388608, TRACE_LIMIT = 12582912, MAX_VALUES = 3*N };
typedef struct { unsigned id[3]; F q[5]; } Gate;
typedef struct {
  Gate rows[N];
  F values[MAX_VALUES];
  unsigned count, used;
  Buffer tape;
  Claim claim;
} Trace;
typedef struct { unsigned id; } Wire;
typedef struct {
  Trace *t;
  int ok;
  Wire zero, one;
} Builder;

int start(Builder *, Trace *);
Wire fixed_wire(Builder *, F);
Wire given(Builder *, F);
Wire linear(Builder *, Wire, F, Wire, F, F);
Wire multiply(Builder *, Wire, Wire);
Wire equal_wire(Builder *, Wire, Wire);
Wire is_value(Builder *, Wire, F);
Wire choose(Builder *, Wire, Wire, Wire);
Wire bit_wire(Builder *, F);
void assert_wire(Builder *, Wire, Wire);
void assert_value(Builder *, Wire, F);
F value(const Builder *, Wire);
int finish(Builder *, Wire);
int valid_trace(const Trace *);
int note(Trace *, const char *, View);
int next_note(View *, View *, View *);
int encode_trace(const Trace *, Buffer *);
int decode_trace(View, Trace *);
void discard_trace(Trace *);
int issue(Trace *, Suite, const char *);
int replay_record(Trace *, Suite, const char *);
int prove_files(const char *, const char *);
int index_root(const Trace *, Hasher *, Hash, Hash *);
int prove(const Trace *, Hasher *, Hash, View, Buffer *);
#endif
