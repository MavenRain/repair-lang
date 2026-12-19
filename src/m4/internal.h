#ifndef REPAIR_M4_INTERNAL_H
#define REPAIR_M4_INTERNAL_H
#include "m4/spec.h"
#include <string.h>

typedef enum {
  EXAMPLE, TEST_CASE, PRESERVE, LIMIT, NO_PANIC, PROPOSAL
} Kind;
typedef struct { uint32_t n, limit; } Input;
typedef struct { unsigned line, start, end; } Citation;
typedef struct {
  Kind kind;
  Citation cite;
  Input input;
  uint32_t word;
  unsigned offer;
} Duty;
typedef struct { unsigned len; Duty item[M4_DUTIES]; } Program;
typedef enum { RETURNED, PANICKED } Outcome;
typedef struct { Outcome outcome; uint32_t word; } Reading;
typedef struct {
  unsigned len;
  Input input[M4_POINTS];
  Reading value[M4_POINTS];
} Table;

#define TRY(expr) do { M4Status result_ = (expr); if (result_ != M4_OK) return result_; } while (0)
#define WRITE(out, ...) TRY(m4_emit(m2_append((out), __VA_ARGS__)))

M4Status m4_emit(M2Status);
int m4_take(M1Bytes *, const char *);
int m4_number(M1Bytes *, uint32_t *);
int m4_same(Input, Input);
int m4_exact(Kind);
const char *m4_name(Kind);
M4Status m4_conflicts(const Program *, const Table *, unsigned *, M2Buffer *);
M4Status m4_questions(M1Bytes, M2Buffer *);
M4Status m4_compile(const char *, M1Bytes *, M2Buffer *);
M4Status m4_load(M1Bytes, Program *, Table *);
M4Status m4_read(M1Bytes, Table *);
M4Status m4_terms(int, M1Bytes *, M2Buffer *);
M4Status m4_measure(const char *, M1Bytes *, M2Buffer *);
const Reading *m4_at(const Table *, Input);
int m4_met(const Duty *, const Table *, const Table *);

#endif
