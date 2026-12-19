#ifndef REPAIR_M5_COVERAGE_H
#define REPAIR_M5_COVERAGE_H
#include "m5/walk.h"

typedef struct {
  M3Status parse;
  unsigned functions, comparisons, admitted;
  unsigned outside, unsupported, limited;
} SiteCounts;

M5Status count_sites(M1Bytes, const char *, SiteCounts *);
#endif
