/* Check the proofs on one exact file and the pins retained before
   proving. All mutations live only in the test process. */
#include "ligero/private.h"
#include "roles/roles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  Buffer claim, raw, stark, ligero, stark_pin, ligero_pin;
  const char *dir;
  unsigned count;
} Bundle;

static View view(Buffer b) {
  return (View){b.p, b.n};
}

static int both(const Bundle *b) {
  Verdict s = VERDICTS, l = VERDICTS;
  return verify_execution(view(b->stark_pin), view(b->claim), view(b->stark), &s) &&
         ligero_verify(view(b->ligero_pin), view(b->claim), view(b->ligero), &l) &&
         s == l && (unsigned)s == b->claim.p[CLAIM_SIZE-1];
}

static int matches(const Bundle *b, const char *file, Buffer want) {
  Buffer got = {0};
  int ok = bound_in(b->dir, file, want.n, &got) && got.n == want.n &&
           !memcmp(got.p, want.p, want.n);
  free(got.p);
  return ok;
}

static int swapped(Bundle *b, int ligero, Buffer pin, Buffer proof) {
  Verdict result = VERDICTS;
  int accepted;
  if (!both(b)) return 0;
  if (ligero) accepted = ligero_verify(view(pin), view(b->claim), view(proof), &result);
  else accepted = verify_execution(view(pin), view(b->claim), view(proof), &result);
  ++b->count;
  return !accepted && result == VERDICTS;
}

static int recheck(const Bundle *b, const Trace *t) {
  unsigned char claim[CLAIM_SIZE];
  pack_claim(&t->claim, claim);
  return b->claim.n == CLAIM_SIZE && !memcmp(b->claim.p, claim, CLAIM_SIZE) &&
         ligero_record(t, b->dir, 1);
}

/* Ask the private indexer about a well-framed but unsupported input,
   independently of the original file and pin. Never issue a proof. */
typedef enum {
  UNKNOWN_KIND, LOST_LAST, UNKNOWN_LABEL, SWAP_RECORDS, EXTRA_RECORD,
  WRONG_GUEST, WRONG_LIBRARY, WRONG_ARTIFACT, WRONG_LAWS, WRONG_PROFILE,
  SHORT_FRAME, WRONG_CALL, FAULTS
} TapeFault;

static int unsupported(Bundle *b, Trace *t, TapeFault fault) {
  Buffer raw = {0};
  Hash key, unused;
  Buffer saved = t->tape;
  Claim claim = t->claim;
  size_t start = 0, first = 0, second = 0, kind = 0, end = 0, full = saved.n;
  size_t entry = 0, length = 0;
  unsigned char *copy;
  unsigned records = 0;
  int ok;
  if (!both(b) || !recheck(b, t)) return 0;
  while (end < full) {
    size_t tag, n;
    start = end;
    tag = t->tape.p[start];
    if (!tag || tag+5 > full-start) return 0;
    n = get32(t->tape.p+start+1+tag);
    if (n > full-start-tag-5) return 0;
    if (tag == 5 && !memcmp(saved.p+start+1, "entry", 5) && n) entry = start+5+tag;
    length = start+1+tag;
    end += tag+5+n;
    if (++records == 1) first = end;
    if (records == 2 && n) {
      kind = start+5+tag;
      second = end;
    }
  }
  if (!kind || !start || full > TAPE_LIMIT || get32(saved.p+length) < 8 ||
      !seed_private(&key)) return 0;
  copy = malloc(full+(second-first));
  if (!copy) return 0;
  memcpy(copy, saved.p, full);
  t->tape.p = copy;
  switch (fault) {
    case UNKNOWN_KIND: copy[kind] ^= 1u; break;
    case LOST_LAST: t->tape.n = start; break;
    case UNKNOWN_LABEL: copy[start+1] ^= 1u; break;
    case SWAP_RECORDS:
      memcpy(copy, saved.p+first, second-first);
      memcpy(copy+second-first, saved.p, first);
      break;
    case EXTRA_RECORD:
      memcpy(copy+full, saved.p+first, second-first);
      t->tape.n += second-first;
      break;
    case WRONG_GUEST: t->claim.field[GUEST].b[0] ^= 1u; break;
    case WRONG_LIBRARY: t->claim.field[LIBRARY].b[0] ^= 1u; break;
    case WRONG_ARTIFACT: t->claim.field[ARTIFACTS].b[0] ^= 1u; break;
    case WRONG_LAWS: t->claim.field[LAWS].b[0] ^= 1u; break;
    case WRONG_PROFILE: t->claim.field[PROFILE].b[0] ^= 1u; break;
    case SHORT_FRAME:
      put32(copy+length, get32(saved.p+length)-8);
      t->tape.n -= 8;
      break;
    case WRONG_CALL:
      if (entry) copy[entry] = 0;
      else copy[full-1] ^= 1u;
      break;
    case FAULTS: t->tape = saved; free(copy); return 0;
  }
  ok = encode_trace(t, &raw) && !lg_index(LG_SUITE, t, view(raw), key, &unused);
  t->tape = saved;
  t->claim = claim;
  free(copy);
  free(raw.p);
  if (!ok) fprintf(stderr, "Tape control %u failed. " BOUNDARY "\n", (unsigned)fault);
  ++b->count;
  return ok;
}

/* Recompute the image digest after shortening a module outside the
   standalone call. A matching hash cannot certify a partial program.
   Keep the claim, private recording and expected pins on disk intact. */
static int partial_image(Bundle *b, Trace *t) {
  Buffer saved = t->tape, raw = {0};
  Hash old = t->claim.field[ARTIFACTS], key, unused;
  Hasher h = {0};
  View tape = view(saved), label, item, images[ROLE_COUNT+1];
  unsigned char *copy;
  size_t start, cut;
  unsigned i, other;
  int ok;
  if (t->claim.verdict == RETURNED || t->claim.verdict == REPLAYED) return 1;
  if (!both(b) || !recheck(b, t) || !seed_private(&key) ||
      !next_note(&tape, &label, &item) || !next_note(&tape, &label, &item)) return 0;
  for (i = 0; i <= ROLE_COUNT; ++i)
    if (!next_note(&tape, &label, images+i)) return 0;
  while (tape.n) if (!next_note(&tape, &label, &item)) return 0;
  other = label.n == 6 && !memcmp(label.p, "search", 6) ? ROLE_REPLAY : ROLE_SEARCH;
  if (images[other].n < 2) return 0;
  start = (size_t)(images[other].p-saved.p);
  --images[other].n;
  cut = start + images[other].n;
  if (start < 4 || cut >= saved.n) return 0;
  copy = malloc(saved.n);
  if (!copy) return 0;
  memcpy(copy, saved.p, cut);
  put32(copy+start-4, (uint32_t)images[other].n);
  memcpy(copy+cut, saved.p+cut+1, saved.n-cut-1);
  t->tape = (Buffer){copy, saved.n-1};
  ok = hash_init(&h, SHA2_512) &&
       digest(&h, "roles and Errand", images, ROLE_COUNT+1, t->claim.field+ARTIFACTS) &&
       encode_trace(t, &raw);
  if (ok && lg_index(LG_SUITE, t, view(raw), key, &unused)) {
    fprintf(stderr, "Partial role image accepted. " BOUNDARY "\n");
    ok = 0;
  }
  t->claim.field[ARTIFACTS] = old;
  t->tape = saved;
  hash_clear(&h);
  free(copy);
  free(raw.p);
  ++b->count;
  return ok;
}

static int changed(Bundle *b, Trace *t, unsigned which) {
  Gate saved;
  F old;
  int refused;
  if (!both(b) || !recheck(b, t) || t->count < 5 || t->used < 2 || !t->tape.n) return 0;
  switch (which) {
    case 0:
      saved = t->rows[3];
      t->rows[3] = t->rows[4];
      t->rows[4] = saved;
      refused = !recheck(b, t);
      t->rows[4] = t->rows[3];
      t->rows[3] = saved;
      break;
    case 1:
      --t->count;
      refused = !recheck(b, t);
      ++t->count;
      break;
    case 2:
      old = t->values[1];
      t->values[1] = plus(old, 1);
      refused = !recheck(b, t);
      t->values[1] = old;
      break;
    case 3:
      if (t->tape.n < 6) return 0;
      t->tape.p[1] ^= 1u;
      refused = !recheck(b, t);
      t->tape.p[1] ^= 1u;
      break;
    case 4:
      --t->tape.n;
      refused = !recheck(b, t);
      ++t->tape.n;
      break;
    default: return 0;
  }
  ++b->count;
  return refused;
}

static int inspect(Bundle *b) {
  Trace *t = calloc(1, sizeof *t);
  Buffer k1 = {0}, k2 = {0};
  unsigned i;
  int ok = t && both(b) && memcmp(b->stark_pin.p, b->ligero_pin.p, PIN_SIZE) &&
           matches(b, "pin", b->stark_pin) && matches(b, "ligero.pin", b->ligero_pin) &&
           matches(b, "spent", b->stark_pin) && matches(b, "ligero.spent", b->ligero_pin) &&
           bound_in(b->dir, "private.key", PIN_SIZE, &k1) && k1.n == PIN_SIZE &&
           bound_in(b->dir, "ligero.key", PIN_SIZE, &k2) && k2.n == PIN_SIZE &&
           memcmp(k1.p, k2.p, PIN_SIZE) && decode_trace(view(b->raw), t) &&
           replay_record(t, SHA2_512, b->dir) && recheck(b, t) &&
           partial_image(b, t) &&
           swapped(b, 1, b->stark_pin, b->ligero) && swapped(b, 0, b->ligero_pin, b->stark) &&
           swapped(b, 1, b->ligero_pin, b->stark) && swapped(b, 0, b->stark_pin, b->ligero) &&
           swapped(b, 1, b->stark_pin, b->stark) && swapped(b, 0, b->ligero_pin, b->ligero);
  for (i = 0; ok && i < 5; ++i) ok = changed(b, t, i);
  if (ok) {
    for (i = 0; i < FAULTS; ++i)
      if (!unsupported(b, t, (TapeFault)i)) ok = 0;
    ok = ok && both(b) && recheck(b, t) && matches(b, "execution.rxt", b->raw);
  }
  free(k1.p);
  free(k2.p);
  discard_trace(t);
  return ok;
}

int main(int argc, char **argv) {
  Bundle b = {0};
  int ok = argc == 4;
  if (ok) {
    b.dir = argv[1];
    ok = read_bound(argv[2], PIN_SIZE, &b.stark_pin) &&
         read_bound(argv[3], PIN_SIZE, &b.ligero_pin) &&
         bound_in(b.dir, "claim", CLAIM_SIZE, &b.claim) &&
         bound_in(b.dir, "proof", PROOF_CAP, &b.stark) &&
         bound_in(b.dir, "ligero.proof", LG_BYTES, &b.ligero) &&
         bound_in(b.dir, "execution.rxt", TRACE_LIMIT, &b.raw) && inspect(&b);
  }
  free(b.claim.p);
  free(b.raw.p);
  free(b.stark.p);
  free(b.ligero.p);
  free(b.stark_pin.p);
  free(b.ligero_pin.p);
  if (!ok) return 1;
  return printf("Same RXT1, pins and verdict checked. %u paired refusals. " BOUNDARY "\n",
                b.count) < 0 || fflush(stdout) != 0;
}
