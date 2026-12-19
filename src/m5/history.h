#ifndef REPAIR_M5_HISTORY_H
#define REPAIR_M5_HISTORY_H

#include "m5/wire.h"

enum { COMMITS = 4096, PARENTS = 8 };
typedef struct {
  CommitId id;
  unsigned time, parents, parent[PARENTS];
} Commit;
typedef struct {
  Commit rows[COMMITS];
  unsigned count;
} Graph;
typedef struct { unsigned char seen[COMMITS]; } Reachable;

typedef struct {
  unsigned issue, fix, closed;
  int withheld;
} Example;
typedef enum { HELD = 1, OUTSIDE = 2, LATE_COMMIT = 4, LATE_CLOSE = 8 } Exclusion;

int lookup(const Graph *, const char *, unsigned *);
M5Status parse_graph(Graph *, char *);
int ancestors(const Graph *, unsigned, Reachable *);
unsigned exclusions(const Graph *, const Reachable *, const Example *, unsigned);
int at_open(const Graph *, unsigned, unsigned, unsigned *);
int pre_change(const Graph *, unsigned, unsigned, unsigned, unsigned, unsigned);

#endif
