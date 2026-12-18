#ifndef REPAIR_RECORD_H
#define REPAIR_RECORD_H
#include "proof/trace.h"
#include "roles/compiler.h"

typedef struct {
  Builder b;
  Hasher hash;
  RoleBuild build;
  Arena arena;
  Wire labels[ROLE_CODES];
} Recorder;
typedef struct {
  uint64_t words[ROLE_FIELDS], answer;
  Wire input[ROLE_FIELDS], result;
} Call;
typedef struct { const unsigned char *p; size_t n; } Cursor;

View bytes_of(const char *);
int skip(Cursor *, const char *);
int decimal(Cursor *, uint64_t *);
int vector(Cursor *, unsigned, uint64_t *);
int frames(const char *, unsigned, uint64_t *);
int remember(Recorder *, const char *, View);
int identity_of(Recorder *, ClaimField, const char *, const View *, size_t);
int check_file(const char *, const char *, View);
int prepare_roles(Recorder *, View, const char *);
int call_role(Recorder *, Role, Call *);
int single_role(Recorder *, const char *, const char *);
int scalar(Recorder *, View, const char *, const char *, const char *);
int search_run(Recorder *, const char *);
int record_trace(Trace *, int, char **);
#endif
