/* Compare the verified private replay with independent executions.
   No output of this test enters the guest or its search. */
#include "checked.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char tag[256]; View data; } Item;

static int next(View *tape, Item *item) {
  unsigned len;
  size_t n;
  if (!tape->n) return 0;
  len = tape->p[0];
  if (!len || tape->n < len+5u) return 0;
  memcpy(item->tag, tape->p+1, len);
  item->tag[len] = 0;
  n = get32(tape->p+1+len);
  if (n > tape->n-len-5) return 0;
  item->data = (View){tape->p+5+len, n};
  tape->n -= 5+len+n;
  tape->p += 5+len+n;
  return 1;
}

static int file_equals(const char *dir, const char *name, View bytes) {
  Buffer b = {0};
  int ok = bound_in(dir, name, bytes.n, &b) && bytes.n == b.n &&
           (!b.n || !memcmp(b.p, bytes.p, b.n));
  free(b.p);
  return ok;
}

static int unique_file(View tape, const char *name, View *out) {
  int found = 0;
  while (tape.n) {
    Item item;
    if (!next(&tape, &item)) return 0;
    if (!strcmp(name, item.tag)) {
      if (found) return 0;
      *out = item.data;
      found = 1;
    }
  }
  return found;
}

static int across(View tape, const char *reference, const char *suffix) {
  char path[160];
  const char *const passes[] = {"first", "replay"};
  View seen = {0};
  unsigned i;
  for (i = 0; i < 2; ++i) {
    View value;
    int n = snprintf(path, sizeof path, "%s/%s", passes[i], suffix);
    if (n < 0 || (size_t)n >= sizeof path || !unique_file(tape, path, &value) ||
        !file_equals(reference, path, value)) return 0;
    if (i && (seen.n != value.n || (seen.n && memcmp(seen.p, value.p, seen.n)))) return 0;
    seen = value;
  }
  return 1;
}

static int rows(View tape, const char *ref) {
  static const char *const shared[] = {"fixed/counter.lang", "fixed/counter.rs",
    "fixed/theory/prove.lang", "claim.tsv", "selected.diff", "results.tsv"};
  static const char *const data[] = {"counter.rs", "readings.stdout", "rust.stdout", "direct.stdout"};
  unsigned i, j;
  for (i = 0; i < sizeof shared/sizeof shared[0]; ++i)
    if (!across(tape, ref, shared[i])) return 0;
  for (i = 0; i < 7; ++i) {
    for (j = 0; j < sizeof data/sizeof data[0]; ++j) {
      char path[100];
      int n = i < 6 ? snprintf(path, sizeof path, "row-%u/%s", i, data[j]) :
                      snprintf(path, sizeof path, "patched/%s", data[j]);
      if (n < 0 || (size_t)n >= sizeof path || !across(tape, ref, path)) return 0;
    }
  }
  return 1;
}

/* The engine has one call for each pair of equal Wasm and Errand
   frames. Compare both halves of each 64-bit argument and result. */
static int engine_call(const char *engine, unsigned slot, Item it) {
  const char *role, *host, *stem;
  char buf[2048], path[96];
  unsigned fields, i, row = slot;
  int n;
  size_t used;
  if (slot < 7) {
    role = "search";
    host = "proposal";
    stem = "search";
    fields = 12;
  } else if (slot < 19) {
    role = "apply_check";
    host = "application";
    stem = slot % 2 ? "authorize" : "check";
    row = (slot-7)/2;
    fields = 8;
  } else if (slot <= 20) {
    role = "replay";
    host = "comparison";
    stem = slot == 19 ? "select" : "combined";
    row = 0;
    fields = 16;
  } else return 0;
  if (strcmp(it.tag, role) || it.data.n != 8*(fields+1)) return 0;
  n = snprintf(buf, sizeof buf, "(module (func (export \"%s\") (param i64) (result i64)\n", host);
  if (n <= 0 || (size_t)n >= sizeof buf) return 0;
  used = (size_t)n;
  for (i = 0; i <= fields; ++i) {
    const unsigned char *arg = it.data.p+8*i;
    if (get32(arg+4) || get32(arg) >= 17) return 0;
    if (i == fields) break;
    n = snprintf(buf+used, sizeof buf-used,
      "(if (i64.eq (local.get 0) (i64.const %u)) (then (return (i64.const %u))))\n", i, get32(arg));
    if (n <= 0 || (size_t)n >= sizeof buf-used) return 0;
    used += (size_t)n;
  }
  n = snprintf(buf+used, sizeof buf-used, "(i64.const -1)))\n");
  if (n <= 0 || (size_t)n >= sizeof buf-used) return 0;
  used += (size_t)n;
  for (i = 0; i < 2; ++i) {
    n = snprintf(path, sizeof path, "%s-%u%s.%s", stem, row, !strcmp(stem, "check") ? "-0" : "",
                 i ? "stdout" : "wat");
    if (n < 0 || (size_t)n >= sizeof path) return 0;
    if (i) {
      n = snprintf(buf, sizeof buf, "%u\n", get32(it.data.p+8*fields));
      if (n <= 0 || (size_t)n >= sizeof buf) return 0;
      used = (size_t)n;
    }
    if (!file_equals(engine, path, (View){(const unsigned char *)buf, used})) return 0;
  }
  return 1;
}

static int calls(View tape, const char *engine) {
  unsigned count = 0;
  while (tape.n) {
    Item item;
    if (!next(&tape, &item)) return 0;
    if (count || !strcmp(item.tag, "search")) {
      if (count >= 42 || !engine_call(engine, count < 40 ? count % 20 : 20, item)) return 0;
      ++count;
    }
  }
  return count == 42;
}

/* A regression check for accidental plaintext copies. No statistical
   or cryptographic privacy conclusion follows from a substring test. */
static int contains(View v, View needle) {
  if (!needle.n) return 1;
  while (v.n >= needle.n) {
    const unsigned char *p = memchr(v.p, needle.p[0], v.n-needle.n+1);
    if (!p) return 0;
    if (!memcmp(p, needle.p, needle.n)) return 1;
    v.n -= (size_t)(p-v.p)+1;
    v.p = p+1;
  }
  return 0;
}

static int absent(const View *public_files, View secret) {
  unsigned i;
  for (i = 0; i < 3; ++i) if (contains(public_files[i], secret)) return 0;
  return 1;
}

static int no_raw_copies(const char *dir, View tape, const View *public_files) {
  static const char *const names[] = {
    "guest", "first/fixed/counter.rs", "first/fixed/counter.lang",
    "first/selected.diff", "first/plan.jsonl", "first/trace.tsv",
    "first/baseline/rust.stderr", "first/patched/receipt.json",
    "first/row-0/counter.rs", "first/row-1/counter.rs", "first/row-2/counter.rs",
    "first/row-3/counter.rs", "first/row-4/counter.rs", "first/row-5/counter.rs"
  };
  static const char *const secrets[] = {"private.key", "private.seal"
#ifdef S9_LIGERO
    , "ligero.key"
#endif
  };
  unsigned i;
  View invocation;
  const unsigned char *start, *end;
  for (i = 0; i < sizeof secrets/sizeof secrets[0]; ++i) {
    Buffer data = {0};
    int ok = bound_in(dir, secrets[i], PIN_SIZE, &data) && data.n == PIN_SIZE &&
             absent(public_files, (View){data.p, data.n});
    free(data.p);
    if (!ok) return 0;
  }
  for (i = 0; i < sizeof names/sizeof names[0]; ++i) {
    View private;
    if (!unique_file(tape, names[i], &private) || !absent(public_files, private)) return 0;
  }
  if (!unique_file(tape, "first/search.run", &invocation)) return 0;
  start = memchr(invocation.p, '/', invocation.n);
  if (!start) return 0;
  end = memchr(start, '\n', invocation.n-(size_t)(start-invocation.p));
  return end && end > start && absent(public_files, (View){start, (size_t)(end-start)});
}

static int audit(Trace *t, const char *dir, const char *engine, const char *ref) {
  Buffer pin = {0}, claim = {0}, proof = {0}, raw = {0};
  Verdict got = VERDICTS;
  int ok = bound_in(dir, TEST_PIN, PIN_SIZE, &pin) &&
           bound_in(dir, "claim", CLAIM_SIZE, &claim) &&
           bound_in(dir, TEST_PROOF, PROOF_CAP, &proof) &&
           checked_execution((View){pin.p, pin.n}, (View){claim.p, claim.n},
                            (View){proof.p, proof.n}, &got) && got == REPLAYED &&
           bound_in(dir, "execution.rxt", TRACE_LIMIT, &raw) &&
           decode_trace((View){raw.p, raw.n}, t) && checked_replay(t, dir);
  if (ok) {
    unsigned char statement[CLAIM_SIZE];
    View tape = {t->tape.p, t->tape.n};
    View files[] = {{pin.p, pin.n}, {claim.p, claim.n}, {proof.p, proof.n}};
    pack_claim(&t->claim, statement);
    ok = claim.n == CLAIM_SIZE && !memcmp(statement, claim.p, CLAIM_SIZE) &&
         calls(tape, engine) && rows(tape, ref) && no_raw_copies(dir, tape, files);
  }
  free(pin.p);
  free(claim.p);
  free(proof.p);
  free(raw.p);
  return ok;
}

int main(int argc, char **argv) {
  Trace *t = calloc(1, sizeof *t);
  int ok = argc == 4 && t && audit(t, argv[1], argv[2], argv[3]);
  discard_trace(t);
  if (!ok) return 1;
  return puts(TEST_NAME " private comparison matched 42 frames, 21 engine calls, six candidates and fresh patches. "
              BOUNDARY) < 0 || fflush(stdout) != 0;
}
