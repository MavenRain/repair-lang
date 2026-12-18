/* Construct dishonest messages with fresh seeds and correct paths.
   The tests can reach the prover internals. The verifier cannot. */
#include "ligero/prove.c"
#include <stdio.h>

typedef enum {
  HONEST, WRONG_VERDICT, WRONG_COPY, WRONG_CODE, WRONG_ZERO, WRONG_SUM,
  WRONG_L, WRONG_R, WRONG_M, WRONG_O, WRONG_K, CASES
} Fault;

typedef struct {
  unsigned char claim[CLAIM_SIZE];
  Hash pin;
  Buffer proof;
} Artifact;

static int check(const Artifact *a, int expect) {
  Verdict result = VERDICTS;
  int ok = ligero_verify((View){a->pin.b, PIN_SIZE}, (View){a->claim, CLAIM_SIZE},
                         (View){a->proof.p, a->proof.n}, &result);
  return ok == expect && result == (expect ? PICKED : VERDICTS);
}

/* Row five is 7 * 8 = 56. Every wire is nonzero. Row three has
   an unused B input in the zero cycle. */
static int fixture(Trace *t, Buffer *raw) {
  Builder b;
  Wire a, w, z;
  if (!start(&b, t)) return 0;
  a = fixed_wire(&b, 7);
  w = fixed_wire(&b, 8);
  z = multiply(&b, a, w);
  assert_value(&b, z, 56);
  if (!finish(&b, is_value(&b, z, 56)) || t->claim.verdict != PICKED ||
      !note(t, "synthetic", (View){(const unsigned char *)"fixture", 7}) ||
      !proof_profile(SHA2_512, t->claim.field+PROFILE)) return 0;
  return encode_trace(t, raw);
}

static int forge(LgProving *p, LgMessage *m, View raw, Fault fault, Artifact *out) {
  Hash key, seed;
  View claim = {out->claim, CLAIM_SIZE};
  if (!seed_private(&key) || !seed_private(&seed)) return 0;
  if (fault >= WRONG_L && fault <= WRONG_K) {
    unsigned k = (unsigned)fault - WRONG_L;
    m[5].fixed[k] = plus(m[5].fixed[k], 1);
  }
  if (fault == WRONG_COPY) m[3].wire[1] = 1;
  if (fault == WRONG_VERDICT) out->claim[CLAIM_SIZE-1] = NO_EXTRACTION;
  /* Build the index on the synthetic relation. The caller of this
     private test deliberately supplies its own expected pin. */
  if (!lg_prepare(p, m, raw, claim, key, &out->pin) ||
      !lg_commit_witness(p, m, claim, seed) || !lg_respond(p, PICKED)) return 0;
  if (fault == WRONG_CODE || fault == WRONG_ZERO || fault == WRONG_SUM) {
    unsigned offset = fault == WRONG_CODE ? 0 : fault == WRONG_SUM ? LG_K : 2u*LG_K;
    p->answer[offset] = add(p->answer[offset], embed(1));
  }
  if (lg_terminal(p->answer) !=
      (fault == HONEST || fault == WRONG_VERDICT || fault == WRONG_CODE)) return 0;
  return lg_send(p, &out->proof);
}

static int make_case(Fault fault, Artifact *out) {
  LgProving p = {0};
  Trace *t = calloc(1, sizeof *t);
  LgMessage *m = calloc(N, sizeof *m);
  Buffer raw = {0};
  int ok = t && m && fixture(t, &raw) && lg_messages(t, m) &&
           lg_hash_init(&p.h, LG_SUITE);
  if (ok) {
    pack_claim(&t->claim, out->claim);
    ok = forge(&p, m, (View){raw.p, raw.n}, fault, out);
  }
  lg_release(&p);
  free(raw.p);
  free(m);
  discard_trace(t);
  return ok;
}

int main(void) {
  Artifact good = {0};
  unsigned f;
  int ok = make_case(HONEST, &good);
  for (f = WRONG_VERDICT; ok && f < CASES; ++f) {
    Artifact bad = {0};
    ok = check(&good, 1) && make_case((Fault)f, &bad) && check(&bad, 0);
    if (!ok) fprintf(stderr, "Ligero argument control %u failed. " BOUNDARY "\n", f);
    free(bad.proof.p);
  }
  free(good.proof.p);
  if (!ok) return 1;
  return puts("Ligero refused five selectors, copy, verdict, code, zero and sum. " BOUNDARY) < 0 ||
         fflush(stdout) != 0;
}
