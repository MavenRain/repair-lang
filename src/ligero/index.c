/* The trusted recorder has already validated the entire run. Each
   backend uses the same RXT1 file and a different private key. */
#include "ligero/private.h"
#include "ligero/tape.h"
#include <stdlib.h>
#include <string.h>

int lg_encode_rows(LgStream *stream, F *data, unsigned count) {
  unsigned i, j;
  for (i = 0; i < count; ++i) {
    F *a = data+i*LG_COLS;
    for (j = 0; j < LG_MASK; ++j)
      if (!lg_sample(stream, a+LG_PACK+j)) return 0;
    if (!extend(a, LG_PACK, LG_MASK, LG_COLS, GENERATOR)) return 0;
  }
  return 1;
}

int lg_prepare(LgProving *p, const LgMessage *m, View raw, View claim,
               Hash key, Hash *pin) {
  LgStream stream;
  LgTable *index = p->table+LG_INDEX;
  View inputs[] = {{key.b, PIN_SIZE}, raw};
  unsigned i, j;
  if (!lg_allocate(index, LG_INDEX, key) ||
      !lg_digest(&p->h, "private RXT1", inputs, 2, &p->header.seal)) return 0;
  for (i = 0; i < N; ++i)
    for (j = 0; j < FIXED; ++j)
      index->data[((i%LG_ROWS)*FIXED+j)*LG_COLS+i/LG_ROWS] = m[i].fixed[j];
  lg_stream(&stream, &p->h, key, 10);
  return lg_encode_rows(&stream, index->data, lg_width(LG_INDEX)) &&
         lg_commit(&p->h, index, p->header.root+LG_INDEX) &&
         lg_pin(&p->h, claim, &p->header, pin);
}

/* Only the cost executable has a synthetic tape. Its hash domain is
   disjoint from the one used by the public verifier. */
static int supported(const Trace *t) {
#ifdef LG_CALIBRATION
  View tape = {t->tape.p, t->tape.n}, name, body;
  return next_note(&tape, &name, &body) && !tape.n && name.n == 9 &&
         !memcmp(name.p, "synthetic", 9) && body.n == 6 &&
         !memcmp(body.p, "timing", 6);
#else
  return lg_supported(t);
#endif
}

/* Do not accept a claim or tape different from the canonical trace.
   The authenticated index fixes the private interpretation of the tape. */
int lg_bind(LgProving *p, Suite suite, const Trace *t, LgMessage *m,
            View raw, Hash key, Hash *pin) {
  Buffer canonical = {0};
  int ok = p && pin && t && m && raw.p && raw.n <= TRACE_LIMIT && t->tape.n &&
           encode_trace(t, &canonical) && canonical.n == raw.n &&
           !memcmp(canonical.p, raw.p, raw.n) &&
           supported(t) && lg_messages(t, m) &&
           lg_hash_init(&p->h, suite) &&
           lg_prepare(p, m, raw, (View){raw.p+24, CLAIM_SIZE}, key, pin);
  free(canonical.p);
  return ok;
}

int lg_index(Suite suite, const Trace *t, View raw, Hash key, Hash *pin) {
  LgProving p = {0};
  LgMessage *m = calloc(N, sizeof *m);
  int ok = m && pin && lg_bind(&p, suite, t, m, raw, key, pin);
  lg_release(&p);
  free(m);
  return ok;
}
