/* A second reader for the order of the private S7 exchange. It uses
   views only. It cannot open a file, discover a site or run a tool.
   The trusted S8 reader still checks the full contents and builds the
   arithmetic constraints. */
#include "ligero/tape.h"
#include <stdio.h>
#include <string.h>

enum { ROWS = 6, STOP = 6, REFUTATION = 8, OBSERVATION = 9 };

typedef struct { View inputs, outputs; } Batch;
typedef struct { View request, applied, readings; } Material;
typedef struct {
  View source, law, harness, plan, results, patch, selected;
  Batch search, authorization, validation[ROWS], selection;
  Material row[ROWS], patched;
  unsigned votes[ROWS], winner;
} RecordedPass;

static int equal(View a, View b) {
  return a.n == b.n && (!a.n || !memcmp(a.p, b.p, a.n));
}

static int file(View *tape, const char *dir, const char *name,
                const char *suffix, View *out) {
  char label[240];
  int n = snprintf(label, sizeof label, "%s%s%s%s", dir, *dir ? "/" : "", name, suffix);
  return n > 0 && (size_t)n < sizeof label && lg_item(tape, label, out);
}

static int required(View *tape, const char *dir, const char *name, View *out) {
  return file(tape, dir, name, "", out) && out->n;
}

static int command(View *tape, const char *dir, const char *name, View *out) {
  View record, err;
  return file(tape, dir, name, ".run", &record) && record.n && record.n <= 65536 &&
         file(tape, dir, name, ".stdout", out) && out->n <= 1048576 &&
         file(tape, dir, name, ".stderr", &err) && err.n <= 262144;
}

static int batch(View *tape, const char *dir, const char *name, int wasm, Batch *b) {
  return file(tape, dir, name, ".inputs", &b->inputs) && b->inputs.n <= 4096 &&
         (wasm ? command(tape, dir, name, &b->outputs) :
                 file(tape, dir, name, ".stdout", &b->outputs)) && b->outputs.n <= 128;
}

static int header(View *tape, View *reader, View *assumptions) {
  const char *a = "adapter";
  View profile, pin, copy, tmp;
  return required(tape, "", "profile.txt", &profile) &&
         required(tape, "", "profile.sha256", &pin) &&
         required(tape, "", "observer.lang", reader) &&
         required(tape, "", "assumptions.txt", assumptions) &&
         required(tape, "", "toolchain.sha256", &tmp) &&
         command(tape, "", "verify", &tmp) && command(tape, "", "final", &tmp) &&
         command(tape, a, "toolchain", &tmp) && command(tape, a, "executables", &tmp) &&
         command(tape, a, "sysroot", &tmp) && command(tape, a, "build", &tmp) &&
         required(tape, a, "toolchain.sha256", &tmp) &&
         required(tape, a, "profile.txt", &copy) && !equal(copy, profile) &&
         required(tape, a, "profile.sha256", &copy) && !equal(copy, pin) &&
         required(tape, a, "observer.lang", &copy) && equal(copy, *reader) &&
         required(tape, a, "assumptions.txt", &copy) && equal(copy, *assumptions) &&
         command(tape, a, "sort", &tmp) && command(tape, a, "verify", &tmp) &&
         command(tape, "", "targets", &tmp);
}

static int material(View *tape, const char *dir, int patch, Material *m) {
  View v, tmp;
  return required(tape, dir, "operation.json", &m->request) &&
         required(tape, dir, "counter.rs", &m->applied) &&
         command(tape, dir, patch ? "patch" : "apply", &v) &&
         (patch ? !v.n : equal(v, m->applied)) &&
         command(tape, dir, "charon", &tmp) && required(tape, dir, "input.llbc", &tmp) &&
         command(tape, dir, "graph", &v) &&
         required(tape, dir, "graph.json", &tmp) && equal(tmp, v) &&
         command(tape, dir, "readings", &m->readings) && m->readings.n &&
         command(tape, dir, "rust", &tmp) && command(tape, dir, "direct", &tmp) &&
         required(tape, dir, "evidence.txt", &tmp) && command(tape, dir, "record", &v) &&
         required(tape, dir, "receipt.json", &tmp) && equal(tmp, v);
}

static int pass_files(View *tape, const char *dir, int wasm, View reader, RecordedPass *p) {
  static const char *const fixed[] = {
    "fixed/src/rust_llbc_graph.lang", "fixed/theory/graph.lang", "fixed/theory/types.lang",
    "fixed/theory/decode.lang", "fixed/theory/frame.lang", "fixed/theory/semantics.lang"
  };
  char sub[64];
  unsigned i, unchanged = 0;
  int n;
  View tmp;
  if (!command(tape, dir, "close", &tmp) ||
      !required(tape, dir, "fixed/counter.rs", &p->source) ||
      !required(tape, dir, "fixed/counter.lang", &p->law) ||
      !required(tape, dir, "fixed/theory/prove.lang", &p->harness)) return 0;
  for (i = 0; i < sizeof fixed/sizeof fixed[0]; ++i)
    if (!required(tape, dir, fixed[i], &tmp)) return 0;
  if (!required(tape, dir, "fixed/observer.lang", &tmp) || !equal(tmp, reader) ||
      !required(tape, dir, "claim.tsv", &tmp) ||
      !required(tape, dir, "baseline/counter.rs", &tmp) || !equal(tmp, p->source) ||
      !command(tape, dir, "baseline/rust", &tmp) ||
      !required(tape, dir, "baseline/preflight.txt", &tmp) ||
      !required(tape, dir, "scope.txt", &tmp) || !command(tape, dir, "plan", &tmp) ||
      !required(tape, dir, "plan.jsonl", &p->plan) || !equal(tmp, p->plan) ||
      !required(tape, dir, "selected.json", &p->selected) ||
      !required(tape, dir, "selected.diff", &p->patch) ||
      !required(tape, dir, "results.tsv", &p->results) ||
      !required(tape, dir, "trace.tsv", &tmp) ||
      !batch(tape, dir, "search", wasm, &p->search) ||
      !batch(tape, dir, "authorization", wasm, &p->authorization) ||
      !batch(tape, dir, "selection", wasm, &p->selection)) return 0;
  for (i = 0; i < ROWS; ++i) {
    n = snprintf(sub, sizeof sub, "%s/row-%u", dir, i);
    if (n < 0 || (size_t)n >= sizeof sub || !material(tape, sub, 0, p->row+i) ||
        !batch(tape, sub, "validation", wasm, p->validation+i)) return 0;
    if (equal(p->source, p->row[i].applied)) ++unchanged;
  }
  n = snprintf(sub, sizeof sub, "%s/patched", dir);
  return n > 0 && (size_t)n < sizeof sub && unchanged == 1 &&
         material(tape, sub, 1, &p->patched) &&
         command(tape, dir, "selected/apply", &tmp) && equal(tmp, p->patched.applied) &&
         required(tape, dir, "selected/counter.rs", &tmp) && equal(tmp, p->patched.applied) &&
         command(tape, dir, "selected/diff", &tmp) && equal(tmp, p->patch);
}

/* The full-search alphabet is 0..16. Match each decimal batch to the
   corresponding binary frame before using its recomputed result. */
static int label(View *text, uint64_t value, unsigned char end) {
  size_t n;
  if (value >= ROLE_CODES) return 0;
  n = value < 10 ? 1u : 2u;
  if (text->n <= n || text->p[n] != end ||
      (n == 2 && text->p[0] != '1') || text->p[n-1] != '0'+value%10) return 0;
  text->p += n+1;
  text->n -= n+1;
  return 1;
}

static int call(View *tape, const View *images, Role role, Batch *batch, LgCall *c) {
  unsigned i, fields = role_spec(role)->fields;
  if (!lg_call(tape, images, role, c)) return 0;
  for (i = 0; i < fields; ++i)
    if (!label(&batch->inputs, c->word[i], i+1 == fields ? '\n' : ',')) return 0;
  return label(&batch->outputs, c->answer, '\n');
}

static int done(Batch b) {
  return !b.inputs.n && !b.outputs.n;
}

static int selection(View *tape, const View *images, Batch *batch,
                     const unsigned *left, const unsigned *right, unsigned *pick) {
  LgCall c;
  unsigned i;
  if (!call(tape, images, ROLE_REPLAY, batch, &c) || !done(*batch) ||
      c.word[0] != ROWS || c.word[1] != REFUTATION || c.word[2] != STOP ||
      c.word[3] != 1 || c.answer >= ROWS) return 0;
  for (i = 0; i < ROWS; ++i)
    if (c.word[4+i] != left[i] || c.word[4+ROWS+i] != right[i] ||
        left[i] != right[i] || left[i] != (i == c.answer ? OBSERVATION : REFUTATION))
      return 0;
  *pick = (unsigned)c.answer;
  return 1;
}

static int same_row(const Material *a, const Material *b) {
  return equal(a->request, b->request) && equal(a->applied, b->applied) &&
         equal(a->readings, b->readings);
}

static int pass_calls(View *tape, const View *images, RecordedPass *p) {
  unsigned i, j;
  LgCall c;
  View request;
  for (i = 0; i <= ROWS; ++i) {
    if (!call(tape, images, ROLE_SEARCH, &p->search, &c) || c.answer != i ||
        c.word[0] != i || c.word[1] != ROWS || c.word[2] != ROWS ||
        c.word[3] != 1 || c.word[4] >= ROWS || c.word[5] != 1 ||
        !equal(p->source, p->row[c.word[4]].applied)) return 0;
    for (j = 0; j < ROWS; ++j) if (c.word[6+j] != j) return 0;
  }
  if (!done(p->search)) return 0;
  for (i = 0; i < ROWS; ++i) {
    if (!call(tape, images, ROLE_APPLY, &p->authorization, &c) ||
        c.word[0] != i || c.word[1] != i || c.word[2] != ROWS || c.word[3] != 1 ||
        c.word[4] != STOP || c.word[5] != STOP || c.word[6] != 1 || c.word[7] ||
        c.answer != i || !call(tape, images, ROLE_APPLY, p->validation+i, &c) ||
        !done(p->validation[i]) || c.word[0] != i || c.word[1] != i ||
        c.word[2] != i || c.word[3] != 1 || c.word[4] != c.answer ||
        c.word[5] != c.answer || c.word[6] != (c.answer == REFUTATION) ||
        c.word[7] != 1 || (c.answer != REFUTATION && c.answer != OBSERVATION)) return 0;
    p->votes[i] = (unsigned)c.answer;
  }
  if (!done(p->authorization) ||
      !selection(tape, images, &p->selection, p->votes, p->votes, &p->winner)) return 0;
  request = p->row[p->winner].request;
  return same_row(&p->patched, p->row+p->winner) && p->selected.n == request.n+1 &&
         p->selected.p[request.n] == '\n' && !memcmp(p->selected.p, request.p, request.n);
}

int lg_search(View *tape, const View *images, Hasher *h, Hash checked, const Hash *want) {
  RecordedPass a, b;
  View laws[5], report;
  Batch combined, review;
  unsigned i, first, second;
  Hash got;
  if (!header(tape, laws+3, laws+4) ||
      !pass_files(tape, "first", 1, laws[3], &a) ||
      !pass_files(tape, "replay", 0, laws[3], &b) ||
      !equal(a.source, b.source) || !equal(a.law, b.law) || !equal(a.harness, b.harness) ||
      !equal(a.plan, b.plan) || !equal(a.results, b.results) ||
      !equal(a.patch, b.patch) || !equal(a.selected, b.selected)) return 0;
  for (i = 0; i < ROWS; ++i) if (!same_row(a.row+i, b.row+i)) return 0;
  laws[0] = (View){checked.b, PIN_SIZE};
  laws[1] = a.law;
  laws[2] = a.harness;
  return digest(h, "frozen search", laws, 5, &got) && !memcmp(got.b, want->b, PIN_SIZE) &&
         required(tape, "", "comparison.txt", &report) &&
         batch(tape, "", "combined", 1, &combined) && batch(tape, "", "review", 0, &review) &&
         pass_calls(tape, images, &a) && pass_calls(tape, images, &b) &&
         selection(tape, images, &combined, a.votes, b.votes, &first) &&
         selection(tape, images, &review, a.votes, b.votes, &second) &&
         first == second && first == a.winner && second == b.winner;
}
