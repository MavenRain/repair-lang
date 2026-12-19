#ifndef REPAIR_M5_GRADE_H
#define REPAIR_M5_GRADE_H
#include "m5/audit.h"
#include "m5/forecast.h"

/* A rank is one based. A zero records a miss only with eligible > 0.
   In particular an issue without a linked change has no graded miss. */
typedef struct { unsigned eligible, rank; } FirstHit;
typedef struct {
  const char *best[TOP];
  unsigned paths, parsed, limits, simple, functions, located, function_limits;
  unsigned outside, other, bytes, unavailable, mentioned, found;
  FirstHit hit;
} LocationScore;
typedef struct {
  const char *prediction[TOP];
  unsigned donors, anchor, conditioned, frequency;
  FirstHit hit;
} ShapeScore;

int m5_columns(char **, char **, unsigned);
M5Status file_scores(sqlite3 *, const Census *, char *, char *, Report *);
M5Status shape_scores(sqlite3 *, const Census *, char *, char *, Report *);
M5Status summarize_scores(const Census *, char *, char *, Report *);
M5Status disclosures(const Census *, char *, char *, int, Report *);
int count_history(const char *, unsigned, unsigned *);
typedef struct { unsigned total, shared, first; } LineCounts;
typedef struct { LineCounts minus, plus; } LineMatches;
M5Status quoted_change(const char *, char *, LineMatches *);
M5Status graded_pairs(const Census *, const char *, const char *, Report *);
M5Status issue_overlap(sqlite3 *, const Census *, const char *, char *, Report *);
enum { ROWS_HELD, NOT_REACHABLE, COMMITTED_LATE, CLOSED_LATE, ROWS_KEPT,
       UNIQUE_CHANGES, HISTORY_COLUMNS };
#endif
