/* Independent source tests. The comment moves both valid uses above byte 255.
   The only expected surgery is computed from strings in this test. */
#include "m1/rust.h"
#include <stdio.h>
#include <string.h>

#define BEFORE "pub fn distract(a:u32,b:u32)->bool { a != b }\n" \
  "// fn check(bad:u8){ if x == y } This is not a declaration.\n" \
  "// long padding 0000000000000000000000000000000000000000\n" \
  "// long padding 1111111111111111111111111111111111111111\n" \
  "// long padding 2222222222222222222222222222222222222222\n" \
  "pub fn check(first:u32, ceiling:u32) -> u32 {\n  if first "
#define AFTER " ceiling { step(first) } else { ceiling }\n}\n" \
  "fn ignored() -> bool { 3 < 4 }\n"

static const char input[] = BEFORE "!=" AFTER;
static const char *const tokens[] = {"<", "<=", ">", ">=", "==", "!="};
static const char *const wanted[] = {
  BEFORE "<" AFTER, BEFORE "<=" AFTER, BEFORE ">" AFTER, BEFORE ">=" AFTER,
  BEFORE "==" AFTER, BEFORE "!=" AFTER
};

static M1Bytes view(const char *s) {
  M1Bytes b;
  b.data = (const unsigned char *)s;
  b.len = strlen(s);
  return b;
}

static int fail(int line) {
  fprintf(stderr, "M1 source control at line %d failed\n", line);
  return 0;
}

#define REQUIRE(x) do { if (!(x)) return fail(__LINE__); } while (0)

static int relocation(void) {
  M1Site site, dest;
  M1Edit edits[2];
  unsigned char out[sizeof input + 4];
  size_t i, len, unchanged = 0;
  const M1Bytes src = view(input);
  REQUIRE(m1_discover(src, "counter.rs", "check", &site) == M1_OK);
  REQUIRE(site.token.start == sizeof BEFORE - 1 && site.token.end == sizeof BEFORE + 1);
  REQUIRE(site.expression.start == site.token.start - 6 && site.expression.end == site.token.end + 8);
  REQUIRE(site.decl.start > 255 && site.decl.end < src.len);
  REQUIRE(site.left.param.start < site.left.use.start && site.right.param.start < site.right.use.start);
  REQUIRE(!strcmp(site.left.name, "first") && !strcmp(site.right.name, "ceiling"));
  REQUIRE(!strcmp(site.op, "!="));
  for (i = 0; i < 6; ++i) {
    M1Bytes result;
    REQUIRE(m1_bind(&site, tokens[i], &edits[0]) == M1_OK);
    REQUIRE(m1_apply(src, edits, 1, out, sizeof out, &len) == M1_OK);
    REQUIRE(len == strlen(wanted[i]) && !memcmp(out, wanted[i], len));
    result.data = out;
    result.len = len;
    REQUIRE(m1_readback(src, &edits[0], result, &dest) == M1_OK);
    REQUIRE(!strcmp(dest.op, tokens[i]) && !strcmp(dest.blocks.tag, site.blocks.tag));
    if (len == src.len && !memcmp(out, input, len)) ++unchanged;
    out[0] ^= 1u;
    REQUIRE(m1_readback(src, &edits[0], result, &dest) != M1_OK);
    REQUIRE(m1_readback(src, &edits[0], view(wanted[(i + 1) % 6]), &dest) != M1_OK);
    REQUIRE(m1_apply(src, edits, 1, out, 7, &len) == M1_BUDGET && !len);
  }
  REQUIRE(unchanged == 1);
  REQUIRE(m1_bind(&site, "<<", &edits[0]) != M1_OK);
  REQUIRE(m1_bind(&site, "==", &edits[0]) == M1_OK);
  edits[1] = edits[0];
  REQUIRE(m1_apply(src, edits, 2, out, sizeof out, &len) == M1_OVERLAP && !len);
  REQUIRE(m1_apply(src, edits, 0, out, sizeof out, &len) != M1_OK && !len);
  REQUIRE(m1_apply(view(wanted[4]), edits, 1, out, sizeof out, &len) == M1_STALE && !len);
  return 1;
}

static int tamper(void) {
  M1Site site;
  M1Edit original, e;
  unsigned char out[sizeof input + 4];
  size_t len = 1;
  const M1Bytes src = view(input);
  REQUIRE(m1_discover(src, "counter.rs", "check", &site) == M1_OK);
  REQUIRE(m1_bind(&site, ">", &original) == M1_OK);
#define REJECT(change) do { e = original; change; \
  REQUIRE(m1_apply(src, &e, 1, out, sizeof out, &len) != M1_OK && !len); } while (0)
  REJECT(e.site.file[0] = 'x');
  REJECT(e.site.function[0] = 'x');
  REJECT(e.site.kind[0] = 'x');
  REJECT(e.site.left.name[0] = 'x');
  REJECT(e.site.right.ty[0] = 'x');
  REJECT(e.site.left.param.start++);
  REJECT(e.site.right.use.end--);
  REJECT(e.site.token.end = SIZE_MAX);
  REJECT(e.site.expression.start++);
  REJECT(e.site.decl.end--);
  REJECT(e.site.source.tag[9] ^= 1);
  REJECT(e.site.subtree.tag[10] ^= 1);
  REJECT(e.site.blocks.tag[20] ^= 1);
  REJECT(e.rule[0] = 'x');
  REJECT(e.to[0] = '<');
  REJECT(e.to[0] = '+');
#undef REJECT
  return 1;
}

static int invalid(void) {
  static const char *const rejected[] = {
    "fn other(a:u32,b:u32)->u32 { if a < b { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { if b < a { a } else { b } }",
    "fn check(a:bool,b:u32)->u32 { if a < b { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { if a < c { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { if a < b && a > b { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { let a=0; if a < b { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { if a < b { a } else { b } } fn check() {}",
    "fn check(a:u32,b:u32)->u32 { if a + b { a } else { b } }",
    "fn check(a:u32,b:u32)->u32 { if a < b { a } else { b }",
    "fn check(a:u32,b:u32)->u32 { if a < b { a } else { b } } \n#error",
    "fn check(a:u32,a:u32)->u32 { if a < a { a } else { a } }",
    "fn check(a:u32,b:u32)->u32 { if a < b { if a > b {a}else{b} } else { b } }"
  };
  M1Site site;
  M1Bytes src = view(input);
  size_t i;
  for (i = 0; i < sizeof rejected / sizeof rejected[0]; ++i)
    REQUIRE(m1_discover(view(rejected[i]), "counter.rs", "check", &site) != M1_OK);
  REQUIRE(m1_discover(src, "counter.lang", "check", &site) == M1_SCOPE);
  REQUIRE(m1_discover(src, "theory/prove.lang", "check", &site) == M1_SCOPE);
  REQUIRE(m1_discover(src, "../counter.rs", "check", &site) == M1_SCOPE);
  REQUIRE(m1_discover(src, "counter.rs", "distract", &site) != M1_OK);
  REQUIRE(m1_discover(src, "counter.rs", "not_here", &site) == M1_SCOPE);
  src.len = SIZE_MAX;
  REQUIRE(m1_discover(src, "counter.rs", "check", &site) == M1_BUDGET);
  return 1;
}

int main(void) {
  if (!relocation() || !tamper() || !invalid()) return 1;
  return puts("M1 relocation, binding, readback and refusal controls passed") < 0 ? 2 : 0;
}
