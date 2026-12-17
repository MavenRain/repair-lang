/* Synthetic data only. These tags test the pure consumer, never a Rust run. */
#include "m1/policy.h"
#include <stdio.h>
#include <string.h>

#define SOURCE(op) "fn sample(a:u32,b:u32)->u32 { if a " op " b { a } else { b } }\n"
#define DIGEST "sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define EXPECT(test) do { if (!(test)) { \
  fprintf(stderr, "M1 policy control %d failed\n", __LINE__); return 1; } } while (0)

static M1Bytes bytes(const char *s) {
  M1Bytes b;
  b.data = (const unsigned char *)s;
  b.len = strlen(s);
  return b;
}

int main(void) {
  const char *votes[] = {"N" DIGEST, "N" DIGEST, "N" DIGEST,
                         "N" DIGEST, "Y" DIGEST, "N" DIGEST};
  const char *const expected[] = {"<", "<=", ">", ">=", "==", "!="};
  const char *const faults[] = {"U" DIGEST, "T" DIGEST, "S" DIGEST, "X" DIGEST, "B" DIGEST};
  static const M1Status codes[] = {M1_UNSUPPORTED, M1_TOOL, M1_STALE, M1_EXTRACTION, M1_BUDGET};
  M1Policy p;
  M1Readback r;
  M1Site site, parsed;
  M1Output rows;
  size_t i;
  EXPECT(m1_discover(bytes(SOURCE(">=")), "counter.rs", "sample", &site) == M1_OK);
  p.input = &site;
  p.profile = site.source;
  p.anchor = site.subtree;
  p.budget = 6;
  EXPECT(m1_policy(&p, NULL, votes, &rows) == M1_OK);
  for (i = 0; i < 6; ++i) EXPECT(!strcmp(rows.token[i], expected[i]));
  EXPECT(!strcmp(rows.selected, "=="));
  p.budget = 5;
  EXPECT(m1_policy(&p, NULL, NULL, &rows) == M1_BUDGET);
  p.budget = 6;
  for (i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
    votes[5] = faults[i];
    EXPECT(m1_policy(&p, NULL, votes, &rows) == codes[i]);
  }
  votes[5] = "Y" DIGEST;
  EXPECT(m1_policy(&p, NULL, votes, &rows) == M1_MISMATCH);
  votes[4] = votes[5] = "N" DIGEST;
  EXPECT(m1_policy(&p, NULL, votes, &rows) == M1_MISMATCH);
  votes[4] = "Ysha256:123";
  EXPECT(m1_policy(&p, NULL, votes, &rows) != M1_OK);
  EXPECT(m1_discover(bytes(SOURCE("==")), "counter.rs", "sample", &parsed) == M1_OK);
  r.parsed = &parsed;
  r.rule = "rust.u32.cmp.eq";
  r.law = site.source;
  r.harness = site.subtree;
  r.evidence = parsed.source;
  r.verdict = 'Y';
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_OK && !rows.pending);
  r.verdict = 'N';
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_OK && rows.pending);
  r.verdict = 'X';
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_OK && rows.pending);
  r.rule = "rust.u32.cmp.ne";
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_MISMATCH);
  r.rule = "rust.u32.cmp.eq";
  parsed.blocks = parsed.source;
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_MISMATCH);
  parsed.blocks = site.blocks;
  parsed.right.name[0] = 'x';
  EXPECT(m1_policy(&p, &r, NULL, &rows) == M1_MISMATCH);
  return puts("M1 checked grammar, readback, five failures and selection passed") < 0 ? 2 : 0;
}
