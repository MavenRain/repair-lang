#include "proof/protocol.h"
#include <sys/random.h>
#include <unistd.h>

/* This file is deliberately absent from the verifier. */
int seed_private(Hash *out) {
  return out && getentropy(out->b, PIN_SIZE) == 0;
}
