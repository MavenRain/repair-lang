#include "m4/spec.h"
#include <stdio.h>
#include <string.h>

#define SOURCE "pub fn bounded(n:u32,limit:u32)->u32 { if n <= limit { n + 1 } else { limit } }\n"
#define MODEL "model sha256:1111111111111111111111111111111111111111111111111111111111111111\n"
#define ASK "Question: bounded(0, 0) = ?\n"
#define HINT MODEL "0 bounded(0, 0) = 0\n"
#define FIX "Example: bounded(8, 8) = 8\n"
#define QUOTES "Proposed code:\n~~~rust\nExample: bounded(8, 8) = 9\n~~~\n> " FIX
#define INPUT FIX "Test: assert_eq!(bounded(4, 8), 5);\nPreserve: bounded(9, 8)\n" \
              "Invariant: bounded(8, 8) <= limit\nInvariant: bounded(4, 8) does not panic\n"
#define REQUIRE(expr) do { if (!(expr)) { \
  fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
  return 0; } } while (0)

typedef struct { char bytes[M4_OUTPUT]; } Output;
static Output report, original, program, scratch;

static M4Status call(const char *verb, Output *out, const char *const *parts, size_t count) {
  static char data[M4_WIRE];
  M2Buffer in = {data, 0, sizeof data};
  M2Buffer dst = {out->bytes, 0, sizeof out->bytes};
  size_t i;
  M1Bytes packet;
  out->bytes[0] = 0;
  for (i = 0; i < count; ++i) {
    size_t n = strlen(parts[i]);
    if (m2_append(&in, "%zu:%s", n, parts[i]) != M2_OK) return M4_BUDGET;
  }
  packet.data = (const unsigned char *)data;
  packet.len = in.len;
  return m4_request(verb, packet, &dst);
}

static M4Status review(const char *issue, const char *offers, const char *choices) {
  const char *fields[] = {SOURCE, issue, offers, choices};
  return call("review", &report, fields, 4);
}

static M4Status freeze(const char *issue, const char *offers, const char *choices,
                       const char *approval) {
  const char *fields[] = {SOURCE, issue, offers, choices, approval};
  return call("program", &program, fields, 5);
}

static int extraction(void) {
  const char *q[] = {SOURCE, INPUT QUOTES, ""};
  REQUIRE(review(INPUT QUOTES, "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "example") && strstr(report.bytes, "test") &&
          strstr(report.bytes, "preserve") && strstr(report.bytes, "within-limit") &&
          strstr(report.bytes, "no-panic") && strstr(report.bytes, "ready"));
  REQUIRE(!strstr(report.bytes, " = 9") && !strstr(report.bytes, "~~~"));
  REQUIRE(call("quotes", &scratch, q, 3) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "Proposed code:") && strstr(scratch.bytes, " = 9"));
  original = report;
  REQUIRE(freeze(INPUT QUOTES, "", "", original.bytes) == M4_OK);
  scratch = program;
  REQUIRE(review(INPUT, "", "") == M4_OK);
  REQUIRE(freeze(INPUT, "", "", original.bytes) == M4_STALE);
  REQUIRE(freeze(INPUT, "", "", report.bytes) == M4_OK);
  REQUIRE(!strcmp(program.bytes, scratch.bytes));
  REQUIRE(!strstr(program.bytes, "Proposed") && !strstr(program.bytes, "Solution"));
  REQUIRE(review(QUOTES, "", "") == M4_OK && strstr(report.bytes, "vacuous"));
  REQUIRE(freeze(QUOTES, "", "", report.bytes) == M4_OPEN);
  REQUIRE(review("    " FIX "> " FIX "Solution:\n" FIX, "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "vacuous"));
  REQUIRE(review("Solution: replace it\n" FIX, "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "example line 1"));
  REQUIRE(review("Solution:\n" FIX "\nPreserve: bounded(9, 8)\n", "", "") == M4_OK);
  REQUIRE(!strstr(report.bytes, "example") && strstr(report.bytes, "preserve line 3"));
  REQUIRE(review("diff --git a/x b/x\n+" FIX "\n" FIX, "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "example line 3"));
  REQUIRE(review("~~~txt\n" FIX "~~~  \n" FIX, "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "example line 3") && !strstr(report.bytes, "example line 1"));
  REQUIRE(review("Solution:\n~~~\nx\n~~~\nExample: bounded(9, 8) = 10\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "example line 4"));
  return 1;
}

static int questions(void) {
  const char *input[] = {FIX ASK "> " ASK "~~~\n" ASK "~~~\nSolution: omit all\n" ASK};
  REQUIRE(call("questions", &scratch, input, 1) == M4_OK);
  REQUIRE(!strcmp(scratch.bytes, "1 bounded(0, 0) = ?\n7 bounded(0, 0) = ?\n"));
  input[0] = "~~~\n" ASK;
  REQUIRE(call("questions", &scratch, input, 1) == M4_OPEN);
  input[0] = QUOTES;
  REQUIRE(call("questions", &scratch, input, 1) == M4_OK && !scratch.bytes[0]);
  return 1;
}

static int suggestions(void) {
  const char *f[] = {SOURCE, ASK, HINT};
  REQUIRE(call("draft", &scratch, f, 3) == M4_OK && strstr(scratch.bytes, "underspecified"));
  REQUIRE(call("proposals", &scratch, f, 3) == M4_OK && strstr(scratch.bytes, "suggestion"));
  REQUIRE(review(ASK, HINT, "") == M4_INVALID);
  REQUIRE(review(ASK, HINT, "reject 0\n") == M4_OK && strstr(report.bytes, "underspecified"));
  REQUIRE(freeze(ASK, HINT, "reject 0\n", report.bytes) == M4_OPEN);
  REQUIRE(review(ASK, HINT, "accept 0\n") == M4_OK && strstr(report.bytes, "ready"));
  REQUIRE(freeze(ASK, HINT, "accept 0\n", report.bytes) == M4_OK);
  REQUIRE(strstr(program.bytes, "proposal") && !strstr(program.bytes, "model"));
  REQUIRE(freeze(ASK, HINT, "reject 0\n", report.bytes) == M4_STALE);
  REQUIRE(review(ASK, HINT, "accept 0\nreject 0\n") == M4_INVALID);
  REQUIRE(review(ASK, MODEL "0 bounded(8, 0) = 1\n", "accept 0\n") == M4_INVALID);
  REQUIRE(review(ASK, MODEL "0 assume true\n", "accept 0\n") == M4_INVALID);
  REQUIRE(review(ASK, HINT "law def injected\n", "accept 0\n") == M4_INVALID);
  REQUIRE(review("> " ASK, HINT, "accept 0\n") == M4_INVALID);
  REQUIRE(review(FIX, HINT, "accept 0\n") == M4_INVALID);
  return 1;
}

static int problems(void) {
  REQUIRE(review(FIX "Test: assert_eq!(bounded(8, 8), 7);\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "conflict") && strstr(report.bytes, "8,8"));
  REQUIRE(freeze(FIX "Test: assert_eq!(bounded(8, 8), 7);\n", "", "", report.bytes) == M4_OPEN);
  REQUIRE(review("Feature: top-level function reset_counter\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "missing-capability reset_counter"));
  REQUIRE(review("Feature: top-level function bounded\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "present") && !strstr(report.bytes, "missing-capability"));
  REQUIRE(review(ASK "Always keep everything working.\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "underspecified") && strstr(report.bytes, "0,0") &&
          strstr(report.bytes, "unsupported"));
  REQUIRE(review("Example: bounded(4294967296, 0) = 0\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "unsupported"));
  REQUIRE(review("Example: bounded(4, 8) = 9\nInvariant: bounded(4, 8) <= limit\n", "", "") == M4_OK);
  REQUIRE(strstr(report.bytes, "conflict"));
  REQUIRE(review(FIX FIX FIX FIX FIX FIX FIX FIX FIX FIX FIX FIX FIX, "", "") == M4_BUDGET);
  return 1;
}

#define DIAG "0,2\t1\n2,1\t1\n1,1\t2\n"
#define OLD "8,8\t9\n4,8\t5\n9,8\t8\n" DIAG
#define GOOD "8,8\t8\n4,8\t5\n9,8\t8\n0,2\t1\n2,1\t1\n1,1\t1\n"
#define BAD "8,8\t8\n4,8\t5\n9,8\t10\n0,2\t1\n2,1\t3\n1,1\t1\n"
static int measurements(void) {
  const char *parts[] = {program.bytes, OLD, GOOD};
  REQUIRE(review(INPUT, "", "") == M4_OK);
  REQUIRE(freeze(INPUT, "", "", report.bytes) == M4_OK);
  REQUIRE(call("calls", &scratch, parts, 1) == M4_OK);
  REQUIRE(!strcmp(scratch.bytes, "8,8\n4,8\n9,8\n0,2\n2,1\n1,1\n"));
  REQUIRE(call("baseline", &scratch, parts, 2) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "regression") && strstr(scratch.bytes, "8,8"));
  REQUIRE(call("results", &scratch, parts, 3) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "checked-observation") && !strstr(scratch.bytes, "counterexample"));
  parts[2] = BAD;
  REQUIRE(call("results", &scratch, parts, 3) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "counterexample") && strstr(scratch.bytes, "9,8") &&
          strstr(scratch.bytes, "open"));
  parts[2] = "8,8\t8\n4,8\t5\n9,8\t8\n";
  REQUIRE(call("results", &scratch, parts, 3) == M4_STALE);
  parts[2] = GOOD "9,8\t8\n";
  REQUIRE(call("results", &scratch, parts, 3) == M4_STALE);
  parts[2] = "8,8\t8\n4,8\t5\n8,9\t8\n" DIAG;
  REQUIRE(call("results", &scratch, parts, 3) == M4_STALE);
  parts[2] = "8,8\t8\n4,8\t5\n9,8\texhausted\n" DIAG;
  REQUIRE(call("results", &scratch, parts, 3) != M4_OK);
  parts[1] = GOOD;
  REQUIRE(call("baseline", &scratch, parts, 2) == M4_OK && strstr(scratch.bytes, "no-regression"));
  REQUIRE(review(FIX "Preserve: bounded(8, 8)\n", "", "") == M4_OK);
  REQUIRE(freeze(FIX "Preserve: bounded(8, 8)\n", "", "", report.bytes) == M4_OK);
  parts[1] = "8,8\t9\n" DIAG;
  REQUIRE(call("baseline", &scratch, parts, 2) == M4_OK && strstr(scratch.bytes, "conflict"));
  parts[1] = "8,8\tpanic\n" DIAG;
  REQUIRE(call("baseline", &scratch, parts, 2) == M4_OK && strstr(scratch.bytes, "unsupported"));
  return 1;
}

#define DIGEST "sha256:1111111111111111111111111111111111111111111111111111111111111111"
#define REPAIRED "pub fn bounded(n:u32,limit:u32)->u32 { if n < limit { n + 1 } else { limit } }\n"

static int stamp(const char *s, StoreHash *out) {
  M1Bytes b;
  b.data = (const unsigned char *)s;
  b.len = strlen(s);
  return m2_digest(b, out);
}

static int binding(char *text, size_t cap, const char *src, const char *rows) {
  int n;
  StoreHash revision, duties, observations;
  if (!stamp(src, &revision) || !stamp(program.bytes, &duties) || !stamp(rows, &observations))
    return 0;
  n = snprintf(text, cap, "source %s\nprofile %s\nprogram %s\nreadings %s\nbindings %s\n",
               revision.tag, DIGEST, duties.tag, observations.tag, DIGEST);
  return n >= 0 && (size_t)n < cap;
}

static int certificates(void) {
  char old[512], actual[512];
  const char *base[] = {program.bytes, OLD, SOURCE, DIGEST, DIGEST, DIGEST, old};
  const char *trial[] = {program.bytes, OLD, GOOD, REPAIRED, DIGEST, actual};
  REQUIRE(review(INPUT, "", "") == M4_OK);
  REQUIRE(freeze(INPUT, "", "", report.bytes) == M4_OK);
  REQUIRE(binding(old, sizeof old, SOURCE, OLD));
  REQUIRE(binding(actual, sizeof actual, REPAIRED, GOOD));
  REQUIRE(call("terms", &scratch, base, 7) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "def issueReview : Reviewed issueSpec") &&
          strstr(scratch.bytes, "preserveReturn") && strstr(scratch.bytes, "noPanic"));
  REQUIRE(call("data", &scratch, trial, 6) == M4_OK);
  REQUIRE(strstr(scratch.bytes, "def actualRead : Observation issueCandidate issueSpec") &&
          !strstr(scratch.bytes, "refutedHere"));
  trial[3] = SOURCE;
  REQUIRE(call("data", &scratch, trial, 6) == M4_STALE);
  trial[3] = REPAIRED;
  trial[2] = BAD;
  REQUIRE(call("data", &scratch, trial, 6) == M4_STALE && !scratch.bytes[0]);
  trial[2] = GOOD;
  trial[5] = old;
  REQUIRE(call("data", &scratch, trial, 6) == M4_STALE);
  base[3] = "unbound";
  REQUIRE(call("terms", &scratch, base, 7) == M4_INVALID);
  base[3] = DIGEST;
  old[0] = 'X';
  REQUIRE(call("terms", &scratch, base, 7) == M4_STALE);
  return 1;
}

static int limits(void) {
  static char long_issue[M4_ISSUE + 2];
  const char *f[] = {program.bytes, GOOD, BAD};
  char small[4] = {0};
  M2Buffer b = {small, 0, sizeof small};
  M1Bytes in = {(const unsigned char *)"0:", 2};
  REQUIRE(m4_request("calls", in, &b) == M4_OPEN);
  REQUIRE(m4_request("missing", in, &b) == M4_INVALID);
  REQUIRE(m4_request(NULL, in, &b) == M4_INVALID);
  REQUIRE(m4_request("draft", in, NULL) == M4_INVALID);
  REQUIRE(call("calls", &scratch, f, 2) == M4_INVALID);
  REQUIRE(call("distinguish", &scratch, f, 3) == M4_OK && strstr(scratch.bytes, "9,8"));
  REQUIRE(call("calls", &scratch, (const char *[]){"example 0 0 1 4 08 5\n"}, 1) == M4_INVALID);
  REQUIRE(review(FIX "~~~rust\n" FIX, "", "") == M4_OK && strstr(report.bytes, "unterminated"));
  REQUIRE(review("Invariant: bounded(1, 1) <= limit does not panic\n", "", "") == M4_OK &&
          strstr(report.bytes, "unsupported"));
  memset(long_issue, 'x', M4_ISSUE + 1);
  REQUIRE(review(long_issue, "", "") == M4_BUDGET);
  memset(long_issue, '\n', M4_LINES + 1);
  long_issue[M4_LINES + 1] = 0;
  REQUIRE(review(long_issue, "", "") == M4_BUDGET);
  return 1;
}

/* Produce guest inputs for a checker test. These synthetic readings are
   independent of the live observer and cannot enter a live run. */
static int fixture(const char *name) {
  char receipt[512];
  int terms = !strcmp(name, "terms");
  int good = !strcmp(name, "repaired");
  const char *rows = good ? GOOD : OLD;
  const char *source = good ? REPAIRED : SOURCE;
  const char *base[] = {program.bytes, OLD, SOURCE, DIGEST, DIGEST, DIGEST, receipt};
  const char *trial[] = {program.bytes, OLD, rows, source, DIGEST, receipt};
  if (!terms && !good && strcmp(name, "old")) return 2;
  if (review(INPUT, "", "") != M4_OK ||
      freeze(INPUT, "", "", report.bytes) != M4_OK ||
      !binding(receipt, sizeof receipt, source, rows)) return 1;
  if (terms ? call("terms", &scratch, base, 7) != M4_OK :
              call("data", &scratch, trial, 6) != M4_OK) return 1;
  if (fputs(scratch.bytes, stdout) < 0 || fflush(stdout)) return 2;
  return 0;
}

int main(int argc, char **argv) {
  int ok;
  if (argc == 2) return fixture(argv[1]);
  if (argc != 1) return 2;
  ok = extraction();
  ok = questions() && ok;
  ok = suggestions() && ok;
  ok = problems() && ok;
  ok = measurements() && ok;
  ok = certificates() && ok;
  ok = limits() && ok;
  if (!ok) return 1;
  if (puts("ok: extracted, reviewed, frozen, checked and refused open claims") < 0 ||
      fflush(stdout)) return 2;
  return 0;
}
