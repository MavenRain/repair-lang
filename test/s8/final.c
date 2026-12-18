/* Test the last FRI equality with honest openings for the new positions.
   Keep this test's access to the prover internals out of the verifier. */
#include "proof/prove.c"
#include <stdio.h>

typedef struct {
  Proving prover;
  Trace *trace;
  Hash key, pin;
  unsigned char claim[CLAIM_SIZE];
  Buffer good, bad;
} Trial;

static int generate(Trial *a, Hasher *h, int false_verdict) {
  Builder b;
  Trace *t = a->trace;
  Claim public;
  Proving *p = &a->prover;
  Hash seed;
  View v = {a->claim, CLAIM_SIZE};
  Wire x, y, z;
  unsigned i;
  if (!start(&b, t)) return 0;
  x = fixed_wire(&b, 7);
  y = fixed_wire(&b, 8);
  z = multiply(&b, x, y);
  assert_value(&b, z, 56);
  if (!finish(&b, is_value(&b, z, 56)) ||
      !proof_profile(SHA2_512, t->claim.field+PROFILE) ||
      !seed_private(&a->key) || !seed_private(&seed)) return 0;
  p->hash = h;
  for (i = GUEST; i < INDEX; ++i) {
    unsigned char tag = (unsigned char)i;
    View bytes = {&tag, 1};
    if (!digest(h, "test only", &bytes, 1, t->claim.field+i)) return 0;
  }
  if (!key_tree(h, t, a->key, p->oracle, p->commitments.roots)) return 0;
  t->claim.field[INDEX] = p->commitments.roots[0];
  /* Build the entire transcript, including its pin and all openings,
     for a different public verdict. Use the actual first wire in FRI.
     Only the verifier's public boundary constraint distinguishes them. */
  if (t->claim.verdict != PICKED) return 0;
  public = t->claim;
  if (false_verdict) public.verdict = NO_EXTRACTION;
  pack_claim(&public, a->claim);
  return pin_claim(SHA2_512, v, &a->pin) && witness(p, t, seed) &&
         initial(h, v, p->commitments.roots[WIRE_TREE], &p->state, &p->coins) &&
         permutation(p, t, seed) &&
         mixing(h, &p->state, p->commitments.roots[PERM_TREE], &p->coins) &&
         fri(p, t->claim.verdict) && send_proof(p, (Space){a->good.p, a->good.n});
}

static int check(const Trial *a, const unsigned char *claim, Hash pin, Buffer proof, int ok) {
  Verdict out = VERDICTS;
  int result = verify_execution((View){pin.b, PIN_SIZE}, (View){claim, CLAIM_SIZE},
                                (View){proof.p, proof.n}, &out);
  return result == ok && out == (ok ? a->trace->claim.verdict : VERDICTS);
}

static int reindex(Trial *a, int omit) {
  Trace *t = a->trace;
  Claim c = t->claim;
  unsigned char claim[CLAIM_SIZE];
  Hash pin;
  int ok;
  Gate tmp = t->rows[3];
  if (!check(a, a->claim, a->pin, a->good, 1)) return 0;
  if (omit) {
    --t->count;
  } else {
    t->rows[3] = t->rows[4];
    t->rows[4] = tmp;
  }
  ok = valid_trace(t) && index_root(t, a->prover.hash, a->key, c.field+INDEX) &&
       memcmp(c.field[INDEX].b, t->claim.field[INDEX].b, PIN_SIZE);
  if (omit) ++t->count;
  else {
    t->rows[4] = t->rows[3];
    t->rows[3] = tmp;
  }
  pack_claim(&c, claim);
  return ok && pin_claim(SHA2_512, (View){claim, CLAIM_SIZE}, &pin) &&
         check(a, claim, pin, a->good, 0);
}

static int controls(Trial *a) {
  Proving *p = &a->prover;
  E *c = p->commitments.last;
  if (!check(a, a->claim, a->pin, a->good, 1)) return 0;
  /* This adds one at every evaluation point. Rebuild the entire proof
     from the same oracles, including every affected authentication path. */
  *c = add(*c, embed(1));
  if (!send_proof(p, (Space){a->bad.p, a->bad.n}) ||
      !check(a, a->claim, a->pin, a->bad, 0)) return 0;
  return reindex(a, 0) && reindex(a, 1) && check(a, a->claim, a->pin, a->good, 1);
}

static int trial(int false_verdict) {
  Trial a = {0};
  Hasher h = {0};
  unsigned i;
  int ok;
  a.trace = calloc(1, sizeof *a.trace);
  a.good.n = a.bad.n = proof_bytes();
  a.good.p = malloc(a.good.n);
  if (!false_verdict) a.bad.p = malloc(a.bad.n);
  ok = a.trace && a.good.p && (false_verdict || a.bad.p) && hash_init(&h, SHA2_512) &&
       generate(&a, &h, false_verdict);
  if (!ok) fprintf(stderr, "Could not generate the test proof. " BOUNDARY "\n");
  else if (false_verdict) {
    ok = check(&a, a.claim, a.pin, a.good, 0);
    if (!ok) fprintf(stderr, "Failed to reject the false verdict. " BOUNDARY "\n");
  } else ok = controls(&a);
  for (i = 0; i < TREES; ++i) oracle_free(a.prover.oracle+i);
  hash_clear(&h);
  free(a.good.p);
  free(a.bad.p);
  discard_trace(a.trace);
  return ok;
}

int main(void) {
  /* The last check of the first trial verifies the original proof.
     Generate the counterexample on a fresh index with fresh blinding. */
  if (!trial(0) || !trial(1)) return 1;
  return puts("Refused false polynomial and verdict, reordered and omitted gates. " BOUNDARY) < 0 ||
         fflush(stdout) != 0;
}
