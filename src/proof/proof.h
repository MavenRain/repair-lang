/* Public statement and proof bytes. No compiler, witness or store dependency. */
#ifndef REPAIR_PROOF_H
#define REPAIR_PROOF_H
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned char b[64]; } Hash;
typedef enum { SHA2_512, BLAKE2_512, SUITES } Suite;
typedef enum {
  PROFILE, GUEST, LIBRARY, GUARDS, ARTIFACTS, LAWS, TOOLS, INDEX, HASH_COUNT
} ClaimField;
/* A selected operator never crosses this interface. */
typedef enum {
  RETURNED, PICKED, FINISHED, NO_MATCH, REFUTED, OBSERVED, STALE, REFUSED,
  NO_EXTRACTION, UNSUPPORTED, OUT_OF_BUDGET, MALFORMED, AMBIGUOUS,
  REPLAYED, VERDICTS
} Verdict;
enum { PIN_SIZE = 64, CLAIM_SIZE = HASH_COUNT * 64 + 1, PROOF_CAP = 33554432 };
typedef struct { Hash field[HASH_COUNT]; Verdict verdict; } Claim;
typedef struct { const unsigned char *p; size_t n; } View;
typedef struct { unsigned char *p; size_t n; } Buffer;

#define BOUNDARY "Indexed repair-lang execution on committed values only. " \
                 "Trust the compiler and input reader. Rust, extraction, host tools and law adequacy excluded."
int verify_execution(View pin, View claim, View proof, Verdict *result);
int pin_claim(Suite s, View claim, Hash *out);
int proof_profile(Suite s, Hash *out);
size_t proof_bytes(void);
int read_bound(const char *path, size_t cap, Buffer *);
int write_new(const char *path, View);
int file_in(char *out, size_t cap, const char *dir, const char *name);
int bound_in(const char *dir, const char *name, size_t cap, Buffer *);
int write_in(const char *dir, const char *name, View data);
#endif
