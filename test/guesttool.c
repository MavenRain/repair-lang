/* Exercise the real command driver, including diagnostics and exit
   status. The encoder and evaluator start from the same guest text. */
#include "driver.h"

#include <stdio.h>
#include <string.h>

#define TEXT_MAX 65536u

static int read_result(FILE *f, char *buf, size_t cap) {
  size_t n;
  if (fseek(f, 0, SEEK_SET) != 0)
    return 0;
  n = fread(buf, 1, cap, f);
  if (n == cap || ferror(f) || memchr(buf, 0, n) != NULL)
    return 0;
  buf[n] = 0;
  return 1;
}

static int invoke(char **argv, int argc, int status, const char *code, const char *expected, char *reply) {
  static char actual[TEXT_MAX];
  FILE *out = tmpfile();
  FILE *err = tmpfile();
  char diagnostic[1024] = {0}, prefix[128] = {0};
  int rc = -1, ok = 0;
  actual[0] = 0;
  if (out != NULL && err != NULL) {
    rc = langc_run(argc, argv, out, err);
    if (code != NULL)
      snprintf(prefix, sizeof prefix, "langc: %s:", code);
    ok = read_result(out, actual, sizeof actual) && read_result(err, diagnostic, sizeof diagnostic) &&
      rc == status && (code == NULL ? diagnostic[0] == 0 : strncmp(diagnostic, prefix, strlen(prefix)) == 0) &&
      (expected == NULL || strcmp(actual, expected) == 0);
    if (ok && reply != NULL)
      memcpy(reply, actual, strlen(actual) + 1u);
    if (ok && argc > 2 && strcmp(argv[2], "test/check/bad-refl.lang") == 0)
      ok = strstr(diagnostic, "1201") != NULL && strstr(diagnostic, "1200") != NULL;
  }
  if (out != NULL && fclose(out) != 0)
    ok = 0;
  if (err != NULL && fclose(err) != 0)
    ok = 0;
  if (!ok) {
    fprintf(stderr, "FAIL %s %s, wanted %d %s, got %d %.160s %.520s\n",
            argc > 1 ? argv[1] : "(none)", argc > 2 ? argv[2] : "(none)",
            status, code == NULL ? "success" : code, rc, actual, diagnostic);
  }
  return ok;
}

static int check(char *path, const char *code) {
  char *args[] = {"langc", "check", path};
  return invoke(args, 3, code == NULL ? 0 : 1, code, code == NULL ? "ok\n" : "", NULL);
}

static int write_source(const char *path, const char *text) {
  FILE *f = fopen(path, "wb");
  int ok;
  if (f == NULL)
    return 0;
  ok = fputs(text, f) != EOF;
  return fclose(f) == 0 && ok;
}

/* A failed build must not create a partial module or overwrite a
   previous result. Check the sentinel after all the refusals. */
static int reject_build(char *path, char *code) {
  char *args[] = {"langc", "build", path, "-o", "build/preserved"};
  return invoke(args, 5, 1, code, "", NULL);
}

static int refusals(const char *manifest, const char *dir, int builds, int argc, char **argv) {
  FILE *f = fopen(manifest, "r");
  char row[384], name[256], code[80], path[384], extra;
  int count = 0, ok = 1;
  if (f == NULL)
    return 0;
  while (ok && fgets(row, sizeof row, f) != NULL) {
    int n;
    if (sscanf(row, "%255s %79s %c", name, code, &extra) != 2) {
      ok = 0;
      break;
    }
    n = snprintf(path, sizeof path, "%s%s", dir, name);
    if (n < 0 || (size_t)n >= sizeof path) {
      ok = 0;
      break;
    }
    if (strcmp(path, "test/parse/deep.lang") == 0)
      strcpy(path, "build/deep.lang");
    if (argv != NULL) {
      int j;
      for (j = 0; j < argc; j++)
        if (argv[j] != NULL && strcmp(path, argv[j]) == 0)
          break;
      if (j == argc) {
        fprintf(stderr, "missing or duplicate case %s\n", path);
        ok = 0;
        break;
      }
      argv[j] = NULL;
    }
    ok = check(path, code) && (!builds || reject_build(path, code));
    count++;
  }
  if (ferror(f) || !count || (argv != NULL && count != argc))
    ok = 0;
  if (fclose(f) != 0)
    ok = 0;
  if (ok)
    printf("%s checked %d refusal codes%s\n", manifest, count, builds ? " in check and build" : "");
  else
    fprintf(stderr, "refusal manifest failed %s after %d cases\n", manifest, count);
  return ok;
}

static int read_guest(const char *path, char *text, size_t cap) {
  FILE *f = fopen(path, "rb");
  int ok;
  if (f == NULL)
    return 0;
  ok = read_result(f, text, cap);
  return fclose(f) == 0 && ok && text[0] != 0;
}

/* Each S8 or S9 overlay breaks one execution law. The checker and the build
   must both refuse it with the expected fault. */
static int execution_overlays(void) {
  static const struct { const char *path; char *fault; } cases[] = {
    {"test/s8/refuse/omitted.lang", "PATH_END: missingRow"},
    {"test/s8/refuse/order.lang", "PATH_END: swappedRule"},
    {"test/s8/refuse/exhausted.lang", "PATH_END: partialWinner"},
    {"test/s8/refuse/owed.lang", "PATH_END: lostDebt"},
    {"test/s8/refuse/unlinked.lang", "TYPE_MISMATCH: rebindRun"},
    {"test/s8/refuse/composition.lang", "TYPE_MISMATCH: invalidHistory"},
    {"test/s9/refuse/backend.lang", "TYPE_MISMATCH: relabelProof"},
    {"test/s9/refuse/claim.lang", "TYPE_MISMATCH: swapStatement"},
    {"test/s9/refuse/independent.lang", "PATH_END: inferLigero"},
    {"test/s9/refuse/obligation.lang", "TYPE_MISMATCH: replaceDebt"},
    {"test/s9/refuse/extraction.lang", "PATH_END: incomplete"},
    {"test/s9/refuse/unknown.lang", "PATH_END: unknownSearch"},
    {"test/s9/refuse/partial.lang", "PATH_END: earlyStop"}
  };
  static char good[TEXT_MAX], combined[TEXT_MAX], overlay[4096];
  char path[] = "build/execution-control.lang";
  size_t i;
  if (!read_guest("build/execution.lang", good, sizeof good))
    return 0;
  for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    int n;
    if (!read_guest(cases[i].path, overlay, sizeof overlay))
      return 0;
    n = snprintf(combined, sizeof combined, "%s\n%s", good, overlay);
    if (n < 0 || (size_t)n >= sizeof combined || !write_source(path, combined) ||
        !check(path, cases[i].fault) || !reject_build(path, cases[i].fault))
      return 0;
  }
  return puts("S8 and S9 refused thirteen invalid execution paths and preserved the output") >= 0 &&
         fflush(stdout) == 0;
}

/* Change just the grammar for the order law. The other controls extend
   the good guest, so a missing dependency cannot mask a bad endpoint. */
static int search_overlays(void) {
  static const struct { const char *path; char *fault; int grammar; } cases[] = {
    {"test/s6/overlays/grammar.lang", "PATH_END: seedOrder", 1},
    {"test/s6/overlays/application.lang", "PATH_END: wrongType", 0},
    {"test/s6/overlays/blocks.lang", "PATH_END: otherBlocks", 0},
    {"test/s6/overlays/receipt.lang", "PATH_END: wrongReceipt", 0},
    {"test/s6/overlays/wrong-edit.lang", "PATH_END: unrelatedEdit", 0}
  };
  static char good[TEXT_MAX], combined[TEXT_MAX], overlay[4096];
  char path[] = "build/search-control.lang";
  const char *start, *end;
  size_t i;
  if (!read_guest("examples/search.lang", good, sizeof good))
    return 0;
  start = strstr(good, "def searchGrammar :");
  end = strstr(good, "def searchBudget :");
  if (start == NULL || end == NULL || end <= start)
    return 0;
  for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    int n;
    if (!read_guest(cases[i].path, overlay, sizeof overlay))
      return 0;
    n = cases[i].grammar
      ? snprintf(combined, sizeof combined, "%.*s%s\n%s", (int)(start - good), good, overlay, end)
      : snprintf(combined, sizeof combined, "%s\n%s", good, overlay);
    if (n < 0 || (size_t)n >= sizeof combined || !write_source(path, combined) ||
        !check(path, cases[i].fault) || !reject_build(path, cases[i].fault)) {
      fprintf(stderr, "search control failed %s\n", cases[i].path);
      return 0;
    }
  }
  return puts("M1 grammar, application, blocks, receipt and edit refusals passed") >= 0;
}

static int prepare(void) {
  char deep[2048];
  size_t i, n = 0;
  static const char head[] = "def deep : Nat := ";
  memcpy(deep, head, sizeof head - 1u);
  n += sizeof head - 1u;
  for (i = 0; i < 900; i++)
    deep[n++] = '(';
  deep[n++] = '0';
  for (i = 0; i < 900; i++)
    deep[n++] = ')';
  deep[n] = 0;
  return write_source("build/deep.lang", deep) && write_source("build/preserved", "previous");
}

static int sentinel(void) {
  FILE *f = fopen("build/preserved", "rb");
  char text[32];
  int ok;
  if (f == NULL)
    return 0;
  ok = read_result(f, text, sizeof text) && strcmp(text, "previous") == 0;
  return fclose(f) == 0 && ok;
}

static int eval_case(char *source, char *name, char *arg, int status, const char *code, const char *expected) {
  char *argv[] = {"langc", "eval", source, name, arg};
  return invoke(argv, arg != NULL ? 5 : 4, status, code, expected, NULL);
}

/* Keep proof-only and structured definitions out of the scalar ABI.
   Check the actual guarded branch and both result assignments. */
static int interface_checks(void) {
  char *quote[] = {"langc", "ir", "examples/checked.lang"};
  char *limits[] = {"langc", "ir", "test/s2/limits.lang"};
  char *proofs[] = {"langc", "abi", "test/s2/univalence-fiber.lang"};
  char *words[] = {"langc", "abi", "test/s2/checked-ops.lang"};
  return invoke(quote, 3, 0, NULL,
    "func priceOr params 3 locals 7 heap_words 0\n"
    "  %3 = sub 18446744073709551615 %0\n  %4 = le %1 %3\n  if %4\n"
    "  %5 = add %0 %1\n  %6 = %5\n  else\n  %6 = %2\n  end\n  return %6\n", NULL) &&
    invoke(limits, 3, 0, NULL,
    "func sixteen params 16 locals 16 heap_words 0\n  return %15\n"
    "func lastFold params 0 locals 0 heap_words 0\n  return 0\n", NULL) &&
    invoke(proofs, 3, 0, NULL, "", NULL) &&
    invoke(words, 3, 0, NULL, "addOr\nmulOr\nmixed\nchooseSafe\nhighBit\nlast\nzeroBy\n", NULL);
}

static int export_count(unsigned count, char *refusal) {
  char *path = "build/exports.lang";
  FILE *f = fopen(path, "wb");
  unsigned i;
  if (f == NULL)
    return 0;
  for (i = 0; i < count; i++)
    if (fprintf(f, "def v%u : Nat := %u\n", i, i) < 0)
      break;
  return fclose(f) == 0 && i == count && check(path, refusal) &&
         (refusal == NULL || reject_build(path, refusal));
}

static int export_name(unsigned len, char *refusal) {
  char *path = "build/identifier.lang";
  char id[258], text[320];
  int n;
  if (len >= sizeof id)
    return 0;
  memset(id, 'a', len);
  id[len] = 0;
  n = snprintf(text, sizeof text, "def %s : Nat := 42\n", id);
  return n > 0 && (size_t)n < sizeof text && write_source(path, text) &&
    check(path, refusal) && (refusal == NULL || reject_build(path, refusal));
}

static int input_size(void) {
  char *path = "build/source-limit.lang";
  char *args[] = {"langc", "check", path};
  char spaces[4096];
  size_t i;
  FILE *f = fopen(path, "wb");
  if (f == NULL)
    return 0;
  memset(spaces, ' ', sizeof spaces);
  for (i = 0; i < 256u; i++)
    if (fwrite(spaces, 1, sizeof spaces, f) != sizeof spaces)
      break;
  if (fclose(f) != 0 || i != 256u || !check(path, NULL))
    return 0;
  f = fopen(path, "ab");
  if (f == NULL)
    return 0;
  i = fputc(' ', f) != EOF;
  return fclose(f) == 0 && i && invoke(args, 3, 2, "IO_SIZE", "", NULL);
}

static int boundary_checks(void) {
  return export_count(512u, NULL) && export_count(513u, "REFUSE_BUDGET") &&
         export_name(255u, NULL) && export_name(256u, "REFUSE_BUDGET") && input_size();
}

static int argument_checks(void) {
  char *file = "test/s2/word.lang";
  char *bad[] = {"langc", "eval", file, "choose", "2", "4", "9"};
  char *sum[] = {"langc", "eval", "examples/entries.lang", "addPrice", "18446744073709551615", "1"};
  char *product[] = {"langc", "eval", "examples/entries.lang", "scale", "4294967296", "4294967296"};
  char *named[] = {"langc", "eval", "examples/checked.lang", "priceOr", "19", "23", "0"};
  char *abi[] = {"langc", "abi", "examples/checked.lang"};
  char *carry[] = {"langc", "eval", "test/s2/refuse/carry.lang", "carry"};
  return invoke(sum, 6, 1, "REFUSE_TRAP", "", NULL) &&
         invoke(product, 6, 1, "REFUSE_TRAP", "", NULL) &&
         invoke(carry, 4, 1, "REFUSE_TRAP", "", NULL) &&
         invoke(bad, 7, 2, "EVAL_ARGS", "", NULL) &&
         invoke(named, 7, 0, NULL, "42\n", NULL) &&
         invoke(abi, 3, 0, NULL, "priceOr\n", NULL) &&
         eval_case(file, "keep", "", 2, "EVAL_ARGS", "") &&
         eval_case(file, "keep", "-1", 2, "EVAL_ARGS", "") &&
         eval_case(file, "keep", "18446744073709551616", 2, "EVAL_ARGS", "") &&
         eval_case(file, "keep", NULL, 2, "EVAL_ARGS", "") &&
         eval_case(file, "largest", "9", 2, "EVAL_ARGS", "") &&
         eval_case(file, "missing", NULL, 1, "EVAL_ENTRY", "") &&
         eval_case(file, "keep", "18446744073709551615", 0, NULL, "18446744073709551615\n");
}

/* Round-trip a normal form through the public parser. */
static int replay(const char *src, const char *ty, const char *application, const char *want) {
  static char normal[TEXT_MAX];
  char *path = "build/replay.lang";
  char *args[] = {"langc", "eval", path, "value"};
  FILE *f;
  int ok;
  if (!write_source(path, src) || !invoke(args, 4, 0, NULL, NULL, normal))
    return 0;
  f = fopen(path, "wb");
  if (f == NULL)
    return 0;
  ok = fprintf(f, "def value : %s := %s\ndef answer : Nat := %s\n", ty, normal, application) >= 0;
  return fclose(f) == 0 && ok && eval_case(path, "answer", NULL, 0, NULL, want);
}

static int binders(void) {
  char want[4096];
  char *path = "build/binders.lang";
  FILE *f = fopen(path, "wb");
  unsigned i;
  size_t used = 0;
  int ok;
  if (f == NULL)
    return 0;
  ok = fputs("def value : ", f) != EOF;
  for (i = 0; i < 70 && ok; i++)
    ok = fputs("Unit -> ", f) != EOF;
  ok = ok && fputs("Unit := fun ", f) != EOF;
  for (i = 0; i < 70 && ok; i++) {
    int n = snprintf(want + used, sizeof want - used, "fun u%u => ", i);
    ok = n > 0 && (size_t)n < sizeof want - used && fprintf(f, "u%u ", i) >= 0;
    if (ok)
      used += (size_t)n;
  }
  ok = ok && fputs("=> u69\n", f) != EOF && sizeof want - used > 4u;
  if (fclose(f) != 0 || !ok)
    return 0;
  memcpy(want + used, "u69\n", 5);
  return eval_case(path, "value", NULL, 0, NULL, want);
}

/* A printed dimension, filler or transport must recheck against the
   original value in an open context, including off-endpoint directions. */
static int print_law(const char *type, const char *expr) {
  static char nf[TEXT_MAX];
  char src[4096];
  char *path = "build/printer-law.lang";
  char *args[] = {"langc", "eval", path, "original"};
  FILE *f;
  int n = snprintf(src, sizeof src, "def original : %s := %s\n", type, expr);
  if (n < 0 || (size_t)n >= sizeof src || !write_source(path, src) ||
      !invoke(args, 4, 0, NULL, NULL, nf))
    return 0;
  f = fopen(path, "ab");
  if (f == NULL)
    return 0;
  n = fprintf(f, "law def prints : Path (%s) original (%s) := refl\n", type, nf);
  return fclose(f) == 0 && n > 0 && check(path, NULL);
}

static int print_laws(void) {
  return print_law("((d : D) -> Nat) -> (a b c : D) -> Prod Nat Nat",
                   "fun f a b c => pair (f (reverse (dMeet (dJoin a b) (dJoin b c)))) (f neither)") &&
         print_law("(A : Type 0) -> (x y : A) -> Path A x y -> (d : D) -> (i : I) -> A",
                   "fun A x y p d i => hfill A i0 i (dir1 (reverse d) \\/ is1 i) "
                   "(fun j => [ dir1 (reverse d) -> p @ j, is1 i -> p @ j ]) x") &&
         print_law("(A : Type 0) -> (x y : A) -> Path A x y -> Path A y x",
                   "fun A x y p => sym p") &&
         print_law("(F : (k : I) -> Type 0) -> (r s : I) -> F r -> F s",
                   "fun F r s x => coe (fun j => F j) r s x");
}

static int check_inline(const char *src, const char *code) {
  char *path = "build/audit.lang";
  return write_source(path, src) && check(path, code);
}

static int eval_inline(const char *src, char *name, const char *want) {
  char *path = "build/audit.lang";
  return write_source(path, src) && eval_case(path, name, NULL, 0, NULL, want);
}

/* S1-2, S6-1, S6-2: CLI USAGE / IO exit-2 contracts and single-line ABI IO error. */
static int cli_checks(void) {
  char *no_args[] = {"langc"};
  char *one_arg[] = {"langc", "check"};
  char *unknown[] = {"langc", "unknown", "examples/checked.lang"};
  char *extra[] = {"langc", "check", "examples/checked.lang", "extra"};
  char *eval_no_def[] = {"langc", "eval", "examples/checked.lang"};
  char *build_no_out[] = {"langc", "build", "examples/checked.lang"};
  char *build_bad_flag[] = {"langc", "build", "examples/checked.lang", "-o", "build/x.wasm", "--bad"};
  char *build_trail_o[] = {"langc", "build", "examples/checked.lang", "-o"};
  char *build_o_rt[] = {"langc", "build", "examples/checked.lang", "-o", "--runtime"};
  char *build_o_empty[] = {"langc", "build", "examples/checked.lang", "-o", ""};
  char *build_dup_o[] = {"langc", "build", "examples/checked.lang", "-o", "build/a.wasm", "-o", "build/b.wasm"};
  char *missing[] = {"langc", "check", "build/missing-no-such-file.lang"};
  char *bad_dir[] = {"langc", "build", "examples/checked.lang", "-o", "build/no-such-dir/out.wasm"};
  char *abi_args[] = {"langc", "abi", "examples/checked.lang"};
  FILE *ro, *err;
  char diag[512] = {0};
  int rc, abi_ok = 0;
  if (!invoke(no_args, 1, 2, "USAGE", "", NULL) ||
      !invoke(one_arg, 2, 2, "USAGE", "", NULL) ||
      !invoke(unknown, 3, 2, "USAGE", "", NULL) ||
      !invoke(extra, 4, 2, "USAGE", "", NULL) ||
      !invoke(eval_no_def, 3, 2, "USAGE", "", NULL) ||
      !invoke(build_no_out, 3, 2, "USAGE", "", NULL) ||
      !invoke(build_bad_flag, 6, 2, "USAGE", "", NULL) ||
      !invoke(build_trail_o, 4, 2, "USAGE", "", NULL) ||
      !invoke(build_o_rt, 5, 2, "USAGE", "", NULL) ||
      !invoke(build_o_empty, 5, 2, "USAGE", "", NULL) ||
      !invoke(build_dup_o, 7, 2, "USAGE", "", NULL) ||
      !invoke(missing, 3, 2, "IO", "", NULL) ||
      !invoke(bad_dir, 5, 2, "IO", "", NULL))
    return 0;
  /* S6-1: unwritable stdout on `langc abi` emits exactly one IO diagnostic line. */
  ro = fopen("examples/checked.lang", "rb");
  err = tmpfile();
  if (ro != NULL && err != NULL) {
    const char *first_nl;
    rc = langc_run(3, abi_args, ro, err);
    abi_ok = rc == 2 && read_result(err, diag, sizeof diag) &&
             strncmp(diag, "langc: IO:", 10) == 0 &&
             (first_nl = strchr(diag, '\n')) != NULL && first_nl[1] == '\0';
  }
  if (ro != NULL) fclose(ro);
  if (err != NULL) fclose(err);
  if (!abi_ok)
    fprintf(stderr, "FAIL abi single IO diagnostic, got: %s\n", diag);
  return abi_ok;
}

static int count_lines(FILE *f, const char *prefix, unsigned *out_count) {
  char line[512];
  unsigned count = 0;
  int at_start = 1;
  size_t plen = prefix != NULL ? strlen(prefix) : 0;
  if (fseek(f, 0, SEEK_SET) != 0)
    return 0;
  while (fgets(line, sizeof line, f) != NULL) {
    size_t len = strlen(line);
    if (at_start) {
      if (prefix != NULL ? strncmp(line, prefix, plen) == 0 : line[0] != '\n')
        count++;
    }
    at_start = len > 0 && line[len - 1u] == '\n';
  }
  if (ferror(f))
    return 0;
  *out_count = count;
  return 1;
}

/* S1-3: ir func count must equal abi line count on every accepted guest file. */
static int ir_abi_parity(char *path) {
  char *ir_args[] = {"langc", "ir", path};
  char *abi_args[] = {"langc", "abi", path};
  FILE *ir_out = tmpfile(), *ir_err = tmpfile();
  FILE *abi_out = tmpfile(), *abi_err = tmpfile();
  char diag[256] = {0};
  unsigned funcs = 0, abis = 0;
  int ok = 0;
  if (ir_out != NULL && ir_err != NULL && abi_out != NULL && abi_err != NULL) {
    ok = langc_run(3, ir_args, ir_out, ir_err) == 0 &&
         read_result(ir_err, diag, sizeof diag) && diag[0] == '\0' &&
         count_lines(ir_out, "func ", &funcs) &&
         langc_run(3, abi_args, abi_out, abi_err) == 0 &&
         read_result(abi_err, diag, sizeof diag) && diag[0] == '\0' &&
         count_lines(abi_out, NULL, &abis) &&
         funcs == abis;
  }
  if (ir_out != NULL) fclose(ir_out);
  if (ir_err != NULL) fclose(ir_err);
  if (abi_out != NULL) fclose(abi_out);
  if (abi_err != NULL) fclose(abi_err);
  if (!ok)
    fprintf(stderr, "FAIL ir/abi parity %s: %u funcs vs %u abi lines (%s)\n", path, funcs, abis, diag);
  return ok;
}

static int flat_system_check(void) {
  char src[8192];
  size_t n = 0;
  unsigned i;
  n += (size_t)snprintf(src + n, sizeof src - n,
    "def flatSys : (i : I) -> Nat := fun i => hcomp Nat (is0 i) (fun j => [");
  for (i = 0; i < 200u; i++)
    n += (size_t)snprintf(src + n, sizeof src - n, "%s is0 i -> 0", i == 0 ? "" : ",");
  n += (size_t)snprintf(src + n, sizeof src - n, " ]) 0\n");
  if (!check_inline(src, NULL))
    return 0;
  /* 196-clause (> PARSE_MAX_DEPTH=192 and CHECK_DEPTH_LIMIT=192) mutually
     disjoint face system round-trips all 196 printed branches eval -> check. */
  return print_law(
    "(a b c d e h i j : I) -> (u : Path Nat 0 0) -> Nat",
    "fun a b c d e h i j u => "
    "hcomp Nat ("
      "(is0 a /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j)) \\/ "
      "(is1 a /\\ is0 b /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j)) \\/ "
      "(is1 a /\\ is1 b /\\ is0 c /\\ is0 d /\\ is0 e /\\ is0 h /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j))"
    ") (fun v => [ "
      "(is0 a /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j)) \\/ "
      "(is1 a /\\ is0 b /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j)) \\/ "
      "(is1 a /\\ is1 b /\\ is0 c /\\ is0 d /\\ is0 e /\\ is0 h /\\ (is0 i \\/ is1 i) /\\ (is0 j \\/ is1 j)) -> u @ v ]) 0");
}

static int over_sys_check(void) {
  char src[8192];
  size_t n = 0;
  unsigned i;
  n += (size_t)snprintf(src + n, sizeof src - n,
    "def overSys : (a : I) -> (q : Path (Path Nat 0 0) refl refl) -> (x : Fin 2) -> Path Nat 0 0 :=\n"
    "  fun a q x => fun k => (hcomp (Path Nat 0 0) (is0 a) (fun v => [");
  for (i = 0; i < 256u; i++)
    n += (size_t)snprintf(src + n, sizeof src - n, "%s is0 a -> q @ v", i == 0 ? "" : ",");
  n += (size_t)snprintf(src + n, sizeof src - n, " ]) refl) @ k\n");
  return check_inline(src, "SYSTEM_LIMIT");
}

static int audit_regressions(void) {
  /* S2-1: multi-binder group capture refusals and valid shadowing. */
  if (!check_inline("def Small : Type 1 := Type 0\ndef capture : (Small x : Small) -> Small := fun A a => a\n", "TYPE_MISMATCH") ||
      !check_inline("def Small : Type 1 := Type 0\ndef s : Sigma (Small x : Small) Small := pack Nat 0\n", "TYPE_MISMATCH") ||
      !check_inline("def Small : Type 1 := Type 0\ndef s : (Small x : Small) * Small := pack Nat 0\n", "TYPE_MISMATCH") ||
      !check_inline("def Small : Type 1 := Type 0\ndef f : (A B : Type 0) -> Type 0 := fun (Small x : Small) => x\n", NULL) ||
      !check_inline("def ok1 : (A : Type 0) -> (A b : A) -> Nat := fun A x y => 0\n"
                    "def ok2 : Nat -> Nat -> Nat := fun (Nat x : Nat) => x\n", NULL))
    return 0;
  /* S2-2: 15-deep 4-name binder group must elaborate linearly. */
  if (!check_inline(
      "def bomb :\n"
      "  (a b c d : (a b c d : (a b c d : (a b c d : (a b c d :\n"
      "  (a b c d : (a b c d : (a b c d : (a b c d : (a b c d :\n"
      "  (a b c d : (a b c d : (a b c d : (a b c d : (a b c d : Nat)\n"
      "  -> Nat) -> Nat) -> Nat) -> Nat) -> Nat)\n"
      "  -> Nat) -> Nat) -> Nat) -> Nat) -> Nat)\n"
      "  -> Nat) -> Nat) -> Nat) -> Nat) -> Nat :=\n"
      "  fun a b c d => 0\n", NULL))
    return 0;
  /* S2-3: flat 200-branch and 256-clause systems. */
  if (!flat_system_check())
    return 0;
  /* S3-1: fn_into closure capture must not crash with INTERNAL. */
  if (!eval_inline(
      "def f : (x : NonZero Nat) -> (y : Nat) -> first (pair Nat (natDiv 1 x)) := fun x y => 0\n"
      "def crash : Nat := option 0 (fun g => g 0) ((fun (z : Nat) => map f (nonZero 1)) 0)\n",
      "crash", "0\n") ||
      !eval_inline(
      "def f : (x : Fin 2) -> (y : Nat) -> first (pair Nat (finValue 2 x)) := fun x y => 0\n"
      "def crash : Nat := option 0 (fun g => g 99) (map f (some 0))\n",
      "crash", "0\n") ||
      !eval_inline(
      "def f : (x : AddFits 1 1) -> (y : Nat) -> first (pair Nat (natAdd 1 1 x)) := fun x y => 0\n"
      "def crash : Nat := option 0 (fun g => g 0) (map f (addFits 1 1))\n",
      "crash", "0\n"))
    return 0;
  /* S4-1: fn_into GlueRec leak must refuse forged Path Nat 0 1 and forged NonZero Nat. */
  if (!check_inline(
      "def r : Path Flag flagYes flagYes := refl\n"
      "def p0 : Path Nat 0 0 := refl\n"
      "def noneP : Option (Path Nat 0 1) := none\n"
      "def eP : Path Flag flagYes flagNo -> Equiv (Path Nat 0 0) (Path Nat 0 1) :=\n"
      "  fun d => equivAlong (fun i => flagIf (d @ i) (Path Nat 0 0) (Path Nat 0 1)) i0 i1\n"
      "def gP : (d : Path Flag flagYes flagNo) ->\n"
      "  Glue (Path Nat 0 1) i1 (fun (_ : I) => [ i1 -> pack (Path Nat 0 0) (eP d) ]) -> Option (Path Nat 0 1) :=\n"
      "  fun d v => noneP\n"
      "def forgedPath : Option (Path Nat 0 1) :=\n"
      "  (option (either gP (fun (u : Unit) => fun (v : Path Nat 0 0) => noneP) (inr unit))\n"
      "    (fun x => fun v => some (unglue v)) (some r)) p0\n", "TYPE_MISMATCH") ||
      !check_inline(
      "def r : Path Flag flagYes flagYes := refl\n"
      "def oneNZ : NonZero Nat := 1\n"
      "def e : Path Flag flagYes flagNo -> Equiv Nat (NonZero Nat) :=\n"
      "  fun d => equivAlong (fun i => flagIf (d @ i) Nat (NonZero Nat)) i0 i1\n"
      "def g : (d : Path Flag flagYes flagNo) ->\n"
      "  Glue (NonZero Nat) i1 (fun (_ : I) => [ i1 -> pack Nat (e d) ]) -> NonZero Nat :=\n"
      "  fun d v => oneNZ\n"
      "def forgedZero : NonZero Nat :=\n"
      "  (option (either g (fun (u : Unit) => fun (v : Nat) => oneNZ) (inr unit))\n"
      "    (fun x => fun v => unglue v) (some r)) 0\n", "TYPE_MISMATCH"))
    return 0;
  /* S3-2 + S4-2: dimension and face sorts cannot leak into data or eliminators. */
  if (!check_inline("def crashI : (b : Flag) -> Nat := fun b => transp (fun _ => Nat) (is0 (flagIf b i0 i1)) 0\n", "DIM_KIND") ||
      !check_inline("def crashD : (b : Flag) -> Nat := fun b => transp (fun _ => Nat) (dir0 (flagIf b d0 d1)) 0\n", "DIM_KIND") ||
      !check_inline("def crashFace : (i : I) -> Nat := fun i => option 0 (fun f => transp (fun _ => Nat) f 0) (some (is0 i))\n", "DIM_KIND") ||
      !check_inline("def leakSum : Nat := either (fun (i : I) => 0) (fun (d : D) => 0) (inl i0)\n", "DIM_KIND") ||
      !check_inline("def badPapp : (b : Flag) -> Path Nat 0 1 -> Nat := fun b p => p @ (flagIf b i0 i1)\n", "DIM_KIND") ||
      !check_inline("def loop0 : Path Unit unit unit := fun i => hcomp Unit (is0 i) (fun j => [ is0 i -> unit ]) unit\n"
                    "def boom : Flag -> Unit := fun f => loop0 @ (flagIf f i0 i1)\n", "DIM_KIND") ||
      !check_inline("def bad : Flag -> Unit := fun f => hcomp Unit (is0 (flagIf f i0 i1)) (fun j => [ is0 (flagIf f i0 i1) -> unit ]) unit\n", "DIM_KIND") ||
      !check_inline("def badPair : Nat := second (pair d0 7)\n", "DIM_KIND") ||
      !check_inline("def badList : (i : I) -> Nat := fun i => fold (fun (_ : I) (acc : Nat) => acc) 0 (cons i nil)\n", "DIM_KIND") ||
      !check_inline("def badFun : Option Nat -> Path Nat 0 0 -> Nat := fun o p => p @ (option i0 (fun x => i1) o)\n", "DIM_KIND"))
    return 0;
  /* S3-3 + S4-4: HCOMP_UNIVERSE must catch sym, compound Type 1, and open Type 1. */
  if (!check_inline(
      "def q : Path (Type 1) (Prod (Nat -> Type 0) Nat) (Prod (Nat -> Type 0) Nat) :=\n"
      "  fun i => Prod (ua Nat Nat (idEquiv Nat) @ i -> Type 0) Nat\n"
      "def invQ : Path (Type 1) (Prod (Nat -> Type 0) Nat) (Prod (Nat -> Type 0) Nat) := sym q\n", "HCOMP_UNIVERSE") ||
      !check_inline(
      "def h : (i : I) -> Nat -> Type 1 :=\n"
      "  fun i => hcomp (Nat -> Type 1) (is0 i) (fun j => [ is0 i -> fun _ => Type 0 ]) (fun _ => Type 0)\n", "HCOMP_UNIVERSE") ||
      !check_inline(
      "def f : (b : Flag) -> (i : I) -> (x : flagIf b (Type 1) (Type 1)) -> flagIf b (Type 1) (Type 1) :=\n"
      "  fun b i x => hcomp (flagIf b (Type 1) (Type 1)) (is0 i) (fun j => [ is0 i -> x ]) x\n", "HCOMP_UNIVERSE") ||
      !check_inline(
      "def p : Path (Type 1) (Type 0) (Type 0) := refl\n"
      "def q : Path (Type 1) (Type 0) (Type 0) := sym p\n", "HCOMP_UNIVERSE") ||
      !check_inline(
      "def r : (i : I) -> Type 1 := fun i =>\n"
      "  first (hcomp (Prod (Type 1) Unit) (is0 i) (fun j => [ is0 i -> pair (Type 0) unit ]) (pair (Type 0) unit))\n", "HCOMP_UNIVERSE"))
    return 0;
  /* S3-4 + S4-5: motive_domain with I or D binders must report TYPE_MISMATCH, not INTERNAL. */
  if (!check_inline(
      "def M : (i : I) -> Type 1 := fun i => (x : hcomp (Type 0) (is0 i) (fun j => [ is0 i -> Nat ]) Nat) -> Type 0\n"
      "def boom : (i : I) -> M i := fun i _ => Nat\n"
      "def crash : Nat := elim boom 0 unit\n", "TYPE_MISMATCH") ||
      !check_inline(
      "def badMotive : (i : I) -> Glue Nat (is0 i) (fun (_ : I) => [ is0 i -> pack Nat (idEquiv Nat) ]) -> Type 0 := fun i x => Nat\n"
      "def trigger : Nat := elim badMotive 0 0\n", "TYPE_MISMATCH") ||
      !check_inline(
      "def badDMotive : (d : D) -> Glue Nat (dir0 d) (fun (_ : I) => [ dir0 d -> pack Nat (idEquiv Nat) ]) -> Type 0 := fun d x => Nat\n"
      "def trigger : Nat := elim badDMotive 0 0\n", "TYPE_MISMATCH"))
    return 0;
  /* S4-3: rule_glue_elem must not leak outer GlueRec or override nested Glue. */
  if (!check_inline(
      "def nestedPlain : Glue Nat i1 (fun (_ : I) => [ i1 -> pack Nat (idEquiv Nat) ]) :=\n"
      "  glue (fun (_ : I) => [ i1 -> glue (fun (_ : I) => [ i1 -> 7 ]) 7 ]) 7\n", "TYPE_INFER") ||
      !check_inline(
      "def S : Type 0 := Sum Unit Unit\n"
      "def swap : S -> S := fun s => either (fun u => inr u) (fun u => inl u) s\n"
      "def swapInv : (s : S) -> Path S (swap (swap s)) s :=\n"
      "  fun s => elim (fun z => Path S (swap (swap z)) z) (fun a => refl) (fun b => refl) s\n"
      "def swapEquiv : Equiv S S := isoToEquiv S S swap swap swapInv swapInv\n"
      "def inner : Type 0 := Glue S i1 (fun (_ : I) => [ i1 -> pack S (idEquiv S) ])\n"
      "def outer : Type 0 := Glue S i1 (fun (_ : I) => [ i1 -> pack inner swapEquiv ])\n"
      "def validInInner : outer :=\n"
      "  glue (fun (_ : I) => [ i1 -> glue (fun (_ : I) => [ i1 -> inl unit ]) (inl unit) ]) (inr unit)\n", NULL) ||
      !check_inline(
      "def S : Type 0 := Sum Unit Unit\n"
      "def swap : S -> S := fun s => either (fun u => inr u) (fun u => inl u) s\n"
      "def swapInv : (s : S) -> Path S (swap (swap s)) s :=\n"
      "  fun s => elim (fun z => Path S (swap (swap z)) z) (fun a => refl) (fun b => refl) s\n"
      "def swapEquiv : Equiv S S := isoToEquiv S S swap swap swapInv swapInv\n"
      "def inner : Type 0 := Glue S i1 (fun (_ : I) => [ i1 -> pack S (idEquiv S) ])\n"
      "def outer : Type 0 := Glue S i1 (fun (_ : I) => [ i1 -> pack inner swapEquiv ])\n"
      "def invalidInInner : outer :=\n"
      "  glue (fun (_ : I) => [ i1 -> glue (fun (_ : I) => [ i1 -> inl unit ]) (inr unit) ]) (inr unit)\n", "GLUE_BOUNDARY"))
    return 0;
  /* S3-5 + S4-6: FACE_LIMIT and SYSTEM_LIMIT must survive Fin 2 and Glue checks. */
  if (!check_inline(
      "def overFace : (a b c d e h i : I) -> (x : Fin 2) -> Nat :=\n"
      "  fun a b c d e h i x =>\n"
      "    hcomp Nat ((is0 a \\/ is1 a) /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i))\n"
      "      (fun v => [ (is0 a \\/ is1 a) /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) -> 0,\n"
      "                  (is0 a \\/ is1 a) /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) -> 0,\n"
      "                  (is0 a \\/ is1 a) /\\ (is0 b \\/ is1 b) /\\ (is0 c \\/ is1 c) /\\ (is0 d \\/ is1 d) /\\ (is0 e \\/ is1 e) /\\ (is0 h \\/ is1 h) /\\ (is0 i \\/ is1 i) -> 0 ]) 0\n", "FACE_LIMIT") ||
      !over_sys_check())
    return 0;
  /* S5-1: fill_body on Type 0 must refuse absurd Path Nat 2 1, compute sym twist, and handle stable face. */
  if (!check_inline(
      "def swapPair : Prod Nat Nat -> Prod Nat Nat := fun x => pair (second x) (first x)\n"
      "def twist : Path (Type 0) (Prod Nat Nat) (Prod Nat Nat) :=\n"
      "  ua (Prod Nat Nat) (Prod Nat Nat) (isoToEquiv (Prod Nat Nat) (Prod Nat Nat) swapPair swapPair (fun p => refl) (fun p => refl))\n"
      "def idGlue : Path (Type 0) (Prod Nat Nat) (Prod Nat Nat) := ua (Prod Nat Nat) (Prod Nat Nat) (idEquiv (Prod Nat Nat))\n"
      "def sq : (i j : I) -> Type 0 := fun i j => hfill (Type 0) i0 j (is0 i) (fun k => [ is0 i -> twist @ k ]) (idGlue @ i1)\n"
      "def absurd : Path Nat 2 1 := fun j => first (coe (fun i => sq i j) i0 i1 (coe (fun k => twist @ k) i1 j (pair 1 2)))\n", "PATH_END") ||
      !eval_inline(
      "def swapPair : Prod Nat Nat -> Prod Nat Nat := fun x => pair (second x) (first x)\n"
      "def twist : Path (Type 0) (Prod Nat Nat) (Prod Nat Nat) :=\n"
      "  ua (Prod Nat Nat) (Prod Nat Nat) (isoToEquiv (Prod Nat Nat) (Prod Nat Nat) swapPair swapPair (fun p => refl) (fun p => refl))\n"
      "def idGlue : Path (Type 0) (Prod Nat Nat) (Prod Nat Nat) := ua (Prod Nat Nat) (Prod Nat Nat) (idEquiv (Prod Nat Nat))\n"
      "def stuck : Nat := first (coe (fun i => sym twist @ i) i0 i1 (pair 1 2))\n"
      "law def symTwistLaw : Path Nat stuck 2 := refl\n"
      "def stableSq : (k j : I) -> Type 0 := fun k j => hfill (Type 0) i0 j (is0 k) (fun m => [ is0 k -> twist @ m ]) (idGlue @ i1)\n"
      "def stableCoe : (k : I) -> stableSq k i0 -> stableSq k i1 := fun k x => coe (fun j => stableSq k j) i0 i1 x\n",
      "stuck", "2\n"))
    return 0;
  /* S5-2: guarded VAL_LAM / VAL_PLAM conversion and conv_pathp line-first check. */
  if (!check_inline(
      "def k : (A : Type 0) -> A -> Nat -> Nat := fun A a n => n\n"
      "def valid : Path (Nat -> Nat) (k (Nat -> Nat) (fun z => z)) (k Nat 0) := refl\n"
      "def valid2 : Path (Nat -> Nat)\n"
      "  (k ((i : I) -> Nat) (fun i => hcomp Nat (is0 i) (fun (_ : I) => [ is0 i -> 0 ]) 0))\n"
      "  (k (Nat -> Nat) (fun n => natSub n 1)) := refl\n", NULL) ||
      !check_inline(
      "def bad : Path (Nat -> Nat) (fun x => x) (fun x => x) -> Path Nat 0 0 := fun p => p\n", "TYPE_MISMATCH"))
    return 0;
  /* S5-3: substitution-stable transp and coe on PathP. */
  if (!check_inline(
      "def t1 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> (k : I) -> Path Nat (q @ k) (q @ k) :=\n"
      "  fun q p k => transp (fun i => Path Nat (q @ (i /\\ k)) (q @ (i /\\ k))) (is0 k) p\n"
      "def w1 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> (k : I) -> Path (Path Nat (q @ k) (q @ k)) (t1 q p k) (t1 q p k) :=\n"
      "  fun q p k => refl\n"
      "def eta1 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> Path (Path Nat 0 0) p p := fun q p i => w1 q p i0 @ i\n"
      "def t2 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> (k : I) -> Path Nat (q @ k) (q @ k) :=\n"
      "  fun q p k => coe (fun i => Path Nat (q @ (i /\\ k)) (q @ (i /\\ k))) i0 i1 p\n"
      "def w2 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> (k : I) -> Path (Path Nat (q @ k) (q @ k)) (t2 q p k) (t2 q p k) :=\n"
      "  fun q p k => refl\n"
      "def eta2 : (q : Path Nat 0 0) -> (p : Path Nat 0 0) -> Path (Path Nat 0 0) p p := fun q p i => w2 q p i0 @ i\n", NULL))
    return 0;
  /* S5-4, S5-5, S5-6: Glue branch restriction, disjunctive Glue keys, and CLOS_SYS_* glue walls. */
  {
    static const char glue_suite[] =
      "def e2 : Equiv (Prod Unit Nat) Nat :=\n"
      "  isoToEquiv (Prod Unit Nat) Nat (fun p => second p) (fun n => pair unit n) (fun n => refl)\n"
      "    (fun p => elim (fun (u : Unit) => Path (Prod Unit Nat) (pair unit (second p)) (pair u (second p))) refl (first p))\n"
      "def G : (j : I) -> Type 0 := fun j => Glue Nat (is0 j) (fun (_ : I) => [ is0 j -> pack (Prod Unit Nat) e2 ])\n"
      "def hPart : (j : I) -> G j := fun j => hcomp (G j) (is1 j) (fun (_ : I) => [ is1 j -> 0 ]) (glue (fun (_ : I) => [ is0 j -> pair unit 0 ]) 0)\n"
      "def okPart : (j : I) -> Path (G j) (hPart j) (hPart j) := fun j => refl\n"
      "def G2 : (j i : I) -> Type 0 := fun j i => Glue Nat (is0 j \\/ (is1 j /\\ is1 i))\n"
      "  (fun (_ : I) => [ is0 j -> pack Nat (idEquiv Nat), (is1 j /\\ is1 i) -> pack (Prod Unit Nat) e2 ])\n"
      "def hCoe : (j : I) -> G2 j i0 -> G2 j i1 := fun j x => coe (fun i => G2 j i) i0 i1 x\n"
      "def xMeet : (a b : I) -> G (a /\\ b) := fun a b => glue (fun (_ : I) => [ is0 a -> pair unit 0, is0 b -> pair unit 0 ]) 0\n"
      "def hMeet : (a b c : I) -> G (a /\\ b) := fun a b c => hcomp (G (a /\\ b)) (is0 c) (fun (_ : I) => [ is0 c -> xMeet a b ]) (xMeet a b)\n"
      "def okMeet : (a b c : I) -> Path (G (a /\\ b)) (hMeet a b c) (hMeet a b c) := fun a b c => refl\n"
      "def xWall : (j : I) -> G j := fun j => glue (fun (_ : I) => [ is0 j -> pair unit 0 ]) 0\n"
      "def hWall : (j : I) -> Prod Unit Nat := fun j => hcomp (Prod Unit Nat) (is0 j) (fun (_ : I) => [ is0 j -> xWall j ]) (pair unit 0)\n"
      "def okWall : (j : I) -> Path (Prod Unit Nat) (hWall j) (hWall j) := fun j => refl\n";
    char *eval_part[] = {"langc", "eval", "build/audit.lang", "hPart"};
    char *eval_wall[] = {"langc", "eval", "build/audit.lang", "hWall"};
    if (!check_inline(glue_suite, NULL) ||
        !invoke(eval_part, 4, 0, NULL, NULL, NULL) ||
        !invoke(eval_wall, 4, 0, NULL, NULL, NULL))
      return 0;
  }
  /* S5-7: coe for Fin, AddFits, and MulFits preserves closed scalar Nat canonicity. */
  if (!eval_inline(
      "def r : Path Nat 2 2 := refl\n"
      "def p : Path Nat 2 2 := sym r\n"
      "def okAdd : Nat := natAdd 2 2 (coe (fun i => AddFits (p @ i) 2) i0 i1 fits)\n"
      "def okMul : Nat := natMul 2 2 (coe (fun i => MulFits (p @ i) 2) i0 i1 fits)\n"
      "def okFin : Nat := finValue 2 (coe (fun i => Fin (p @ i)) i0 i1 0)\n"
      "law def addLaw : Path Nat okAdd 4 := refl\n"
      "law def mulLaw : Path Nat okMul 4 := refl\n"
      "law def finLaw : Path Nat okFin 0 := refl\n", "okAdd", "4\n"))
    return 0;
  /* S5-8: print_name_taken must avoid capturing dimension and face builtins. */
  {
    static const char *const shadow_tests[] = {
      "def mk : (i : I) -> Path Nat 0 0 -> Nat := fun i p => hcomp Nat (is0 i) (fun j => [ is0 i -> p @ j ]) 0\n"
      "def original : (i : I) -> (is0 : Path Nat 0 0) -> Nat := fun i is0 => mk i is0\n",
      "def mk : (i : I) -> Path Nat 0 0 -> Nat := fun i p => hcomp Nat (is1 i) (fun j => [ is1 i -> p @ j ]) 0\n"
      "def original : (i : I) -> (is1 : Path Nat 0 0) -> Nat := fun i is1 => mk i is1\n",
      "def mk : (d : D) -> Path Nat 0 0 -> Nat := fun d p => hcomp Nat (dir0 d) (fun j => [ dir0 d -> p @ j ]) 0\n"
      "def original : (d : D) -> (dir0 : Path Nat 0 0) -> Nat := fun d dir0 => mk d dir0\n",
      "def mk : (d : D) -> Path Nat 0 0 -> Nat := fun d p => hcomp Nat (dir1 d) (fun j => [ dir1 d -> p @ j ]) 0\n"
      "def original : (d : D) -> (dir1 : Path Nat 0 0) -> Nat := fun d dir1 => mk d dir1\n",
      "def mk : (d : D) -> ((x : D) -> Nat) -> Nat := fun d f => natSub (f (reverse d)) (natSub (f d0) (natSub (f d1) (natSub (f both) (f neither))))\n"
      "def original : (d : D) -> ((x : D) -> Nat) -> (d0 d1 both neither reverse : Nat) -> Nat := fun d f d0 d1 both neither reverse => mk d f\n"
    };
    static const char *const shadow_types[] = {
      "(i : I) -> Path Nat 0 0 -> Nat",
      "(i : I) -> Path Nat 0 0 -> Nat",
      "(d : D) -> Path Nat 0 0 -> Nat",
      "(d : D) -> Path Nat 0 0 -> Nat",
      "(d : D) -> ((x : D) -> Nat) -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat"
    };
    size_t si;
    for (si = 0; si < sizeof shadow_tests / sizeof shadow_tests[0]; si++) {
      static char nf[TEXT_MAX];
      char *path = "build/printer-law.lang";
      char *args[] = {"langc", "eval", path, "original"};
      FILE *f;
      int wn;
      if (!write_source(path, shadow_tests[si]) || !invoke(args, 4, 0, NULL, NULL, nf))
        return 0;
      f = fopen(path, "ab");
      if (f == NULL)
        return 0;
      wn = fprintf(f, "law def prints : Path (%s) original (%s) := refl\n", shadow_types[si], nf);
      if (fclose(f) != 0 || wn <= 0 || !check(path, NULL))
        return 0;
    }
  }
  return 1;
}

/* Second-pass audit regressions (F1-F10). */
static int second_pass_regressions(void) {
  static char src[TEXT_MAX];
  char *path = "build/audit2.lang";
  int pos;
  int i;
  /* F1: grouped VAL_PI binders cannot push quote_value past probe_lvl to capture GlueRec. */
  pos = snprintf(src, sizeof src,
    "def r : Path Flag flagYes flagYes := refl\n"
    "def oneNZ : NonZero Nat := 1\n"
    "def e : Path Flag flagYes flagNo -> Equiv Nat (NonZero Nat) := fun d => equivAlong (fun i => flagIf (d @ i) Nat (NonZero Nat)) i0 i1\n"
    "def W100 : Type 0 -> Type 0 := fun A => (");
  for (i = 0; i < 100; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "x%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> A\n"
    "def c100 : (A : Type 0) -> A -> W100 A := fun A a => fun (");
  for (i = 0; i < 100; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "x%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) => a\n"
    "def W20 : Type 0 -> Type 0 := fun A => (");
  for (i = 0; i < 20; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "y%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> A\n"
    "def c20 : (A : Type 0) -> A -> W20 A := fun A a => fun (");
  for (i = 0; i < 20; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "y%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) => a\n"
    "def B : Path Flag flagYes flagNo -> Type 0 := fun d => (x320 : Nat) -> (df : Path Flag flagYes flagYes) -> "
    "Glue (NonZero Nat) i1 (fun (_ : I) => [ i1 -> pack Nat (e d) ]) -> NonZero Nat\n"
    "def B2 : Type 0 := (x320 : Nat) -> (df : Path Flag flagYes flagYes) -> Nat -> NonZero Nat\n"
    "def g : (d : Path Flag flagYes flagNo) -> W100 (W100 (W100 (W20 (B d)))) :=\n"
    "  fun d => c100 (W100 (W100 (W20 (B d)))) (c100 (W100 (W20 (B d))) (c100 (W20 (B d)) (c20 (B d) (fun x320 df v => oneNZ))))\n"
    "def h : Unit -> W100 (W100 (W100 (W20 B2))) :=\n"
    "  fun u => c100 (W100 (W100 (W20 B2))) (c100 (W100 (W20 B2)) (c100 (W20 B2) (c20 B2 (fun x320 df v => oneNZ))))\n"
    "def s : Sum (Path Flag flagYes flagNo) Unit := inr unit\n"
    "def forgedZero : NonZero Nat := (option (");
  for (i = 0; i < 11; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "first (pair (");
  pos += snprintf(src + pos, sizeof src - (size_t)pos, "either g h s");
  for (i = 0; i < 321; i++) {
    if (i % 30 == 0)
      pos += snprintf(src + pos, sizeof src - (size_t)pos, ") 0)");
    pos += snprintf(src + pos, sizeof src - (size_t)pos, " 0");
  }
  pos += snprintf(src + pos, sizeof src - (size_t)pos, " r) (fun x => fun v => unglue v) (some r)) 0\n");
  if (pos <= 0 || (size_t)pos >= sizeof src)
    return 0;
  if (!write_source(path, src) || !check(path, "TYPE_MISMATCH"))
    return 0;

  /* F2: GlueRec preservation across phi = i0 universe fill, phi = i1 fill, and nested at_cap fills. */
  if (!write_source(path,
        "def swapPair : Prod Nat Nat -> Prod Nat Nat := fun x => pair (second x) (first x)\n"
        "def swapEquiv : Equiv (Prod Nat Nat) (Prod Nat Nat) :=\n"
        "  isoToEquiv (Prod Nat Nat) (Prod Nat Nat) swapPair swapPair (fun p => refl) (fun p => refl)\n"
        "def G : (j : I) -> Type 0 :=\n"
        "  fun j => Glue (Prod Nat Nat) (is1 j) (fun (_ : I) => [ is1 j -> pack (Prod Nat Nat) swapEquiv ])\n"
        "def A : (j : I) -> Type 0 := fun j => hfill (Type 0) i0 j i0 (fun (_ : I) => []) (G j)\n"
        "def H : (j : I) -> Type 0 := fun j => hfill (Type 0) i0 j i1 (fun (_ : I) => [ i1 -> G j ]) (G j)\n"
        "def H2 : (k j : I) -> Type 0 := fun k j => hfill (Type 0) i0 i0 (is0 k) (fun (_ : I) => [ is0 k -> H j ]) (H j)\n"
        "def checkA : Path Nat (first (coe (fun j => A j) i0 i1 (pair 1 2))) 2 := refl\n"
        "def checkH : Path Nat (first (coe (fun j => H j) i0 i1 (pair 1 2))) 2 := refl\n"
        "def checkH2 : (k : I) -> Path Nat (first (coe (fun j => H2 k j) i0 i1 (pair 1 2))) 2 := fun k => refl\n"
        "def eqAG : Path ((j : I) -> Type 0) A G := refl\n"
        "def eqHG : Path ((j : I) -> Type 0) H G := refl\n") ||
      !check(path, NULL))
    return 0;
  if (!write_source(path,
        "def swapPair : Prod Nat Nat -> Prod Nat Nat := fun x => pair (second x) (first x)\n"
        "def swapEquiv : Equiv (Prod Nat Nat) (Prod Nat Nat) :=\n"
        "  isoToEquiv (Prod Nat Nat) (Prod Nat Nat) swapPair swapPair (fun p => refl) (fun p => refl)\n"
        "def G : (j : I) -> Type 0 :=\n"
        "  fun j => Glue (Prod Nat Nat) (is1 j) (fun (_ : I) => [ is1 j -> pack (Prod Nat Nat) swapEquiv ])\n"
        "def A : (j : I) -> Type 0 := fun j => hfill (Type 0) i0 j i0 (fun (_ : I) => []) (G j)\n"
        "def badA : Path Nat (first (coe (fun j => A j) i0 i1 (pair 1 2))) 1 := refl\n") ||
      !check(path, "PATH_END"))
    return 0;
  if (!write_source(path,
        "def swapPair : Prod Nat Nat -> Prod Nat Nat := fun x => pair (second x) (first x)\n"
        "def swapEquiv : Equiv (Prod Nat Nat) (Prod Nat Nat) :=\n"
        "  isoToEquiv (Prod Nat Nat) (Prod Nat Nat) swapPair swapPair (fun p => refl) (fun p => refl)\n"
        "def G : (j : I) -> Type 0 :=\n"
        "  fun j => Glue (Prod Nat Nat) (is1 j) (fun (_ : I) => [ is1 j -> pack (Prod Nat Nat) swapEquiv ])\n"
        "def H : (j : I) -> Type 0 := fun j => hfill (Type 0) i0 j i1 (fun (_ : I) => [ i1 -> G j ]) (G j)\n"
        "def badH : Path Nat (first (coe (fun j => H j) i0 i1 (pair 1 2))) 1 := refl\n") ||
      !check(path, "PATH_END"))
    return 0;

  /* F3: grouped lambda crossing VAL_PI -> VAL_PATHP emits exact binder count and no UB on error. */
  if (!write_source(path,
        "def f : (a : I) -> Path Nat 0 0 := fun (a i : I) => 0\n"
        "def ok : Nat := (f i0) @ i0\n"
        "def okLaw : Path Nat ok 0 := refl\n") ||
      !check(path, NULL) ||
      !eval_case(path, "ok", NULL, 0, NULL, "0\n"))
    return 0;
  if (!write_source(path,
        "def bad : (a : I) -> Path Nat 0 1 := fun (a i : I) => 0\n") ||
      !check(path, "PATH_END"))
    return 0;

  /* F5: has_large_univ cannot fail open past CHECK_DEPTH_LIMIT or on grouped Pi. */
  if (!write_source(path,
        "def T : (x : fold (fun A => Prod Nat A) (Type 1) 193) -> Path (fold (fun A => Prod Nat A) (Type 1) 193) x x := fun x => refl\n"
        "def bypass : (x : fold (fun A => Prod Nat A) (Type 1) 193) -> Path (fold (fun A => Prod Nat A) (Type 1) 193) x x := fun x => sym (T x)\n") ||
      !check(path, "HCOMP_UNIVERSE"))
    return 0;
  pos = snprintf(src, sizeof src, "def p : (x : (");
  for (i = 0; i < 193; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "a%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> Type 1) -> Path ((");
  for (i = 0; i < 193; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "a%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> Type 1) x x := fun x => refl\n"
    "def bad : (x : (");
  for (i = 0; i < 193; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "a%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> Type 1) -> Path ((");
  for (i = 0; i < 193; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "a%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Nat) -> Type 1) x x := fun x => sym (p x)\n");
  if (pos <= 0 || (size_t)pos >= sizeof src)
    return 0;
  if (!write_source(path, src) || !check(path, "HCOMP_UNIVERSE"))
    return 0;

  /* F6: face-dependent nested Glue branches reduce cleanly in glue_fill/glue_coe. */
  if (!write_source(path,
        "def e2 : Equiv (Prod Unit Nat) Nat :=\n"
        "  isoToEquiv (Prod Unit Nat) Nat (fun p => second p) (fun n => pair unit n) (fun n => refl)\n"
        "    (fun p => elim (fun (u : Unit) => Path (Prod Unit Nat) (pair unit (second p)) (pair u (second p))) refl (first p))\n"
        "def G_inner : (j : I) -> Type 0 := fun j => Glue Nat (is0 j) (fun (_ : I) => [ is0 j -> pack (Prod Unit Nat) e2 ])\n"
        "def G_outer : (j : I) -> Type 0 := fun j => Glue Nat (is0 j) (fun (_ : I) => [ is0 j -> pack (G_inner j) e2 ])\n"
        "def x : (j : I) -> G_outer j := fun j => glue (fun (_ : I) => [ is0 j -> pair unit 0 ]) 0\n"
        "def h2 : (j k : I) -> G_outer j := fun j k => hcomp (G_outer j) (is0 k) (fun (_ : I) => [ is0 k -> x j ]) (x j)\n"
        "def ok : (j k : I) -> Path (G_outer j) (h2 j k) (h2 j k) := fun j k => refl\n") ||
      !check(path, NULL))
    return 0;

  /* F7: glue_restrict reduces OP_GLUE_ELEM to base when face_meet(key, phi) == i0. */
  if (!write_source(path,
        "def e_inv : Equiv Nat (Prod Unit Nat) :=\n"
        "  isoToEquiv Nat (Prod Unit Nat) (fun n => pair unit n) (fun p => second p)\n"
        "    (fun p => elim (fun (u : Unit) => Path (Prod Unit Nat) (pair unit (second p)) (pair u (second p))) refl (first p))\n"
        "    (fun n => refl)\n"
        "def G : (j : I) -> Type 0 := fun j => Glue (Prod Unit Nat) (is0 j) (fun (_ : I) => [ is0 j -> pack Nat e_inv ])\n"
        "def x : (j : I) -> G j := fun j => glue (fun (_ : I) => [ is0 j -> 0 ]) (pair unit 0)\n"
        "def h : (j : I) -> Prod Unit Nat :=\n"
        "  fun j => (fun (v : G j) (q : Path (G j) (x j) v) =>\n"
        "    hcomp (Prod Unit Nat) (is1 j) (fun k => [ is1 j -> q @ k ]) (pair unit 0)) (x j) refl\n"
        "def ok : (j : I) -> Path (Prod Unit Nat) (h j) (h j) := fun j => refl\n") ||
      !check(path, NULL))
    return 0;

  /* F8: all_walls_constant before glue_fill + Glue eta + compound val_transp propagation. */
  if (!write_source(path,
        "def e2 : Equiv (Prod Unit Nat) Nat :=\n"
        "  isoToEquiv (Prod Unit Nat) Nat (fun p => second p) (fun n => pair unit n) (fun n => refl)\n"
        "    (fun p => elim (fun (u : Unit) => Path (Prod Unit Nat) (pair unit (second p)) (pair u (second p))) refl (first p))\n"
        "def G : (j : I) -> Type 0 := fun j => Glue Nat (is0 j) (fun (_ : I) => [ is0 j -> pack (Prod Unit Nat) e2 ])\n"
        "def x0 : (j : I) -> G j := fun j => glue (fun (_ : I) => [ is0 j -> pair unit 0 ]) 0\n"
        "def t2 : (j k : I) -> (q : Path (G j) (x0 j) (x0 j)) -> (p : Path (G j) (x0 j) (x0 j)) -> Path (G j) (q @ k) (q @ k) :=\n"
        "  fun j k q p => coe (fun i => Path (G j) (q @ (i /\\ k)) (q @ (i /\\ k))) i0 i1 p\n"
        "def w2 : (j k : I) -> (q : Path (G j) (x0 j) (x0 j)) -> (p : Path (G j) (x0 j) (x0 j)) ->\n"
        "  Path (Path (G j) (q @ k) (q @ k)) (t2 j k q p) (t2 j k q p) := fun j k q p => refl\n"
        "def eta2 : (j : I) -> (q : Path (G j) (x0 j) (x0 j)) -> (p : Path (G j) (x0 j) (x0 j)) ->\n"
        "  Path (Path (G j) (x0 j) (x0 j)) p p := fun j q p i => w2 j i0 q p @ i\n"
        "def tp : (j k : I) -> (q : Path (G j) (x0 j) (x0 j)) -> (p : Path (G j) (x0 j) (x0 j)) -> Prod (Path (G j) (q @ k) (q @ k)) Nat :=\n"
        "  fun j k q p => transp (fun i => Prod (Path (G j) (q @ (i /\\ k)) (q @ (i /\\ k))) Nat) (is0 k) (pair p 0)\n"
        "def tp0 : (j : I) -> (q : Path (G j) (x0 j) (x0 j)) -> (p : Path (G j) (x0 j) (x0 j)) ->\n"
        "  Path (Prod (Path (G j) (x0 j) (x0 j)) Nat) (tp j i0 q p) (pair p 0) := fun j q p => refl\n") ||
      !check(path, NULL))
    return 0;

  /* F9: grouped lambda finAll fallback preserves outer annotation without self-capture. */
  if (!write_source(path,
        "def T : Fin 2 -> Type 0 := fun x => flagIf (natEq (finValue 2 x) 0) (Fin 2) (Fin 2)\n"
        "def okGrouped : (x : Fin 2) -> T x -> Nat := fun (x y : Fin 2) => 0\n") ||
      !check(path, NULL))
    return 0;
  if (!write_source(path,
        "def T : Fin 2 -> Type 0 := fun x => flagIf (natEq (finValue 2 x) 0) Nat (Fin 2)\n"
        "def badGrouped : (x : Fin 2) -> T x -> Nat := fun (x y : Fin 2) => 0\n") ||
      !check(path, "FIN_CASE"))
    return 0;

  /* F10: partially applied 320-binder grouped function quotes in O(1) depth without EVAL_DEPTH. */
  pos = snprintf(src, sizeof src, "def big : (");
  for (i = 0; i < 320; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "x%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Unit) -> Nat := fun (");
  for (i = 0; i < 320; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "x%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Unit) => 0\n"
    "def okPartial : Path (Option ((");
  for (i = 1; i < 320; i++)
    pos += snprintf(src + pos, sizeof src - (size_t)pos, "x%d ", i);
  pos += snprintf(src + pos, sizeof src - (size_t)pos, ": Unit) -> Nat)) (some (big unit)) (some (big unit)) := refl\n");
  if (pos <= 0 || (size_t)pos >= sizeof src)
    return 0;
  if (!write_source(path, src) || !check(path, NULL))
    return 0;

  return 1;
}

static int regressions(void) {
  char *file = "build/normal.lang";
  return replay("def keep : Nat -> Nat -> Nat := fun x y => x\n"
                "def value : Unit -> Nat -> Nat -> Nat := fun u y => keep y",
                "Unit -> Nat -> Nat -> Nat", "value unit 4 9", "4\n") &&
         replay("def constant : Unit -> Flag := fun u => flagYes\n"
                "def value : Unit -> Flag := fun flagYes => constant flagYes",
                "Unit -> Flag", "flagIf (value unit) 1 2", "1\n") &&
         /* S1-4: real domain constructor, family, and field shadowing regressions. */
         replay("def constant : Unit -> Outcome Nat := fun u => staleRevision Nat\n"
                "def value : Unit -> Outcome Nat := fun staleRevision => constant staleRevision",
                "Unit -> Outcome Nat", "fold (fun x => x) 1 2 3 4 5 (value unit)", "1\n") &&
         replay("def constant : Unit -> Outcome Nat := fun u => succeeded Nat 7\n"
                "def value : Unit -> Outcome Nat := fun Outcome => constant Outcome",
                "Unit -> Outcome Nat", "fold (fun x => x) 1 2 3 4 5 (value unit)", "7\n") &&
         replay("def constant : Unit -> Outcome Nat := fun u => succeeded Nat 9\n"
                "def value : Unit -> Outcome Nat := fun successValue => constant successValue",
                "Unit -> Outcome Nat", "fold (fun x => x) 1 2 3 4 5 (value unit)", "9\n") &&
         replay("def value : Unit -> Nat -> Nat -> Nat := fun u => natSub",
                "Unit -> Nat -> Nat -> Nat", "value unit 9 4", "5\n") &&
         binders() && print_laws() &&
         write_source(file, "def input : Sum Nat Nat := inl 7\n"
                     "def output : Sum Nat Flag := bind input (fun x => inr flagYes)\n"
                     "def right : Sum Nat Nat := inr 7\n"
                     "def mapped : Sum Nat Flag := bind right (fun x => inr flagYes)") &&
         eval_case(file, "output", NULL, 0, NULL, "inl 7\n") &&
         eval_case(file, "mapped", NULL, 0, NULL, "inr flagYes\n") &&
         write_source(file, "def value : List Nat := fold (fun xs => cons 18446744073709551615 xs) nil 4096\n") &&
         eval_case(file, "value", NULL, 1, "EVAL_PRINT", "") &&
         cli_checks() && audit_regressions() && second_pass_regressions();
}

int main(int argc, char **argv) {
  int i, j, k;
  if (!prepare())
    return 1;
  for (i = 1; i < argc && strcmp(argv[i], "--") != 0; i++)
    if (!check(argv[i], NULL) || !ir_abi_parity(argv[i]))
      return 1;
  if (i < 2 || i + 1 >= argc)
    return 2;
  for (j = i + 1; j < argc && strcmp(argv[j], "--") != 0; j++)
    continue;
  if (j == i + 1 || j >= argc - 1)
    return 2;
  for (k = j + 1; k < argc && strcmp(argv[k], "--") != 0; k++)
    continue;
  if (k == j + 1 || k >= argc - 1)
    return 2;
  printf("checked %d positive guest files\n", i - 1);
  if (!refusals("test/s2/refuse/expect.txt", "test/s2/refuse/", 1, j - i - 1, argv + i + 1) ||
      !refusals("test/s3/refuse/expect.txt", "test/s3/refuse/", 1, k - j - 1, argv + j + 1) ||
      !refusals("test/s6/refuse/expect.txt", "test/s6/refuse/", 1, argc - k - 1, argv + k + 1) ||
      !search_overlays() || !execution_overlays() ||
      !refusals("test/parse/expect.txt", "test/parse/", 0, 0, NULL) ||
      !refusals("test/check/expect.txt", "test/check/", 0, 0, NULL) ||
      !refusals("test/legacy.txt", "", 0, 0, NULL) ||
      !boundary_checks() || !sentinel() || !argument_checks() || !interface_checks() || !regressions())
    return 1;
  puts("driver, refusal preservation, evaluation and printer checks passed");
  return 0;
}
