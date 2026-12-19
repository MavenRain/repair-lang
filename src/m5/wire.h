/* The adapters accept bounded byte packets on stdin. Errand owns paths. */
#ifndef REPAIR_M5_WIRE_H
#define REPAIR_M5_WIRE_H

#include "store/hash.h"
#include <stdio.h>
#include <string.h>

enum { M5_CAP = 8388608, M5_CASES = 196, M5_HISTORY = 518, M5_TARGETS = 156 };
typedef enum {
  M5_OK, M5_BAD, M5_LIMIT, M5_STALE, M5_TOOL, M5_UNSUPPORTED
} M5Status;
typedef struct { char oid[41]; } CommitId;
typedef struct { char *data; size_t size; } Packet;
typedef struct { char data[M5_CAP + 1]; size_t size; } Report;

int digest(const void *, size_t, StoreHash *);
int pinned(const char *, const char *);
int object_id(CommitId *, const char *);
int number(const char *, unsigned *);
char *take(char **, char);
M5Status packet(char *, size_t, char **, size_t);
M5Status receive(char **, size_t);
M5Status append_line(Report *, const char *, ...);
int deliver(M5Status, const Report *);

#endif
