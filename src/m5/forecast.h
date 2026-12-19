#ifndef REPAIR_M5_FORECAST_H
#define REPAIR_M5_FORECAST_H

#include "m5/wire.h"

enum { DONORS = 96, HYPOTHESES = 1024, NAME_LIMIT = 134, TOP = 5 };

typedef struct {
  char name[NAME_LIMIT];
  unsigned char donor[DONORS];
} Hypothesis;
typedef struct {
  Hypothesis items[HYPOTHESES];
  unsigned count;
} Patterns;
typedef struct { const char *name; unsigned support; } Ranked;

M5Status offer_shape(Patterns *, unsigned, const char *);
M5Status top_shapes(const Patterns *, const unsigned char *, Ranked *);

#endif
