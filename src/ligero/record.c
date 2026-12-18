/* Only called after the S8 issuer or its exact private replay. */
#include "ligero/private.h"
#include <stdlib.h>
#include <string.h>

int ligero_record(const Trace *t, const char *dir, int replay) {
  Buffer raw = {0}, secret = {0}, old = {0};
  Hash key, pin;
  int ok = dir && bound_in(dir, "execution.rxt", TRACE_LIMIT, &raw);
  if (ok && replay) {
    ok = bound_in(dir, "ligero.key", PIN_SIZE, &secret) && secret.n == PIN_SIZE &&
         bound_in(dir, "ligero.pin", PIN_SIZE, &old) && old.n == PIN_SIZE;
    if (ok) memcpy(key.b, secret.p, PIN_SIZE);
  } else if (ok) ok = seed_private(&key);
  if (ok) ok = lg_index(LG_SUITE, t, (View){raw.p, raw.n}, key, &pin);
  if (ok && replay) ok = !memcmp(pin.b, old.p, PIN_SIZE);
  else if (ok) ok = write_in(dir, "ligero.key", (View){key.b, PIN_SIZE}) &&
                    write_in(dir, "ligero.pin", (View){pin.b, PIN_SIZE});
  free(raw.p);
  free(secret.p);
  free(old.p);
  return ok;
}
