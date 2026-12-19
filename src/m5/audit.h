#ifndef REPAIR_M5_AUDIT_H
#define REPAIR_M5_AUDIT_H

#include "m5/history.h"
#include <sqlite3.h>

typedef enum { OPENING, GROUP, SINGLE } Link;
typedef struct {
  unsigned issue, rank, opened, edited, closed, changed;
  int recent, distinct, linked;
  Link link;
  CommitId base, target, closing;
  StoreHash title;
} Case;
typedef struct { Case row[M5_CASES]; } Census;

M5Status census(sqlite3 *, const char *, Census *);
M5Status crosscheck(sqlite3 *, const Census *, const char *, char *, Report *);
M5Status audit(sqlite3 *, const Census *, const char *, const char *, char *, const char *,
               Report *);
int row_number(sqlite3_stmt *, int, unsigned *);
const char *field(sqlite3_stmt *, int);
int start_rows(sqlite3 *, sqlite3_stmt **, const char *, const char *);
M5Status finish_rows(sqlite3_stmt *, M5Status);
int contains(const Census *, unsigned);
M5Status project_issue(const Case *, const char *, const char *, Report *);

#endif
