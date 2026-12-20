/* Round trips run via the public driver. Compare two independent databases
   after re-elaborating the canonical view with no access to original text. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sqlite3.h>
#include "driver.h"

static int run(int argc, char **argv, const char *expect, const char *view, int quiet) {
  FILE *out = view ? fopen(view, "wb") : tmpfile();
  FILE *err = tmpfile();
  int ok = 0, status;
  char line[1024] = "";
  if (out && err) {
    status = langc_run(argc, argv, out, err);
    if (fflush(err) == 0 && !fseek(err, 0, SEEK_SET)) {
      if (fgets(line, sizeof line, err) == NULL && ferror(err)) ok = 0;
      else ok = expect ? status == 1 && strstr(line, expect) != NULL : status == 0 && !*line;
    }
    if (ok && quiet && (fflush(out) != 0 || ftell(out) != 0)) ok = 0;
    if (!ok) fprintf(stderr, "got exit %d, expected %s: %s\n", status, expect ? expect : "success", line);
  }
  if (out && fclose(out) != 0) ok = 0;
  if (err && fclose(err) != 0) ok = 0;
  return ok;
}

static int match_counts(const char *path, char *source) {
  sqlite3 *db = NULL;
  char *args[] = {"langc", "check", "--json", source, NULL};
  FILE *out = tmpfile(), *err = tmpfile();
  char line[1024];
  sqlite3_stmt *q = NULL;
  int ok = out && err && !langc_run(4, args, out, err) && !fflush(err) && ftell(err) == 0 &&
    !fflush(out) && !fseek(out, 0, SEEK_SET) && fgets(line, sizeof line, out) &&
    strchr(line, '\n') && fgetc(out) == EOF && !ferror(out) &&
    sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
    sqlite3_prepare_v2(db,
      "SELECT json_type(?1,'$.ok')='true' AND json_array_length(?1,'$.diagnostics')=0 "
      "AND json_extract(?1,'$.counts.parsed')=count(*) "
      "AND json_extract(?1,'$.counts.typed')=count(*) "
      "AND json_extract(?1,'$.counts.laws_discharged')=coalesce(sum(proof),0) FROM main.names",
      -1, &q, NULL) == SQLITE_OK && sqlite3_bind_text(q, 1, line, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int(q, 0) == 1 && sqlite3_step(q) == SQLITE_DONE;
  if (sqlite3_finalize(q) != SQLITE_OK) ok = 0;
  if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
  if (out && fclose(out)) ok = 0;
  if (err && fclose(err)) ok = 0;
  if (!ok) fprintf(stderr, "JSON counts differ from the store for %s\n", source);
  return ok;
}

static int match(const char *a, const char *b) {
  sqlite3 *db = NULL;
  sqlite3_stmt *q = NULL;
  int ok = sqlite3_open_v2(a, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
           sqlite3_prepare_v2(db, "ATTACH DATABASE ?1 AS b", -1, &q, NULL) == SQLITE_OK &&
           sqlite3_bind_text(q, 1, b, -1, SQLITE_STATIC) == SQLITE_OK && sqlite3_step(q) == SQLITE_DONE;
  if (sqlite3_finalize(q) != SQLITE_OK) ok = 0;
  q = NULL;
  if (ok) {
    ok = sqlite3_prepare_v2(db,
      "SELECT a.seal=b.seal AND a.domain=b.domain AND a.library=b.library "
      "AND NOT EXISTS(SELECT * FROM main.names EXCEPT SELECT * FROM b.names) "
      "AND NOT EXISTS(SELECT * FROM b.names EXCEPT SELECT * FROM main.names) "
      "AND NOT EXISTS(SELECT * FROM main.objects EXCEPT SELECT * FROM b.objects) "
      "AND NOT EXISTS(SELECT * FROM b.objects EXCEPT SELECT * FROM main.objects) "
      "AND NOT EXISTS(SELECT * FROM main.edges EXCEPT SELECT * FROM b.edges) "
      "AND NOT EXISTS(SELECT * FROM b.edges EXCEPT SELECT * FROM main.edges) "
      "FROM main.meta a,b.meta b", -1, &q, NULL) == SQLITE_OK &&
      sqlite3_step(q) == SQLITE_ROW && sqlite3_column_int(q, 0) == 1 && sqlite3_step(q) == SQLITE_DONE;
  }
  if (sqlite3_finalize(q) != SQLITE_OK) ok = 0;
  if (!ok && db) fprintf(stderr, "round trip mismatch: %s\n", sqlite3_errmsg(db));
  if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
  return ok;
}

static int remove_db(const char *path) {
  static const char *const suffix[] = {"", "-wal", "-shm", "-journal"};
  unsigned i;
  for (i = 0; i < 4; i++) {
    char file[256];
    int n = snprintf(file, sizeof file, "%s%s", path, suffix[i]);
    if (n <= 0 || (size_t)n >= sizeof file || (unlink(file) && errno != ENOENT)) return 0;
  }
  return 1;
}

static int same_file(const char *a, const char *b) {
  FILE *x = fopen(a, "rb"), *y = fopen(b, "rb");
  int same = x && y;
  while (same) {
    int left = getc(x), right = getc(y);
    same = left == right;
    if (left == EOF) break;
  }
  if (same && (ferror(x) || ferror(y))) same = 0;
  if (x && fclose(x)) same = 0;
  if (y && fclose(y)) same = 0;
  return same;
}

static int round_trip(char *source, char *a, char *b, char *file, char *printed) {
  char *save[] = {"langc", "--db", a, "update", source, NULL};
  char *show[] = {"langc", "--db", a, "query", "view", NULL};
  char *fmt[] = {"langc", "fmt", source, NULL};
  char *again[] = {"langc", "fmt", "--check", printed, NULL};
  char *load[] = {"langc", "--db", b, "update", file, NULL};
  if (!run(5, save, NULL, NULL, 0) || !run(5, show, NULL, file, 0) ||
      !run(3, fmt, NULL, printed, 0) || !same_file(file, printed) ||
      !run(4, again, NULL, NULL, 1) || unlink(printed) ||
      !run(5, load, NULL, NULL, 0) || !match(a, b) || !match_counts(a, source)) return 0;
  return remove_db(a) && remove_db(b) && unlink(file) == 0;
}

static int refusals(char *a) {
  FILE *file = fopen("test/s4/refuse/expect.txt", "r");
  unsigned count = 0;
  char base[128], expect[64], path[256];
  char *check[] = {"langc", "check", path, NULL};
  char *save[] = {"langc", "--db", a, "update", path, NULL};
  int ok = 1;
  if (!file) return 0;
  while (fscanf(file, "%127s %63s", base, expect) == 2) {
    int n = snprintf(path, sizeof path, "test/s4/refuse/%s", base);
    if (n <= 0 || (size_t)n >= sizeof path || !run(3, check, expect, NULL, 0) ||
        !run(5, save, expect, NULL, 0) || !remove_db(a)) {
      fprintf(stderr, "unexpected refusal result at %s\n", path);
      ok = 0;
      break;
    }
    count++;
  }
  if (ferror(file) || !feof(file)) ok = 0;
  if (fclose(file) != 0) ok = 0;
  return ok && count >= 9 && printf("store refusals: %u checked in both check and update\n", count) > 0;
}

/* The short path and reason have to survive the public diagnostic,
   even when the source at the mismatched index is a long byte string. */
typedef struct {
  const char *base;
  const char *reason;
} Refusal;

static int comparison_checks(char *db, char *copy, char *output) {
  static const Refusal standalone[] = {
    {"operand", "TYPE_MISMATCH: wrongOperand: Expression operand type differs"},
    {"scope", "TYPE_MISMATCH: outsideScope: Expression scope differs"},
    {"revision", "TYPE_MISMATCH: brokenChain: transformation source revision differs"},
    {"configuration", "TYPE_MISMATCH: changedConfig: transformation source revision differs"},
    {"bindings", "PATH_END: swappedOperands:"},
    {"private-site", "REFUSE_AUTHORITY: otherSite:"},
    {"private-expression", "REFUSE_AUTHORITY: forgedTest:"},
    {"private-step", "REFUSE_AUTHORITY: fabricatedStep:"},
    {"private-proof", "REFUSE_AUTHORITY: fabricatedProof:"},
    {"claim", "TYPE_MISMATCH: moveClaim:"},
    {"destination", "TYPE_MISMATCH: switchDestination:"},
    {"proposal", "TYPE_MISMATCH: switchProposal:"},
    {"short-pin", "PATH_END: shortDigest:"},
    {"bare-pin", "TYPE_MISMATCH: uncheckedPin:"}
  };
  static const Refusal overlays[] = {
    {"missing", "PATH_END: missingIsNotSuccess:"},
    {"site", "PATH_END: siteRequired:"},
    {"rebind", "PATH_END: originalBindings:"},
    {"different", "PATH_END: differentToken:"},
    {"stale", "PATH_END: staleArtifact:"},
    {"false-plan", "PATH_END: lieAboutRule:"},
    {"false-result", "PATH_END: wrongRow:"},
    {"false-obligation", "PATH_END: droppedObservation:"},
    {"proposal-only", "TYPE_MISMATCH: unverifiedAction:"},
    {"wrong-environment", "PATH_END: incorrectBinding:"},
    {"bad-receipt", "PATH_END: emptyHistory:"},
    {"wrong-update", "TYPE_MISMATCH: wrongUpdate:"},
    {"wrong-harness", "PIN_CHANGED: frozenHarness:"},
    {"bad-grammar", "PATH_END: boundedAlternatives:"}
  };
  char path[128];
  char *check[] = {"langc", "check", path, NULL};
  char *build[] = {"langc", "build", path, "-o", output, NULL};
  char *save[] = {"langc", "--db", db, "update", path, NULL};
  char *load[] = {"langc", "--db", db, "update", "examples/bounded.lang",
                  "law", "preservation", "law", "boundedAlternatives", "law", "independentRead",
                  "harness", "frozenHarness", "grammar", "seedGrammar", "open", "boundedClaim", NULL};
  char *snapshot[] = {"langc", "--db", db, "snapshot", copy, NULL};
  char *verify[] = {"langc", "--db", db, "verify", NULL};
  const size_t direct = sizeof standalone / sizeof standalone[0];
  const size_t updates = sizeof overlays / sizeof overlays[0];
  size_t i;
  for (i = 0; i < direct; i++) {
    int n = snprintf(path, sizeof path, "test/s5/refuse/%s.lang", standalone[i].base);
    if (n <= 0 || (size_t)n >= sizeof path || !run(3, check, standalone[i].reason, NULL, 0) ||
        !run(5, build, standalone[i].reason, NULL, 0) || !run(5, save, standalone[i].reason, NULL, 0) ||
        !remove_db(db)) return 0;
  }
  if (!run(17, load, NULL, NULL, 0) || !run(5, snapshot, NULL, NULL, 0) || !match(db, copy)) return 0;
  for (i = 0; i < updates; i++) {
    int n = snprintf(path, sizeof path, "test/s5/overlays/%s.lang", overlays[i].base);
    if (n <= 0 || (size_t)n >= sizeof path || !run(5, save, overlays[i].reason, NULL, 0) ||
        !match(db, copy)) return 0;
  }
  return run(4, verify, NULL, NULL, 0) && remove_db(db) && remove_db(copy) &&
         printf("M0: %zu check/build/update refusals, %zu rejected updates with unchanged rows\n",
                direct, updates) > 0;
}

int main(int argc, char **argv) {
  char dir[] = "build/catalog-XXXXXX";
  char a[128], b[128], file[128], printed[128];
  int i;
  if (argc < 2 || !mkdtemp(dir)) return 2;
  snprintf(a, sizeof a, "%s/one", dir);
  snprintf(b, sizeof b, "%s/two", dir);
  snprintf(file, sizeof file, "%s/view.lang", dir);
  snprintf(printed, sizeof printed, "%s/fmt.lang", dir);
  for (i = 1; i < argc; i++) {
    if (!round_trip(argv[i], a, b, file, printed)) {
      fprintf(stderr, "store round trip failed at %s (%s)\n", argv[i], dir);
      return 1;
    }
  }
  if (!refusals(a) || !comparison_checks(a, b, file) || rmdir(dir)) return 1;
  return printf("store round trips: %d files, identical resolved and checked terms\n", argc - 1) > 0 ? 0 : 2;
}
