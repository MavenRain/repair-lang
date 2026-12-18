/* Import the completed Wasm and Errand passes. No search is launched
   by this reader. Every pathname component is fixed by the schema. */
#include "proof/bundle.h"
#include <stdio.h>
#include <stdlib.h>

static const char source_key[] = "sha256:3cc0f2dbbbdda2eaad25e7a2278fc0925aeb92776cab9fd8d24ea5b92a36bd2d";
static const char claim_key[] = "sha256:469d3c06c12103b99e4aa89216cc594a6696d1c4199f55765243afeb591db399";
static const char harness_key[] = "sha256:14cec639b62630c62dcddc86cc1210315149a375702d5db8ecfe63c01a2a5d31";

static int line(Cursor *c, View *out) {
  const unsigned char *end = memchr(c->p, '\n', c->n);
  if (!end) return 0;
  out->p = c->p;
  out->n = (size_t)(end-c->p);
  return consume(c, *out) && skip(c, "\n");
}

static int module_pins(Bundle *b, FileData tools) {
  Invocation targets;
  Cursor c = cursor_of(b->tools);
  StoreHash generated;
  const RoleBuild *m = &b->rec->build;
  View root = {0};
  unsigned i;
  if (!command_data(b, "", "targets", bytes_of(""), 0, &targets) ||
      !m1_hash((M1Bytes){(const unsigned char *)m->verifier, m->length}, &generated)) return 0;
  if (!consume(&c, tools.body) || !consume(&c, targets.output.body) || c.n) return 0;
  c = cursor_of(targets.output);
  for (i = 0; i < 11; ++i) {
    static const char *const names[] = {
      "/build/repair.lang", "/build/role-host", "/build/roles/search.wasm",
      "/build/roles/apply_check.wasm", "/build/roles/replay.wasm", "/build/roles/verify.lang",
      "/targets/abi.lang", "/targets/laws.lang", "/targets/obligations.lang",
      "/targets/policy.lang", "/targets/verify.lang"
    };
    View text;
    const char *hash = i == 0 ? m->guest.tag : i == 1 ? NULL :
                       i < 5 ? m->images[i-2].digest.tag : i == 5 ? generated.tag :
                       i == 8 ? m->guards.tag : NULL;
    size_t j, k = strlen(names[i]);
    /* Every listed path is one root followed by the exact pinned name. */
    if (!line(&c, &text) || text.n < 66+k || memcmp(text.p+64, "  /", 3) ||
        memcmp(text.p+text.n-k, names[i], k) ||
        (i && (text.n-66-k != root.n || memcmp(text.p+66, root.p, root.n))) ||
        (hash && memcmp(text.p, hash+7, 64))) return 0;
    if (!i) {
      root.p = text.p+66;
      root.n = text.n-66-k;
    }
    for (j = 0; j < 64; ++j)
      if (!strchr("0123456789abcdef", text.p[j]) || !text.p[j]) return 0;
  }
  return !c.n;
}

static int adapter(Bundle *b) {
  FileData tools, reader, assumptions, profile, pin;
  Invocation paths, exe, rust, sources, sorted, verify;
  unsigned char *input;
  View empty = bytes_of("");
  Cursor c, outer;
  size_t size;
  int ok;
  if (!command_data(b, "adapter", "toolchain", empty, 0, &paths) ||
      !command_data(b, "adapter", "executables", empty, 0, &exe) ||
      !command_data(b, "adapter", "sysroot", empty, 0, &rust) ||
      !command_data(b, "adapter", "build", empty, 0, &sources) ||
      !file_data(b, "adapter", "toolchain.sha256", 1048576, &tools) ||
      !file_data(b, "adapter", "profile.txt", 8192, &profile) ||
      !file_data(b, "adapter", "profile.sha256", 96, &pin) ||
      !file_data(b, "adapter", "observer.lang", 1048576, &reader) ||
      !file_data(b, "adapter", "assumptions.txt", 32768, &assumptions) ||
      !same_data(reader.body, b->reader.body) || !same_data(assumptions.body, b->assumptions.body))
    return 0;
  c = cursor_of(pin);
  if (!skip(&c, profile.key.tag) || !skip(&c, "\n") || c.n) return 0;
  c = cursor_of(profile);
  outer = cursor_of(b->profile);
  if (!paths.output.body.n || !skip(&c, "repair-m1-v1\nsysroot ") ||
      !consume(&c, paths.output.body) || !skip(&c, "tools ") || !skip(&c, tools.key.tag) ||
      !skip(&outer, "repair-m1-v1\nsysroot ") || !consume(&outer, paths.output.body) ||
      !skip(&outer, "tools ") || !skip(&outer, b->tools.key.tag) ||
      !consume(&outer, (View){c.p,c.n}) || outer.n) return 0;
  size = exe.output.body.n + rust.output.body.n + sources.output.body.n;
  if (size != tools.body.n || !exe.output.body.n || !rust.output.body.n || !sources.output.body.n)
    return 0;
  input = malloc(size);
  if (!input) return 0;
  memcpy(input, exe.output.body.p, exe.output.body.n);
  memcpy(input+exe.output.body.n, rust.output.body.p, rust.output.body.n);
  memcpy(input+exe.output.body.n+rust.output.body.n, sources.output.body.p, sources.output.body.n);
  ok = command_data(b, "adapter", "sort", (View){input,size}, 0, &sorted);
  free(input);
  return ok && same_data(sorted.output.body, tools.body) && tool_pins(tools) &&
         command_data(b, "adapter", "verify", tools.body, 0, &verify) && module_pins(b, tools);
}

static int common(Bundle *b) {
  FileData pin;
  Invocation cmd;
  Cursor c;
  char profile[96];
  int n;
  if (!file_data(b, "", "profile.txt", 8192, &b->profile) ||
      !file_data(b, "", "profile.sha256", 96, &pin) ||
      !file_data(b, "", "observer.lang", 1048576, &b->reader) ||
      !file_data(b, "", "assumptions.txt", 32768, &b->assumptions) ||
      !file_data(b, "", "toolchain.sha256", 1048576, &b->tools) ||
      !command_data(b, "", "verify", b->tools.body, 0, &cmd) ||
      !command_data(b, "", "final", b->tools.body, 0, &cmd) ||
      strcmp(b->reader.key.tag, "sha256:63b7c5eb53b8382a1c8eaa041b99626503e9b3125d4649147cd8489db7210730") ||
      strcmp(b->assumptions.key.tag, "sha256:943b6ec56bed7c23768635ee663d56c4ac1c597c98b599e12c3247233c0d9ef8") ||
      !adapter(b)) return 0;
  n = snprintf(profile, sizeof profile, "%s\n", b->profile.key.tag);
  c = cursor_of(b->profile);
  return n > 0 && (size_t)n < sizeof profile && matches(pin, profile) &&
         skip(&c, "repair-m1-v1\nsysroot /") && line(&c, &pin.body) &&
         skip(&c, "tools ") && skip(&c, b->tools.key.tag) &&
         skip(&c, "\nreader ") && skip(&c, b->reader.key.tag) &&
         skip(&c, "\nassumptions ") && skip(&c, b->assumptions.key.tag) &&
         skip(&c, "\n") && skip(&c, source_key) && skip(&c, "  counter.rs\n") &&
         skip(&c, claim_key) && skip(&c, "  counter.lang\n") &&
         skip(&c, harness_key) && skip(&c, "  theory/prove.lang\n");
}

static int pinned(Bundle *b, Pass *p, const char *dir) {
  static const char *const names[] = {
    "counter.rs", "counter.lang", "theory/prove.lang", "src/rust_llbc_graph.lang",
    "theory/graph.lang", "theory/types.lang", "theory/decode.lang", "theory/frame.lang",
    "theory/semantics.lang"
  };
  static const char *const expected[] = {
    source_key, claim_key, harness_key,
    "sha256:05e92a79ae8fc9b340cf1410f3027e63c4c02c0b04aad0263ba6c024f46df8d1",
    "sha256:1051cd492853f645b74dfc89a11d4693faea8db462c674d587f2e8251cb12aec",
    "sha256:ded1b4e7f49f220c4f8bd492142b1f1c19db17fe46bcecf7044160a2b183fd30",
    "sha256:bf02669670be2f18fa74985fae09c6bea1e893a57c20877e10d75c9b07fe0ee6",
    "sha256:f845006dcc2ba05e38a1c0b32b8d61897a33eca1ff9316bfe48ce42afc7ed9b7",
    "sha256:2a15c944eecb5517e1644df487573bb66d5062162a16a5692d631db010ed5ba9",
  };
  FileData fixed, table;
  Cursor c = cursor_of(b->profile);
  unsigned i;
  char path[192];
  Invocation close;
  if (!command_data(b, dir, "close", b->tools.body, 0, &close)) return 0;
  for (i = 0; i < 5; ++i) if (!line(&c, &fixed.body)) return 0;
  for (i = 0; i < sizeof names/sizeof names[0]; ++i) {
    int n = snprintf(path, sizeof path, "fixed/%s", names[i]);
    if (n < 0 || (size_t)n >= sizeof path ||
        !file_data(b, dir, path, 1048576, &fixed) || strcmp(expected[i], fixed.key.tag) ||
        !skip(&c, fixed.key.tag) || !skip(&c, "  ") || !skip(&c, names[i]) || !skip(&c, "\n"))
      return 0;
    if (i == 0) p->source = fixed;
    if (i == 1) p->specification = fixed;
    if (i == 2) p->harness = fixed;
  }
  return !c.n && file_data(b, dir, "fixed/observer.lang", 1048576, &fixed) &&
         same_data(fixed.body, b->reader.body) &&
         m1_discover(source_of(p->source), "counter.rs", "bounded", &p->site) == M1_OK &&
         file_data(b, dir, "claim.tsv", 512, &table) && pair_readings(p, table);
}

static int preflight(Bundle *b, Pass *p, const char *dir) {
  char sub[64], text[512];
  FileData source;
  Invocation failed;
  int n = snprintf(sub, sizeof sub, "%s/baseline", dir);
  if (n < 0 || (size_t)n >= sizeof sub ||
      !file_data(b, sub, "counter.rs", M1_SOURCE_CAP, &source) ||
      !same_data(source.body, p->source.body) ||
      !command_data(b, sub, "rust", bytes_of(""), 1, &failed) || !proof_status(&failed, 0) ||
      !file_data(b, sub, "preflight.txt", sizeof text, &p->preflight)) return 0;
  n = snprintf(text, sizeof text, "profile %s\nsource %s\ncommand %s\nPATH_END lawBounded\n",
               b->profile.key.tag, source.key.tag, failed.record.key.tag);
  return n > 0 && (size_t)n < sizeof text && matches(p->preflight, text);
}

static int same_frame_args(FileData record, FileData args, Role role) {
  Cursor cmd = cursor_of(record), in = cursor_of(args);
  View s;
  unsigned i;
  for (i = 0; i < 6; ++i) if (!line(&cmd, &s)) return 0;
  if (!skip(&cmd, "\"") || !skip(&cmd, role_spec(role)->name) || !skip(&cmd, "\"\n")) return 0;
  while (in.n) {
    if (!line(&in, &s) || !skip(&cmd, "\"") || !consume(&cmd, s) || !skip(&cmd, "\"\n"))
      return 0;
  }
  return !cmd.n;
}

static int batch(Bundle *b, const char *dir, const char *stem, Role role,
                 int wasm, Call *calls, unsigned count) {
  const RoleImage *m = b->rec->build.images+role;
  char name[64];
  FileData args, out;
  Cursor inputs, replies;
  unsigned i, j, fields = role_spec(role)->fields;
  int n = snprintf(name, sizeof name, "%s.inputs", stem);
  if (n < 0 || (size_t)n >= sizeof name || !file_data(b, dir, name, 4096, &args)) return 0;
  if (wasm) {
    Invocation run;
    if (!command_data(b, dir, stem, (View){m->bytes, m->size}, 0, &run) || run.error.body.n ||
        !same_frame_args(run.record, args, role))
      return 0;
    out = run.output;
  } else {
    n = snprintf(name, sizeof name, "%s.stdout", stem);
    if (n < 0 || (size_t)n >= sizeof name || !file_data(b, dir, name, 128, &out)) return 0;
  }
  inputs = cursor_of(args);
  replies = cursor_of(out);
  for (i = 0; i < count; ++i) {
    if (!vector(&inputs, fields, calls[i].words) ||
        !decimal(&replies, &calls[i].answer) || calls[i].answer >= ROLE_CODES ||
        !skip(&replies, "\n")) return 0;
    /* Only a complete, labeled record belongs in a full search.
       Standalone role proofs handle the entire word space. */
    for (j = 0; j < fields; ++j) if (calls[i].words[j] >= ROLE_CODES) return 0;
  }
  return !inputs.n && !replies.n;
}

static int summaries(Bundle *b, Pass *p, const char *dir) {
  Invocation submitted;
  char scope[1024];
  const RoleBuild *m = &b->rec->build;
  int n = snprintf(scope, sizeof scope,
    "repair-search-v1\nprofile %s\nguest %s\nshared %s\nguards %s\nsource %s\n"
    "checks %s\nreader %s\nscope external, three fixed inputs only\n"
    "preflight PATH_END lawBounded\nbaseline-count 1\nrows 6\nstop 6 grammar exhausted\n",
    b->profile.key.tag, m->guest.tag, m->library.tag, m->guards.tag, p->source.key.tag,
    p->specification.key.tag, b->reader.key.tag);
  return n > 0 && (size_t)n < sizeof scope &&
         file_data(b, dir, "scope.txt", sizeof scope, &p->scope) && matches(p->scope, scope) &&
         command_data(b, dir, "plan", p->source.body, 0, &submitted) &&
         file_data(b, dir, "plan.jsonl", 24576, &p->plan) &&
         same_data(submitted.output.body, p->plan.body) &&
         file_data(b, dir, "selected.json", 4096, &p->selection) &&
         file_data(b, dir, "selected.diff", 32768, &p->diff) &&
         file_data(b, dir, "results.tsv", 32768, &p->results) &&
         file_data(b, dir, "trace.tsv", 16384, &p->rows);
}

static int selected_copy(Bundle *b, Pass *p, const char *dir) {
  Invocation apply, diff;
  FileData copy;
  char selected[64];
  int n = snprintf(selected, sizeof selected, "%s/selected", dir);
  return n > 0 && (size_t)n < sizeof selected &&
         command_data(b, selected, "apply", p->source.body, 0, &apply) &&
         file_data(b, selected, "counter.rs", M1_SOURCE_CAP, &copy) &&
         same_data(copy.body, apply.output.body) &&
         same_data(copy.body, p->patch.applied.body) &&
         command_data(b, selected, "diff", bytes_of(""), 1, &diff) &&
         same_data(diff.output.body, p->diff.body);
}

static int row_summary(const Attempt *a, unsigned i, Cursor *plan, Cursor *results, Cursor *rows) {
  char text[768];
  const char *token = a->edit.to;
  char flag = a->pending ? 'N' : 'Y';
  int n = snprintf(text, sizeof text, "%u\t%s\t%s\t%s\t%s\t%c\t%s\t%c%s\t%s\n",
    i, a->edit.site.op, token, a->request.key.tag, a->applied.key.tag, flag,
    a->pending ? "lawBounded" : "none-in-scope", flag, a->evidence.key.tag, a->receipt.key.tag);
  return n > 0 && (size_t)n < sizeof text && skip(rows, text) &&
         consume(plan, a->request.body) && skip(plan, "\n") &&
         skip(results, token) && skip(results, a->pending ? "\tN\n" : "\tY\n") &&
         consume(results, a->readings.body);
}

/* Check the single hunk against the actual changed line with its three
   lines of context. Neither an offset nor an answer is built in. */
static int patch_ok(const Pass *p) {
  Cursor old = cursor_of(p->source), fresh = cursor_of(p->patch.applied);
  Cursor patch = cursor_of(p->diff);
  View a[128], z[128];
  unsigned n = 0, changed = 0, i, pos = 0;
  char hunk[64];
  int len;
  if (!skip(&patch, "--- a/counter.rs\n+++ b/counter.rs\n")) return 0;
  while (old.n) {
    if (n == 128 || !line(&old, a+n) || !line(&fresh, z+n)) return 0;
    if (!same_data(a[n], z[n])) {
      ++changed;
      pos = n;
    }
    ++n;
  }
  if (fresh.n || changed != 1 || pos < 3 || pos+3 >= n) return 0;
  len = snprintf(hunk, sizeof hunk, "@@ -%u,7 +%u,7 @@\n", pos-2, pos-2);
  if (len < 0 || (size_t)len >= sizeof hunk || !skip(&patch, hunk)) return 0;
  for (i = pos-3; i <= pos+3; ++i) {
    if (!skip(&patch, pos == i ? "-" : " ") || !consume(&patch, a[i]) || !skip(&patch, "\n"))
      return 0;
    if (pos == i && (!skip(&patch, "+") || !consume(&patch, z[i]) || !skip(&patch, "\n")))
      return 0;
  }
  return !patch.n;
}

static int pass(Bundle *b, const char *dir, unsigned id) {
  Pass *p = b->pass+id;
  Cursor rows, plan, results, selected;
  unsigned i, unchanged = 0;
  char sub[64];
  int n;
  if (!pinned(b, p, dir) || !preflight(b, p, dir) || !summaries(b, p, dir) ||
      !batch(b, dir, "search", ROLE_SEARCH, !id, p->search, 7) ||
      !batch(b, dir, "authorization", ROLE_APPLY, !id, p->auth, 6) ||
      !batch(b, dir, "selection", ROLE_REPLAY, !id, &p->select, 1) ||
      p->select.answer >= ALTERNATIVES) return 0;
  p->winner = (unsigned)p->select.answer;
  plan = cursor_of(p->plan);
  results = cursor_of(p->results);
  rows = cursor_of(p->rows);
  if (!skip(&rows, "index\tfrom\tto\toperation\tcandidate\tclaim\tpending\tevent\treceipt\n"))
    return 0;
  for (i = 0; i < ALTERNATIVES; ++i) {
    Attempt *a = p->row+i;
    n = snprintf(sub, sizeof sub, "%s/row-%u", dir, i);
    if (n < 0 || (size_t)n >= sizeof sub || !read_attempt(b, p, sub, i, 0, a) ||
        !row_summary(a, i, &plan, &results, &rows) ||
        !batch(b, sub, "validation", ROLE_APPLY, !id, p->check+i, 1)) return 0;
    if (same_data(a->applied.body, p->source.body)) ++unchanged;
  }
  selected = cursor_of(p->selection);
  n = snprintf(sub, sizeof sub, "%s/patched", dir);
  return n > 0 && (size_t)n < sizeof sub && unchanged == 1 && !rows.n && !results.n && !plan.n &&
         consume(&selected, p->row[p->winner].request.body) && skip(&selected, "\n") && !selected.n &&
         read_attempt(b, p, sub, p->winner, 1, &p->patch) && !p->patch.pending &&
         same_data(p->patch.applied.body, p->row[p->winner].applied.body) &&
         same_data(p->patch.readings.body, p->row[p->winner].readings.body) &&
         patch_ok(p) && selected_copy(b, p, dir);
}

static int compare_passes(Bundle *b) {
  const Pass *p = b->pass, *q = p+1;
  FileData report;
  char text[1024];
  unsigned i;
  int n;
  if (!same_data(p->plan.body, q->plan.body) || !same_data(p->results.body, q->results.body) ||
      !same_data(p->scope.body, q->scope.body) || !same_data(p->selection.body, q->selection.body) ||
      !same_data(p->diff.body, q->diff.body) || !same_data(p->patch.applied.body, q->patch.applied.body))
    return 0;
  for (i = 0; i < ALTERNATIVES; ++i)
    if (!same_data(p->row[i].request.body, q->row[i].request.body) ||
        !same_data(p->row[i].applied.body, q->row[i].applied.body) ||
        !same_data(p->row[i].readings.body, q->row[i].readings.body)) return 0;
  n = snprintf(text, sizeof text,
    "profile %s\nfirst Wasm\nreplay Errand\nrows 6\nedits %s\nresults %s\nselected %s\n"
    "diff %s\nstop grammar exhausted\nmatched all operations, bindings, candidate hashes, "
    "observations, verdicts, selection and applied diffs\nscope external, three fixed inputs only\n",
    b->profile.key.tag, p->plan.key.tag, p->results.key.tag, p->patch.applied.key.tag, p->diff.key.tag);
  return n > 0 && (size_t)n < sizeof text && file_data(b, "", "comparison.txt", sizeof text, &report) &&
         matches(report, text) && batch(b, "", "combined", ROLE_REPLAY, 1, &b->combined, 1) &&
         batch(b, "", "review", ROLE_REPLAY, 0, &b->review, 1);
}

int search_run(Recorder *r, const char *root_dir) {
  Bundle *b = calloc(1, sizeof *b);
  int ok;
  if (!b) return 0;
  b->root = root_dir;
  b->rec = r;
  ok = common(b) && pass(b, "first", 0) && pass(b, "replay", 1) && compare_passes(b);
  if (ok) {
    View laws[] = {{r->b.t->claim.field[LAWS].b,PIN_SIZE}, b->pass[0].specification.body,
                   b->pass[0].harness.body, b->reader.body, b->assumptions.body};
    ok = identity_of(r, LAWS, "frozen search", laws, 5) && run_constraints(b);
  }
  free(b);
  return ok;
}
