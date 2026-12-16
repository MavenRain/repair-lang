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

static int run(int argc, char **argv, const char *expect, const char *view) {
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
    if (!ok) fprintf(stderr, "got exit %d, expected %s: %s\n", status, expect ? expect : "success", line);
  }
  if (out && fclose(out) != 0) ok = 0;
  if (err && fclose(err) != 0) ok = 0;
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

static int round_trip(char *source, char *a, char *b, char *file) {
  char *save[] = {"langc", "--db", a, "update", source, NULL};
  char *show[] = {"langc", "--db", a, "query", "view", NULL};
  char *load[] = {"langc", "--db", b, "update", file, NULL};
  if (!run(5, save, NULL, NULL) || !run(5, show, NULL, file) ||
      !run(5, load, NULL, NULL) || !match(a, b)) return 0;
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
    if (n <= 0 || (size_t)n >= sizeof path || !run(3, check, expect, NULL) ||
        !run(5, save, expect, NULL) || !remove_db(a)) {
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

int main(int argc, char **argv) {
  char dir[] = "build/catalog-XXXXXX";
  char a[128], b[128], file[128];
  int i;
  if (argc < 2 || !mkdtemp(dir)) return 2;
  snprintf(a, sizeof a, "%s/one", dir);
  snprintf(b, sizeof b, "%s/two", dir);
  snprintf(file, sizeof file, "%s/view.lang", dir);
  for (i = 1; i < argc; i++) {
    if (!round_trip(argv[i], a, b, file)) {
      fprintf(stderr, "store round trip failed at %s (%s)\n", argv[i], dir);
      return 1;
    }
  }
  if (!refusals(a) || rmdir(dir)) return 1;
  return printf("store round trips: %d files, identical resolved and checked terms\n", argc - 1) > 0 ? 0 : 2;
}
