#ifndef REPAIR_M6_READINGS_H
#define REPAIR_M6_READINGS_H

#include "m6/m6.h"

typedef struct { uint32_t n, limit; unsigned bits; } Direction;
typedef struct {
  uint32_t heights[M6_FUEL];
  unsigned count, pending;
  uint32_t next;
} Window;
typedef struct { Direction calls[M6_POINTS]; Window windows[M6_ROOTS]; } Readings;

M1Status check_readings(const Readings *);
M1Status read_directions(const char *, const char *, Readings *);
M1Status report_windows(const Readings *, Report *);
M1Status requirement(const char *, const char *, const char *, Readings *);
M1Status lean_proof(const Readings *, const Readings *, Report *);
M1Status guest_request(const Readings *, Report *);
M1Status guest_observations(const Readings *, Report *);
M1Status guest_schedule(const SourcePair *, Report *);
M1Status guest_row(const SourcePair *, const char *, unsigned, const char *,
                   const char *, const char *, const char *, const char *, Report *);

#endif
