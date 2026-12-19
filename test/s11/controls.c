/* Synthetic sources serve only as controls. Never emit a Git history. */
#include "m3/internal.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void expect(int value, const char *label) {
  if (!value) {
    ++failures;
    fprintf(stderr, "refused control: %s\n", label);
  }
}

static M1Bytes bytes(const char *s) {
  M1Bytes b = {(const unsigned char *)s, strlen(s)};
  return b;
}

static M3Grammar grammar;
static M3Edit edit;
static const char *const unseen =
  "pub fn bounded(n:u32, cap:u32)->u32 { if n <= cap { n } else { cap } }\n";

static M3Status teach(size_t i, const char *old, const char *new_text) {
  char patch[1024];
  int n = snprintf(patch, sizeof patch, "diff --git a/past.rs b/past.rs\n"
    "index 4444444444444444444444444444444444444444..5555555555555555555555555555555555555555 100644\n"
    "--- a/past.rs\n+++ b/past.rs\n@@ -1 +1 @@\n-%s+%s", old, new_text);
  M3File *f;
  if (n < 0 || (size_t)n >= sizeof patch || i >= M3_FILES) return M3_BUDGET;
  f = &grammar.history.file[i];
  memcpy(f->path.text, "past.rs", sizeof "past.rs");
  grammar.history.count = i + 1;
  f->commit.hex[0] = i == 1 ? 'b' : 'a';
  if (!m1_hash(bytes(old), &f->before) || !m1_hash(bytes(new_text), &f->after))
    return M3_TOOL;
  return m3_file(&grammar, i, bytes(old), bytes(new_text), bytes(patch));
}

static void history(void) {
  expect(teach(0, "fn bound(a:u64,b:u64)->bool{a<=b}\n",
                  "fn bound(a:u64,b:u64)->bool{a<b}\n") == M3_OK, "comparison");
  expect(teach(1, "fn other(total:u32,max:u32)->bool{total <= max}\n",
                  "fn other(total:u32,max:u32)->bool{total < max}\n") == M3_OK,
         "alpha rename");
  expect(teach(2, "fn flag(a:bool)->bool{a && a}\n",
                  "fn flag(a:bool)->bool{a || a}\n") == M3_OK, "predicate");
  expect(teach(3, "fn send(x:u32)->u32{push(x, 4)}\n",
                  "fn send(x:u32)->u32{push(4, x)}\n") == M3_OK, "arguments");
  expect(teach(4, "fn lit()->bool{9==9}\n",
                  "fn lit()->bool{9!=9}\n") == M3_OK, "repeated value");
  expect(teach(5, "fn bad(x:u32)->u32{push(x, 4)}\n",
                  "fn bad(x:u32)->u32{push(y, x)}\n") == M3_OK, "new variable skipped");
  expect(teach(6, "fn dup(x:u32,y:u32)->u32{send(x,y)}\n",
                  "fn dup(x:u32,y:u32)->u32{send(y,y)}\n") == M3_OK, "copy second");
  expect(teach(7, "fn more(x:u32,y:u32)->bool{x<=y}\n",
                  "fn more(x:u32,y:u32)->bool{x<y}\n") == M3_OK, "same revision");
  expect(m3_group(&grammar) == M3_OK && grammar.nexamples == 7 &&
         grammar.nrules == 5 && grammar.rules[0].votes == 2 &&
         grammar.rules[0].count == 3 && grammar.rules[4].cost == 2,
         "distinct commit support, then cost");
  expect(grammar.nshapes == 8 &&
         !strcmp(grammar.shapes[0].before, "binary_expression") &&
         !strcmp(grammar.shapes[0].after, "-"), "shape uses the new nonwhite span");
}

static M3Status try_at(const char *s, const char *path, const char *name) {
  StoreHash hash;
  if (!m1_hash(bytes(s), &hash)) return M3_TOOL;
  return m3_propose(&grammar, bytes(s), path, name, &hash, &edit);
}
static void applied(const char *src, const char *name, const char *expected) {
  expect(try_at(src, "fresh.rs", name) == M3_OK &&
         edit.len == strlen(expected) && !memcmp(edit.output, expected, edit.len) &&
         !edit.operation[0], name);
}

static void check_transfer(void) {
  StoreHash stale;
  const char *expected =
    "pub fn bounded(n:u32, cap:u32)->u32 { if n < cap { n } else { cap } }\n";
  expect(try_at(unseen, "counter.rs", "bounded") == M3_OK &&
         edit.len == strlen(expected) && !memcmp(edit.output, expected, edit.len) &&
         edit.operation[0] && edit.count == 1, "M1 dispatch and readback");
  expect(m1_hash(bytes(expected), &stale) &&
         m3_propose(&grammar, bytes(unseen), "counter.rs", "bounded", &stale, &edit)
         == M3_STALE, "stale source");
  expect(try_at("fn b(a:u32,x:bool)->bool{a<=x}", "t.rs", "b") == M3_TYPE, "type");
  expect(try_at("fn b(a:u32)->bool{a<=x}", "t.rs", "b") == M3_SCOPE, "scope");
  expect(try_at("fn b(a:u32)->bool{a<=a}", "t.rs", "b") == M3_BINDING, "distinct");
  expect(try_at("fn b(a:bool,x:bool)->bool{a&&x}", "t.rs", "b") == M3_BINDING,
         "repetition");
  expect(try_at("fn b()->bool{1==2}", "t.rs", "b") == M3_BINDING, "unequal values");
  expect(try_at("fn b(a:u32)->u32{missing(a,1)}", "t.rs", "b") == M3_SCOPE,
         "unknown callee");
  expect(try_at("fn b(a:u32)->u32{b(a,1)}", "t.rs", "b") == M3_TYPE, "arity");
  expect(try_at("fn b(a:u32)->bool{let x=2;a<=x}", "t.rs", "b") == M3_SCOPE,
         "shadowing block");
  expect(try_at("fn b(a:u32)->bool{a<=1}", "../t.rs", "b") == M3_SCOPE,
         "outside path");
  expect(try_at("fn b(a:u32)->bool{a<=4294967296}", "t.rs", "b") == M3_TYPE,
         "overflow");
  expect(try_at("fn b()->bool{2147483648==2147483648}", "t.rs", "b") == M3_TYPE,
         "bare decimal defaults to i32");
  expect(try_at("fn b(a:u32)->bool{a>=1}", "t.rs", "b") == M3_NO_MATCH,
         "uncovered operator");
  applied("fn ok(q:bool)->bool{q && q}", "ok", "fn ok(q:bool)->bool{q || q}");
  applied("fn twice()->bool{12 == 12}", "twice", "fn twice()->bool{12 != 12}");
  applied("fn edge()->bool{2147483647==2147483647}", "edge",
          "fn edge()->bool{2147483647!=2147483647}");
  applied("fn f(a:u32,b:u32)->u32{a} fn run(x:u32)->u32{f(x, 77)}", "run",
          "fn f(a:u32,b:u32)->u32{a} fn run(x:u32)->u32{f(77, x)}");
  applied("fn pick(a:u32,b:u32)->u32{pick(b,a)}", "pick",
          "fn pick(a:u32,b:u32)->u32{pick(a,a)}");
}

static void alignment_refusals(void) {
  memset(&grammar, 0, sizeof grammar);
  expect(teach(0, "fn f(a:u32,b:bool)->bool{a<=b}\n",
                  "fn f(a:u32,b:bool)->bool{a<b}\n") == M3_OK &&
         !grammar.nexamples, "contradictory historical signature");
  expect(teach(1, "fn f(a:u32)->bool{a<=gone}\n",
                  "fn f(a:u32)->bool{a<gone}\n") == M3_OK &&
         !grammar.nexamples, "unresolved historical variable");
  expect(teach(2, "mod a {fn f(x:u32,y:u32)->bool{x<=y}}\n",
                  "mod b {fn f(x:u32,y:u32)->bool{x<y}}\n") == M3_OK &&
         !grammar.nexamples, "different declaration owner");
  expect(teach(3, "fn f(a:u32,b:u32){if a<=b{} if a<=b{}}\n",
                  "fn f(a:u32,b:u32){if a<b{} if a<=b{}}\n") == M3_OK &&
         !grammar.nexamples, "ambiguous peer");
  expect(teach(4, "fn f(a:u32){let b=true; if a<=b{}}\n",
                  "fn f(a:u32){let b=true; if a<b{}}\n") == M3_OK &&
         !grammar.nexamples, "incompatible local");
  expect(teach(5, "fn f(a:u32,b:u32){let (a,x)=(true,0);if a<=b{}}\n",
                  "fn f(a:u32,b:u32){let (a,x)=(true,0);if a<b{}}\n") == M3_OK &&
         !grammar.nexamples, "unsupported local shadows a parameter");
  memset(&grammar, 0, sizeof grammar);
  expect(teach(6, "fn f(a:u32,b:u32){if let Some(a)=p {if a<=b{}}}\n",
                  "fn f(a:u32,b:u32){if let Some(a)=p {if a<b{}}}\n") == M3_OK &&
         !grammar.nexamples, "conditional binding hides a parameter");
  memset(&grammar, 0, sizeof grammar);
  expect(teach(7, "fn f(a:u32,b:u64)->bool{a<=b}\n",
                  "fn f(a:u32,b:u64)->bool{a<b}\n") == M3_OK &&
         !grammar.nexamples, "conflicting unsigned types");
}

static void frequencies(void) {
  unsigned char buffer[256];
  M3Buffer report = {buffer, 0, sizeof buffer};
  size_t i;
  memset(&grammar, 0, sizeof grammar);
  grammar.history.count = 3;
  grammar.history.file[0].commit.hex[0] = 'a';
  grammar.history.file[1].commit.hex[0] = 'a';
  grammar.history.file[2].commit.hex[0] = 'b';
  /* Four events in one commit and one in the other. A raw count
     would pick replace. A commit-weighted forecast picks delete. */
  grammar.nshapes = 5;
  for (i = 0; i < grammar.nshapes; ++i) {
    M3Shape *e = &grammar.shapes[i];
    e->file = i < 3 ? 0 : i - 2;
    e->change = i < 3 ? M3_REPLACE : M3_DELETE;
    memcpy(e->before, "identifier", sizeof "identifier");
    if (i < 3) memcpy(e->after, "identifier", sizeof "identifier");
    else memcpy(e->after, "-", 2);
  }
  expect(m3_prediction(&grammar, "identifier", &report) &&
         !strcmp((char *)buffer, "frequency identifier delete - 5/8 2\n"), "commit votes");
  report.len = 0;
  expect(m3_prediction(&grammar, "block", &report) &&
         !strcmp((char *)buffer, "frequency block abstain\n"), "no support");
  grammar.shapes[3].change = M3_REPLACE;
  memcpy(grammar.shapes[3].after, "identifier", sizeof "identifier");
  report.len = 0;
  expect(m3_prediction(&grammar, "identifier", &report) &&
         !strcmp((char *)buffer, "frequency identifier delete - 4/8 2\n"), "exact tie");
}

int packet_controls(void);

int main(void) {
  history();
  check_transfer();
  alignment_refusals();
  frequencies();
  if (!packet_controls() || failures) return 1;
  puts("ok: align, group, baseline, transfer, refusals and readback");
  return 0;
}
