/* Run only at the trusted compiler boundary. The verifier must get
   the expected pin independently of the untrusted proof supplier. */
#include "proof/trace.h"
#include <stdlib.h>
#include <string.h>

static int retain(const char *dir, const char *name, View bytes, int replay) {
  Buffer old = {0};
  int ok;
  if (!replay) return write_in(dir, name, bytes);
  ok = bound_in(dir, name, bytes.n, &old) && old.n == bytes.n &&
       !memcmp(old.p, bytes.p, old.n);
  free(old.p);
  return ok;
}

static int bind_trace(Trace *t, Suite suite, const char *dir, Hash key, int replay) {
  Hasher h;
  Hash pin, seal;
  unsigned char statement[CLAIM_SIZE];
  Buffer private_trace = {0};
  View claim = {statement, sizeof statement}, inputs[2];
  int ok;
  if (!valid_trace(t) || !dir || !t->tape.n || !hash_init(&h, suite)) return 0;
  inputs[0] = (View){key.b, PIN_SIZE};
  inputs[1] = (View){t->tape.p, t->tape.n};
  ok = proof_profile(suite, t->claim.field+PROFILE) &&
       digest(&h, "private inputs and outputs", inputs, 2, t->claim.field+TOOLS) &&
       index_root(t, &h, key, t->claim.field+INDEX) &&
       encode_trace(t, &private_trace);
  if (ok) {
    pack_claim(&t->claim, statement);
    inputs[1] = (View){private_trace.p, private_trace.n};
    ok = pin_claim(suite, claim, &pin) &&
         digest(&h, "private replay", inputs, 2, &seal) &&
         retain(dir, "execution.rxt", inputs[1], replay) &&
         (replay || write_in(dir, "private.key", inputs[0])) &&
         retain(dir, "private.seal", (View){seal.b, PIN_SIZE}, replay) &&
         retain(dir, "claim", claim, replay) &&
         retain(dir, "pin", (View){pin.b, PIN_SIZE}, replay);
  }
  free(private_trace.p);
  hash_clear(&h);
  return ok;
}

int issue(Trace *t, Suite suite, const char *dir) {
  Hash key;
  return seed_private(&key) && bind_trace(t, suite, dir, key, 0);
}

/* Start from a fresh compilation and fresh reads of the saved input
   bundle. Reuse only the original blinding key. Never write a file. */
int replay_record(Trace *t, Suite suite, const char *dir) {
  Buffer old = {0};
  Hash key;
  int ok = dir && bound_in(dir, "private.key", PIN_SIZE, &old) && old.n == PIN_SIZE;
  if (ok) memcpy(key.b, old.p, PIN_SIZE);
  free(old.p);
  return ok && bind_trace(t, suite, dir, key, 1);
}
