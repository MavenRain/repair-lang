/* Mutate only the importer's private, just-read buffer. None of the
   saved bundle, checker or proof files is opened for writing. */
#include "proof/bundle.h"
#include "checked.h"
#include <stdio.h>
#include <stdlib.h>

typedef enum { OMIT, FLIP, FAIL_COMMAND, REORDER, SHORT_BUDGET } Damage;
typedef struct { const char *path; Damage kind; } Negative;
static const Negative *active;
static int observed_fault;

static int altered_read(const char *dir, const char *name, size_t cap, Buffer *v) {
  unsigned char *next;
  if (!active || strcmp(active->path, name)) return bound_in(dir, name, cap, v);
  if (active->kind == OMIT) {
    observed_fault = 1;
    return 0;
  }
  if (!bound_in(dir, name, cap, v) || !v->n) return 0;
  switch (active->kind) {
    case OMIT: return 0;
    case FLIP: v->p[0] ^= 1; break;
    case FAIL_COMMAND:
      if (v->n < 7 || memcmp(v->p, "exit 0\n", 7)) return 0;
      v->p[5] = '1';
      break;
    case REORDER:
      next = memchr(v->p, '\n', v->n);
      if (!next || (size_t)(next-v->p)+1 >= v->n || v->p[0] != '0' || next[1] != '1') return 0;
      v->p[0] = '1';
      next[1] = '0';
      break;
    case SHORT_BUDGET:
      if (v->n < 4 || memcmp(v->p, "0,6,", 4)) return 0;
      v->p[2] = '5';
      break;
  }
  observed_fault = 1;
  return 1;
}

#define bound_in altered_read
#include "proof/exchange.c"
#undef bound_in

typedef struct { Buffer pin, claim, proof, private; } Trial;

static int verified(const Trial *t) {
  Verdict v = VERDICTS;
  return checked_execution((View){t->pin.p, t->pin.n}, (View){t->claim.p, t->claim.n},
                          (View){t->proof.p, t->proof.n}, &v) && v == REPLAYED;
}

static int record_case(char **args, const Trace *saved, const Negative *fault) {
  Trace *t = calloc(1, sizeof *t);
  int ok;
  if (!t) return 0;
  active = fault;
  observed_fault = 0;
  ok = record_trace(t, 6, args);
  active = NULL;
  if (fault) ok = !ok && observed_fault;
  else {
    /* The test executable has its own identity. Compare the complete
       unblinded circuit, data, values, guest, artifacts and laws. */
    unsigned i;
    ok = ok && t->claim.verdict == saved->claim.verdict &&
         t->tape.n == saved->tape.n && !memcmp(t->tape.p, saved->tape.p, t->tape.n) &&
         t->count == saved->count && t->used == saved->used &&
         !memcmp(t->values, saved->values, t->used*sizeof(F));
    for (i = 0; ok && i < t->count; ++i)
      ok = !memcmp(t->rows[i].id, saved->rows[i].id, sizeof t->rows[i].id) &&
           !memcmp(t->rows[i].q, saved->rows[i].q, sizeof t->rows[i].q);
    for (i = GUEST; ok && i <= LAWS; ++i)
      if (i != GUARDS) ok = !memcmp(t->claim.field[i].b, saved->claim.field[i].b, PIN_SIZE);
  }
  discard_trace(t);
  return ok;
}

static int exercise(char **argv, Trial *t, Trace *saved) {
  static const Negative cases[] = {
    {"first/row-3/operation.json", OMIT},
    {"replay/search.inputs", REORDER},
    {"replay/search.inputs", SHORT_BUDGET},
    {"replay/authorization.stdout", FLIP},
    {"replay/row-1/validation.stdout", FLIP},
    {"replay/row-2/operation.json", FLIP},
    {"first/row-4/counter.rs", FLIP},
    {"replay/fixed/counter.lang", FLIP},
    {"first/fixed/theory/prove.lang", FLIP},
    {"first/claim.tsv", FLIP},
    {"first/baseline/rust.stderr", FLIP},
    {"replay/row-5/charon.run", FAIL_COMMAND},
    {"first/row-4/readings.stdout", FLIP},
    {"replay/row-2/receipt.json", FLIP},
    {"first/row-1/evidence.txt", FLIP},
    {"replay/selection.stdout", FLIP},
    {"first/selected.diff", FLIP},
    {"first/patched/rust.stdout", FLIP},
    {"review.stdout", FLIP},
    {"adapter/build.stdout", FLIP},
    {"comparison.txt", FLIP}
  };
  char *args[] = {argv[0], "search", NULL, argv[3], argv[4], argv[2]};
  unsigned char statement[CLAIM_SIZE];
  unsigned i;
  if (!verified(t) || !decode_trace((View){t->private.p, t->private.n}, saved) ||
      !checked_replay(saved, argv[1])) return 0;
  pack_claim(&saved->claim, statement);
  if (t->claim.n != CLAIM_SIZE || memcmp(statement, t->claim.p, CLAIM_SIZE) ||
      !record_case(args, saved, NULL)) return 0;
  for (i = 0; i < sizeof cases/sizeof cases[0]; ++i) {
    if (!verified(t) || !record_case(args, saved, cases+i)) {
      fprintf(stderr, "Private control %u failed. " BOUNDARY "\n", i);
      return 0;
    }
  }
  return verified(t) && printf(TEST_NAME " %u private refusals after valid proofs. " BOUNDARY "\n", i) > 0 &&
         fflush(stdout) == 0;
}

int main(int argc, char **argv) {
  Trial t = {0};
  Trace *saved = calloc(1, sizeof *saved);
  int ok = argc == 5 && saved &&
           bound_in(argv[1], TEST_PIN, PIN_SIZE, &t.pin) &&
           bound_in(argv[1], "claim", CLAIM_SIZE, &t.claim) &&
           bound_in(argv[1], TEST_PROOF, PROOF_CAP, &t.proof) &&
           bound_in(argv[1], "execution.rxt", TRACE_LIMIT, &t.private) &&
           exercise(argv, &t, saved);
  discard_trace(saved);
  free(t.pin.p);
  free(t.claim.p);
  free(t.proof.p);
  free(t.private.p);
  return ok ? 0 : 1;
}
