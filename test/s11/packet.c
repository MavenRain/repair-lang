/* Synthetic wire controls, including artificial object identifiers.
   No filesystem, Git checkout, previous answers or evaluator. */
#include "m3/internal.h"
#include <stdio.h>
#include <string.h>

#define PARENT "1111111111111111111111111111111111111111"
#define COMMIT "2222222222222222222222222222222222222222"
#define TIP "3333333333333333333333333333333333333333"

static unsigned char record[8192], data[M3_OUTPUT], wire[2*M3_PACKET];
static M3Buffer out = {data, 0, sizeof data};
static M3Buffer training = {record, 0, sizeof record};
static M3Buffer input = {wire, 0, sizeof wire};
static const char before[] =
  "fn a(x:u64,y:u64)->bool{x<=y}\n"
  "fn b(x:u32,y:u32)->bool{x<=y}\n"
  "fn c(x:bool)->bool{x&&x}\n"
  "fn d(x:u32)->u32{call(x, 6)}\n"
  "fn e(x:u32)->bool{x==5}\n"
  "fn f()->bool{5==5}\n";
static const char after[] =
  "fn a(x:u64,y:u64)->bool{x<y}\n"
  "fn b(x:u32,y:u32)->bool{x>=y}\n"
  "fn c(x:bool)->bool{x||x}\n"
  "fn d(x:u32)->u32{call(6, x)}\n"
  "fn e(x:u32)->bool{x!=5}\n"
  "fn f()->bool{5!=5}\n";
static const char patch[] =
  "diff --git a/past.rs b/past.rs\n"
  "index 4444444444444444444444444444444444444444..5555555555555555555555555555555555555555 100644\n"
  "--- a/past.rs\n"
  "+++ b/past.rs\n"
  "@@ -1,6 +1,6 @@\n"
  "-fn a(x:u64,y:u64)->bool{x<=y}\n"
  "-fn b(x:u32,y:u32)->bool{x<=y}\n"
  "-fn c(x:bool)->bool{x&&x}\n"
  "-fn d(x:u32)->u32{call(x, 6)}\n"
  "-fn e(x:u32)->bool{x==5}\n"
  "-fn f()->bool{5==5}\n"
  "+fn a(x:u64,y:u64)->bool{x<y}\n"
  "+fn b(x:u32,y:u32)->bool{x>=y}\n"
  "+fn c(x:bool)->bool{x||x}\n"
  "+fn d(x:u32)->u32{call(6, x)}\n"
  "+fn e(x:u32)->bool{x!=5}\n"
  "+fn f()->bool{5!=5}\n";

static M1Bytes text(const char *s) {
  M1Bytes b = {(const unsigned char *)s, strlen(s)};
  return b;
}

static M1Bytes contents(const M3Buffer *b) {
  M1Bytes v = {b->data, b->len};
  return v;
}

static int frame(M3Buffer *b, M1Bytes v) {
  if (!m3_write(b, "%zu:", v.len) || v.len > b->cap - b->len) return 0;
  memcpy(b->data + b->len, v.data, v.len);
  b->len += v.len;
  return 1;
}

static int status(const char *command, M1Bytes in, M3Status expected) {
  M3Status got = m3_dispatch(command, in, &out);
  if (got == expected && (expected == M3_OK || !out.len)) return 1;
  fprintf(stderr, "packet %s expected %s got %s\n", command, m3_status(expected),
          m3_status(got));
  return 0;
}

static int build(void) {
  StoreHash a, b;
  M3History h;
  char manifest[1024];
  const char *mode = "100644 blob\n";
  int n;
  if (!m1_hash(text(before), &a) || !m1_hash(text(after), &b)) return 0;
  n = snprintf(manifest, sizeof manifest,
               "repair-history-1 9 " TIP " 8\n7 " PARENT " " COMMIT " past.rs %s %s\n",
               a.tag, b.tag);
  if (n < 0 || (size_t)n >= sizeof manifest ||
      !status("requests", text(manifest), M3_OK) ||
      !m3_equal(contents(&out), text(TIP "\n" PARENT " " COMMIT " past.rs\n")) ||
      !frame(&training, text(manifest)) || !frame(&training, text(TIP " 8\n")) ||
      !frame(&training, text(COMMIT " " PARENT " 7\n")) ||
      !frame(&training, text(mode)) || !frame(&training, text(mode)) ||
      !frame(&training, text(before)) || !frame(&training, text(after)) ||
      !frame(&training, text(patch))) return 0;
  manifest[17] = '8';
  if (m3_manifest(text(manifest), &h) != M3_INVALID) return 0;
  manifest[17] = '9';
  if (m3_manifest(text(manifest), &h) != M3_OK) return 0;
  if (m3_manifest(text("repair-history-1 9 " TIP " 8\n"), &h) != M3_INVALID)
    return 0;
  if (!m3_write(&input, "%s%s", manifest, strchr(manifest, '\n') + 1) ||
      m3_manifest(contents(&input), &h) != M3_INVALID) return 0;
  record[training.len-3] ^= 1;
  if (!status("mine", contents(&training), M3_INVALID)) return 0;
  record[training.len-3] ^= 1;
  {
    size_t length = training.len;
    unsigned char *p = (unsigned char *)strstr((const char *)record, "past.rs");
    if (!p) return 0;
    {
      unsigned char *name = p;
      unsigned i;
      for (i = 0; i < 4; ++i) {
        name = (unsigned char *)strstr((const char *)name + 1, "past.rs");
        if (!name) return 0;
        *name = 'x';
        if (!status("mine", contents(&training), M3_INVALID)) return 0;
        *name = 'p';
      }
      name = (unsigned char *)strstr((const char *)p, " 100644\n---");
      if (!name) return 0;
      name[6] = '5';
      if (!status("mine", contents(&training), M3_INVALID)) return 0;
      name[6] = '4';
    }
    p[0] = '-';
    if (!status("mine", contents(&training), M3_INVALID)) return 0;
    p[0] = 'p';
    p = (unsigned char *)strstr((const char *)record, "fn a(x:u64");
    if (!p) return 0;
    p[3] = 'z';
    if (!status("mine", contents(&training), M3_STALE) ||
        !status("unknown", contents(&training), M3_INVALID)) return 0;
    p[3] = 'a';
    --training.len;
    if (!status("mine", contents(&training), M3_INVALID)) return 0;
    training.len = length;
    if (!frame(&training, text("unseen answer")) ||
        !status("mine", contents(&training), M3_INVALID)) return 0;
    training.len = length;
  }
  if (!status("mine", contents(&training), M3_OK) ||
      !strstr((const char *)out.data, "examples=6 rules=6") ||
      !status("shapes", contents(&training), M3_OK)) return 0;
  return 1;
}

static int transfer(const char *src, const char *path, const char *answer, int m1) {
  StoreHash hash, profile;
  size_t rules, source, plan, proof;
  input.len = 0;
  if (!status("grammar", contents(&training), M3_OK) ||
      !frame(&input, contents(&training)) || !frame(&input, contents(&out)) ||
      !m1_hash(text(src), &hash) || !m1_hash(text("control"), &profile)) return 0;
  rules = input.len-2;
  if (!frame(&input, text(path)) || !frame(&input, text("fresh")) ||
      !frame(&input, text(hash.tag)) || !frame(&input, text(profile.tag)) ||
      !frame(&input, text(src))) return 0;
  source = input.len-1;
  wire[rules] ^= 1;
  if (!status("plan", contents(&input), M3_STALE)) return 0;
  wire[rules] ^= 1;
  wire[source] ^= 1;
  if (!status("plan", contents(&input), M3_STALE)) return 0;
  wire[source] ^= 1;
  if (!answer) return status("plan", contents(&input), M3_OVERLAP);
  if (!status("plan", contents(&input), M3_OK) ||
      !strstr((const char *)out.data, "obligation open\n") ||
      !frame(&input, contents(&out))) return 0;
  plan = input.len-3;
  wire[plan] ^= 1;
  if (!status("selected", contents(&input), M3_STALE)) return 0;
  wire[plan] ^= 1;
  if (!status("selected", contents(&input), M3_OK) || !frame(&input, contents(&out))) return 0;
  proof = input.len-2;
  wire[proof] ^= 1;
  if (!status("apply", contents(&input), M3_STALE)) return 0;
  wire[proof] ^= 1;
  if (!status("apply", contents(&input), M3_OK) ||
      !m3_equal(contents(&out), text(answer)) ||
      !status("operation", contents(&input), m1 ? M3_OK : M3_UNSUPPORTED) ||
      (m1 && !strstr((const char *)out.data, "\"to\":\"<\""))) return 0;
  if (!frame(&input, text("trailing"))) return 0;
  return status("apply", contents(&input), M3_STALE);
}

int packet_controls(void) {
  const char *s = "pub fn fresh(y:u32,z:u32)->u32{if y<=z{y}else{z}}";
  if (!build() || !transfer(before, "fresh.rs", NULL, 0) ||
      !transfer(s, "past.rs", NULL, 0) ||
      !transfer(s, "counter.rs", "pub fn fresh(y:u32,z:u32)->u32{if y<z{y}else{z}}", 1) ||
      !transfer("fn fresh(a:bool)->bool{a&&a}", "x.rs",
                "fn fresh(a:bool)->bool{a||a}", 0) ||
      !transfer("fn fresh(n:u32)->bool{n==37}", "x.rs",
                "fn fresh(n:u32)->bool{n!=37}", 0) ||
      !transfer("fn fresh()->bool{37==37}", "x.rs",
                "fn fresh()->bool{37!=37}", 0) ||
      !transfer("fn swap(a:u32,b:u32)->u32{b} fn fresh(p:u32)->u32{swap(p, 42)}", "x.rs",
                "fn swap(a:u32,b:u32)->u32{b} fn fresh(p:u32)->u32{swap(42, p)}", 0)) {
    fputs("packet control failed\n", stderr);
    return 0;
  }
  puts("ok: closed history, ranked rules, load, replay, overlap and stale inputs");
  return 1;
}
