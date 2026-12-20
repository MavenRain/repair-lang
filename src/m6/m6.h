/* Two independently scoped replacements with a shared source revision. */
#ifndef REPAIR_M6_H
#define REPAIR_M6_H

#include "m1/rust.h"
#include "m5/wire.h"

#ifdef __clang__
M5Status append_line(Report *, const char *, ...) __attribute__((format(printf, 2, 3)));
#endif

enum { M6_GATES = 2, M6_CHOICES = 6, M6_ROWS = 36, M6_POINTS = 15,
       M6_ROOTS = 8, M6_FUEL = 4, M6_LOCATIONS = 1024, M6_PLAN = 8192 };

typedef enum { S14_RUST, S14_LEAN } S14Language;
typedef enum { LT, LE, GT, GE, EQ, NE } Guard;
typedef struct { Guard initial, further; } Guards;
typedef struct { M1Span binding, annotation, use; } Argument;
typedef struct {
  M1Span decl, selection, tree, condition, token;
  Argument left, right;
  Guard op;
} GuardSite;
typedef struct {
  S14Language language;
  M1Bytes source;
  StoreHash digest;
  GuardSite sites[M6_GATES];
} Scope;
typedef struct {
  StoreHash revision;
  Scope rust, lean;
} SourcePair;
typedef struct {
  unsigned ordinal;
  Guards guards;
  char text[M6_PLAN];
} Proposal;

const char *guard_text(Guard);
const char *guard_name(Guard);
const char *condition_type(S14Language, Guard);
int guard_at(const char *, Guard *);
int same_guards(Guards, Guards);
M1Status schedule(Guards, unsigned, Guards *);
M1Status rust_sites(M1Bytes, GuardSite *);
M1Status lean_sites(const char *, GuardSite *);
M1Status m6_packet(char *, size_t, char **, size_t);
M1Status check_sites(Scope *);
M1Status resolve_sources(const char *, const char *, const char *,
                         const char *, SourcePair *);
M1Status propose(const SourcePair *, unsigned, Proposal *);
M1Status apply_pair(const SourcePair *, const char *, unsigned, S14Language, Report *);
M1Status read_back(const SourcePair *, const char *, unsigned, const char *,
                   const char *, const char *);

#endif
