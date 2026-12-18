/* Only the verifier may return a checked verdict. */
#ifndef REPAIR_LIGERO_H
#define REPAIR_LIGERO_H
#include "proof/proof.h"
size_t ligero_bytes(void);
int ligero_verify(View pin, View claim, View proof, Verdict *result);
#endif
