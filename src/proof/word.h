#ifndef REPAIR_WORD_H
#define REPAIR_WORD_H
#include "proof/trace.h"
#include "ir.h"

/* Little-endian octets, each fixed or range checked. */
typedef struct { Wire digit[8]; } ScalarWord;
ScalarWord constant_word(Builder *, uint64_t);
ScalarWord flag_word(Builder *, Wire);
Wire word_equal(Builder *, ScalarWord, ScalarWord);
ScalarWord mux_word(Builder *, Wire, ScalarWord, ScalarWord);
ScalarWord arithmetic(Builder *, IrOp, ScalarWord, ScalarWord);
uint64_t reading(const Builder *, ScalarWord);
#endif
