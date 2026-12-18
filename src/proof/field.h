/* Prime field and challenge field. All public encodings are canonical. */
#ifndef REPAIR_FIELD_H
#define REPAIR_FIELD_H
#include <stddef.h>
#include <stdint.h>

typedef uint32_t F;
enum { P = 2013265921, GENERATOR = 31, EXT = 10 };
typedef struct { F v[EXT]; } E;

static inline F plus(F a, F b) { F s = a + b; return s < P ? s : s - P; }
static inline F minus(F a, F b) { return a >= b ? a - b : a + P - b; }
static inline F times(F a, F b) { return (F)((uint64_t)a * b % P); }
F power(F a, uint32_t e);
F root(unsigned order);
E embed(F);
E add(E, E);
E sub(E, E);
E scale(E, F);
E mul(E, E);
int same(E, E);
int inverse(E, E *);
int transform(F *, unsigned, int);
int extend(F *, unsigned, unsigned, unsigned, F);
#endif
