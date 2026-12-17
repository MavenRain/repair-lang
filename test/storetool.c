/* Use the real command driver and independent SQLite connections. */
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
#include <sys/stat.h>
#include <unistd.h>
#include <sqlite3.h>
#include "driver.h"
#include "store/hash.h"
#include "store/internal.h"

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "storetool line %d: %s\n", __LINE__, #x); return 0; } } while (0)

typedef struct {
  char dir[128], db[160], delta[160], snap[160], copy[160];
  char out[65536], err[2048];
} Fixture;

static int capture(FILE *stream, char *dst, size_t size) {
  size_t n;
  if (fflush(stream) != 0 || fseek(stream, 0, SEEK_SET) != 0) return 0;
  n = fread(dst, 1, size - 1, stream);
  dst[n] = 0;
  return fgetc(stream) == EOF && !ferror(stream);
}

static int command(Fixture *f, int expected, const char *part, char **args) {
  char *argv[40];
  int argc = 3, status, ok;
  FILE *out = tmpfile(), *err = tmpfile();
  if (out == NULL || err == NULL) {
    if (out != NULL) fclose(out);
    if (err != NULL) fclose(err);
    return 0;
  }
  argv[0] = "langc";
  argv[1] = "--db";
  argv[2] = f->db;
  while (*args != NULL && argc < 39) argv[argc++] = *args++;
  argv[argc] = NULL;
  status = langc_run(argc, argv, out, err);
  ok = *args == NULL && capture(out, f->out, sizeof f->out) && capture(err, f->err, sizeof f->err);
  if (fclose(out) != 0) ok = 0;
  if (fclose(err) != 0) ok = 0;
  if (!ok || status != expected || strstr(status == 0 ? f->out : f->err, part) == NULL) {
    fprintf(stderr, "%s wanted exit %d and [%s], got %d: %.500s %.500s\n",
            argv[3], expected, part, status, f->out, f->err);
    return 0;
  }
  return 1;
}

#define RUN(code, part, ...) REQUIRE(command(f, code, part, (char *[]){__VA_ARGS__, NULL}))

static int change(Fixture *f, const char *source) {
  FILE *out = fopen(f->delta, "wb");
  int ok;
  REQUIRE(out != NULL);
  ok = fputs(source, out) != EOF;
  return fclose(out) == 0 && ok;
}

static int sql_int(sqlite3 *db, const char *sql, int expected) {
  sqlite3_stmt *s = NULL;
  int ok = sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK &&
           sqlite3_step(s) == SQLITE_ROW && sqlite3_column_type(s, 0) == SQLITE_INTEGER &&
           sqlite3_column_int64(s, 0) == expected && sqlite3_step(s) == SQLITE_DONE;
  if (!ok) fprintf(stderr, "expected %d from %s: %s\n", expected, sql, sqlite3_errmsg(db));
  return sqlite3_finalize(s) == SQLITE_OK && ok;
}

static int answers(Fixture *f, char *root, int revision) {
  char want[32], indexed[64];
  REQUIRE(snprintf(want, sizeof want, "%d\n", revision) > 0);
  RUN(0, want, "query", "revision");
  RUN(0, "Nat", "query", "type", root);
  {
    char *key = strchr(f->out, '\t');
    char signature[HASH_CHARS + 1];
    REQUIRE(key && strlen(++key) == HASH_CHARS + 1);
    memcpy(signature, key, HASH_CHARS);
    signature[HASH_CHARS] = 0;
    REQUIRE(valid_hash(signature));
    RUN(0, "forwarded", "query", "signature", signature);
    REQUIRE(strstr(f->out, root) && !strstr(f->out, "keepIndex"));
  }
  RUN(0, "forwarded", "query", "callers", root);
  REQUIRE(strstr(f->out, "otherEdge") && strstr(f->out, "boundedIndex") &&
          strstr(f->out, "keepIndex") && !strstr(f->out, "checkProof"));
  RUN(0, "checkProof", "query", "dependents", root);
  REQUIRE(strstr(f->out, "checkTest") && strstr(f->out, "checkContract") &&
          strstr(f->out, "ordinaryProof") && !strstr(f->out, "fixedClaim"));
  RUN(0, "forwarded", "query", "signature", root);
  REQUIRE(strstr(f->out, root) && strstr(f->out, "otherEdge") && !strstr(f->out, "boundedIndex"));
  RUN(0, "forwarded", "query", "signature", "Nat");
  REQUIRE(strstr(f->out, root) && !strstr(f->out, "boundedIndex"));
  REQUIRE(snprintf(indexed, sizeof indexed, "Fin %s", root) > 0);
  RUN(0, "boundedIndex", "query", "signature", indexed);
  REQUIRE(strstr(f->out, "keepIndex") && !strstr(f->out, "harnessInput"));
  RUN(0, "pending", "query", "obligations", "open");
  REQUIRE(!strstr(f->out, "checkProof"));
  RUN(0, "checkProof", "query", "obligations", "passed");
  REQUIRE(strstr(f->out, "ordinaryProof") && strstr(f->out, "checkContract") &&
          strstr(f->out, "checkTest") && !strstr(f->out, "pending"));
  RUN(0, "testHarness", "query", "pins");
  REQUIRE(strstr(f->out, "fixedClaim") && strstr(f->out, "grammarData") && strstr(f->out, "sha256:"));
  return 1;
}

static int standalone(const char *path) {
  static const char *const suffix[] = {"-wal", "-shm", "-journal"};
  struct stat st;
  char file[200];
  unsigned i;
  REQUIRE(stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= 134217728);
  for (i = 0; i < 3; i++) {
    int n = snprintf(file, sizeof file, "%s%s", path, suffix[i]);
    REQUIRE(n > 0 && (size_t)n < sizeof file);
    REQUIRE(lstat(file, &st) != 0 && errno == ENOENT);
  }
  return 1;
}

/* Copy only a closed snapshot. The live database remains open elsewhere. */
static int copy_file(const char *source, const char *dest) {
  char buf[16384];
  size_t n, left = 134217728;
  int ok = 1;
  FILE *from, *to;
  REQUIRE(standalone(source));
  from = fopen(source, "rb");
  REQUIRE(from != NULL);
  to = fopen(dest, "wb");
  if (to == NULL) {
    fclose(from);
    return 0;
  }
  while ((n = fread(buf, 1, sizeof buf, from)) != 0) {
    if (n > left || fwrite(buf, 1, n, to) != n) {
      ok = 0;
      break;
    }
    left -= n;
  }
  if (ferror(from) || ferror(to)) ok = 0;
  if (fclose(from) != 0) ok = 0;
  if (fclose(to) != 0) ok = 0;
  return ok && standalone(dest);
}

static int attach_copy(sqlite3 *reader, const char *path) {
  sqlite3_stmt *q = NULL;
  REQUIRE(sqlite3_prepare_v2(reader, "ATTACH DATABASE ?1 AS portable", -1, &q, NULL) == SQLITE_OK);
  REQUIRE(sqlite3_bind_text(q, 1, path, -1, SQLITE_STATIC) == SQLITE_OK);
  REQUIRE(sqlite3_step(q) == SQLITE_DONE);
  REQUIRE(sqlite3_finalize(q) == SQLITE_OK);
  return 1;
}

static int same_attached_rows(sqlite3 *reader) {
  static const char *const tables[] = {"meta", "objects", "names", "edges"};
  unsigned i;
  REQUIRE(sql_int(reader, "SELECT count(*) FROM portable.names", 17));
  for (i = 0; i < 4; i++) {
    char sql[384];
    int n = snprintf(sql, sizeof sql,
      "SELECT NOT EXISTS(SELECT * FROM main.%s EXCEPT SELECT * FROM portable.%s) "
      "AND NOT EXISTS(SELECT * FROM portable.%s EXCEPT SELECT * FROM main.%s)",
      tables[i], tables[i], tables[i], tables[i]);
    REQUIRE(n > 0 && (size_t)n < sizeof sql && sql_int(reader, sql, 1));
  }
  return 1;
}

static int same_rows(sqlite3 *reader, const char *path) {
  return attach_copy(reader, path) && same_attached_rows(reader) &&
         sqlite3_exec(reader, "DETACH DATABASE portable", NULL, NULL, NULL) == SQLITE_OK;
}

static int snapshot(Fixture *f, sqlite3 *reader, const char *latest) {
  struct stat st;
  char wal[200], live[sizeof f->db], blocked[180], side[200];
  FILE *file;
  snprintf(wal, sizeof wal, "%s-wal", f->db);
  REQUIRE(stat(wal, &st) == 0 && st.st_size > 32);
  RUN(0, "revision=2", "snapshot", f->snap);
  REQUIRE(standalone(f->snap));
  REQUIRE(copy_file(f->snap, f->copy));
  RUN(2, "STORE_EXISTS", "snapshot", f->snap);
  RUN(2, "STORE_EXISTS", "snapshot", f->db);
  snprintf(blocked, sizeof blocked, "%s/no/snapshot", f->dir);
  RUN(2, "STORE_IO", "snapshot", blocked);
  snprintf(blocked, sizeof blocked, "%s/earlier", f->dir);
  snprintf(side, sizeof side, "%s-wal", blocked);
  file = fopen(side, "wb");
  REQUIRE(file && fputs("hold", file) >= 0 && fclose(file) == 0);
  RUN(2, "STORE_EXISTS", "snapshot", blocked);
  REQUIRE(stat(side, &st) == 0 && st.st_size == 4 && stat(blocked, &st) != 0 && errno == ENOENT);
  REQUIRE(unlink(side) == 0);
  REQUIRE(same_rows(reader, f->snap) && same_rows(reader, f->copy));
  strcpy(live, f->db);
  strcpy(f->db, f->copy);
  RUN(0, "verified revision=2", "verify");
  RUN(0, latest, "query", "hash", "forwarded");
  REQUIRE(answers(f, "newInput", 2));
  REQUIRE(standalone(f->copy));
  strcpy(f->db, live);
  return 1;
}

typedef struct {
  sqlite3 *reader;
  unsigned writes, old_visible;
} Interleave;

/* This callback uses the independent reader only. SQLite invokes it
   while the writer is part way through rebinding the program. */
static void observe_write(void *arg, int action, const char *schema,
                          const char *table, sqlite3_int64 row) {
  Interleave *interleave = arg;
  (void)row;
  if (action == SQLITE_UPDATE && !strcmp(schema, "main") && !strcmp(table, "names")) {
    interleave->writes++;
    if (sql_int(interleave->reader, "SELECT revision FROM main.meta", 2) &&
        same_attached_rows(interleave->reader))
      interleave->old_visible++;
  }
}

static int refuse_last_write(void *arg, int action, const char *object, const char *column,
                             const char *database, const char *cause) {
  (void)arg;
  (void)column;
  (void)database;
  (void)cause;
  return action == SQLITE_INSERT && object && !strcmp(object, "meta") ? SQLITE_DENY : SQLITE_OK;
}

static int partial_failure(Fixture *f) {
  Store s;
  Interleave it;
  Graph *old, *next;
  int empty;
  memset(&it, 0, sizeof it);
  memset(&s, 0, sizeof s);
  arena_init(&s.arena, 1024 * STORE_MIB);
  REQUIRE(change(f, "def newInput : Nat := 4\n"));
  REQUIRE(db_open(&s, f->db, SQLITE_OPEN_READWRITE));
  REQUIRE(db_begin(&s, 1, 0, &empty) && !empty);
  old = new_graph(&s);
  next = new_graph(&s);
  REQUIRE(old && next && db_load(old));
  REQUIRE(update_revision(next, old, f->delta, 0, NULL));
  REQUIRE(next->checked == 10 && next->tests == 1 && next->contracts == 1 && next->proofs == 2);
  REQUIRE(next->reused == 13);
  REQUIRE(sqlite3_open_v2(f->db, &it.reader, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK);
  REQUIRE(attach_copy(it.reader, f->copy));
  sqlite3_update_hook(s.db, observe_write, &it);
  REQUIRE(sqlite3_set_authorizer(s.db, refuse_last_write, NULL) == SQLITE_OK);
  REQUIRE(!db_save(next) && s.outside && s.diag.set && !strcmp(s.diag.code, "STORE_IO"));
  REQUIRE(it.writes == 10 && it.old_visible == it.writes);
  REQUIRE(sql_int(s.db, "SELECT count(*) FROM names WHERE name='newInput' "
                       "AND hash=(SELECT callee FROM edges WHERE caller="
                       "(SELECT hash FROM names WHERE name='forwarded'))", 1));
  REQUIRE(sqlite3_set_authorizer(s.db, NULL, NULL) == SQLITE_OK);
  REQUIRE(db_end(&s, 0) && db_close(&s));
  arena_release(&s.arena);
  REQUIRE(sqlite3_exec(it.reader, "DETACH DATABASE portable", NULL, NULL, NULL) == SQLITE_OK);
  REQUIRE(same_rows(it.reader, f->copy));
  REQUIRE(sqlite3_close(it.reader) == SQLITE_OK);
  RUN(0, "verified revision=2", "verify");
  return 1;
}

static int deny_graph_read(void *arg, int action, const char *table, const char *column,
                           const char *database, const char *cause) {
  (void)arg;
  (void)column;
  (void)database;
  (void)cause;
  if (action == SQLITE_READ && table && (!strcmp(table, "objects") || !strcmp(table, "edges")))
    return SQLITE_DENY;
  return SQLITE_OK;
}

static int bounded_rename(Fixture *f) {
  Store s;
  int empty, count;
  memset(&s, 0, sizeof s);
  arena_init(&s.arena, 1024 * STORE_MIB);
  REQUIRE(db_open(&s, f->db, SQLITE_OPEN_READWRITE));
  REQUIRE(sql_int(s.db, "SELECT count(*) FROM edges WHERE callee="
                       "(SELECT hash FROM names WHERE name='sizeOne')", 131));
  REQUIRE(sqlite3_set_authorizer(s.db, deny_graph_read, NULL) == SQLITE_OK);
  count = sqlite3_total_changes(s.db);
  REQUIRE(db_begin(&s, 0, 1, &empty) && !empty);
  REQUIRE(db_rename(&s, "sizeOne", "s0v0") && db_end(&s, 1));
  REQUIRE(sqlite3_total_changes(s.db) - count == 1);
  REQUIRE(db_close(&s));
  arena_release(&s.arena);
  return 1;
}

static int aliases(Fixture *f) {
  char first[128], before[128];
  FILE *file;
  unsigned i;
  snprintf(f->db, sizeof f->db, "%s/aliases.sqlite", f->dir);
  RUN(0, "revision=1", "update", "test/s4/aliases.lang");
  RUN(0, "sha256:", "query", "hash", "selectA");
  REQUIRE(strlen(f->out) < sizeof before);
  strcpy(before, f->out);
  RUN(0, before, "query", "hash", "selectB");
  file = fopen(f->delta, "wb");
  REQUIRE(file != NULL);
  for (i = 0; i < 128; i++)
    REQUIRE(fprintf(file, "def consumer%u : Nat := natSub sizeOne %u\n", i, i) > 0);
  REQUIRE(fclose(file) == 0);
  RUN(0, "revision=2", "update", f->delta);
  REQUIRE(bounded_rename(f));
  RUN(0, before, "query", "hash", "selectB");
  RUN(0, "s0v0", "query", "view");
  REQUIRE(strstr(f->out, "s1v0") && !strstr(f->out, "sizeOne"));
  RUN(0, "consumer127", "query", "callers", "sizeTwo");
  REQUIRE(strstr(f->out, "selectA") && strstr(f->out, "selectB") && !strstr(f->out, "aliasCalls"));
  REQUIRE(change(f, "def sizeTwo : Nat := 19\n"));
  RUN(0, "revision=3", "update", f->delta);
  RUN(0, "sha256:", "query", "hash", "s0v0");
  REQUIRE(strlen(f->out) < sizeof first);
  strcpy(first, f->out);
  RUN(0, first, "query", "hash", "sizeTwo");
  RUN(0, "sha256:", "query", "hash", "selectA");
  REQUIRE(strcmp(f->out, before));
  REQUIRE(change(f, "def s0v0 : Nat := 20\ndef sizeTwo : Nat := natSub 20 0\n"));
  RUN(1, "ALIAS_CONFLICT", "update", f->delta);
  RUN(0, first, "query", "hash", "s0v0");
  REQUIRE(change(f, "def sizeTwo : Flag := flagYes\n"));
  RUN(1, "TYPE_MISMATCH", "update", f->delta);
  RUN(0, "verified revision=3", "verify");
  file = fopen(f->delta, "wb");
  REQUIRE(file != NULL);
  for (i = 0; i <= STORE_LIMIT; i++) REQUIRE(fprintf(file, "def added%u : Nat := 0\n", i) > 0);
  REQUIRE(fclose(file) == 0);
  RUN(1, "STORE_LIMIT", "update", f->delta);
  RUN(0, "3\n", "query", "revision");
  return 1;
}

/* A writer can switch a deliberately damaged copy to WAL before the
   checker rejects it. Never reuse its main path or any private sidecar. */
static int remove_test_db(const char *path) {
  static const char *const suffix[] = {"", "-wal", "-shm", "-journal"};
  char file[200];
  unsigned i;
  for (i = 0; i < 4; i++) {
    int n = snprintf(file, sizeof file, "%s%s", path, suffix[i]);
    REQUIRE(n > 0 && (size_t)n < sizeof file && (unlink(file) == 0 || (i && errno == ENOENT)));
  }
  return 1;
}

static int damaged_copies(Fixture *f) {
  static const struct {
    const char *sql, *expected;
  } cases[] = {
    {"UPDATE meta SET format=2", "STORE_FORMAT"},
    {"UPDATE meta SET algorithm='unknown'", "STORE_FORMAT"},
    {"UPDATE meta SET library=x'00'", "STORE_DOMAIN"},
    {"UPDATE objects SET type_core=x'01'", "STORE_CORRUPT"},
    {"UPDATE objects SET body_core=x'02'", "STORE_CORRUPT"},
    {"UPDATE objects SET body=x'0d00000000'", "STORE_CORRUPT"},
    {"UPDATE objects SET type=x'0e'", "STORE_CORRUPT"},
    {"UPDATE names SET proof=0 WHERE name='ordinaryProof'", "STORE_CORRUPT"},
    {"UPDATE names SET pin=0,pinned='' WHERE name='testHarness'", "STORE_CORRUPT"},
    {"UPDATE names SET role=0 WHERE name='checkTest'", "STORE_CORRUPT"},
    {"DELETE FROM edges", "STORE_CORRUPT"},
    {"DELETE FROM names WHERE slot=0", "STORE_CORRUPT"},
    {"UPDATE names SET name='Program' WHERE slot=0", "REFUSE_NAME"},
    {"UPDATE meta SET domain=seal", "STORE_DOMAIN"},
    {"CREATE TABLE extra(n INTEGER)", "STORE_FORMAT"}
  };
  unsigned i;
  char refused[180];
  struct stat info;
  snprintf(refused, sizeof refused, "%s/refused.sqlite", f->dir);
  for (i = 0; i < sizeof cases / sizeof *cases; i++) {
    sqlite3 *db = NULL;
    int n = snprintf(f->db, sizeof f->db, "%s/broken-%u.sqlite", f->dir, i);
    REQUIRE(n > 0 && (size_t)n < sizeof f->db);
    REQUIRE(copy_file(f->snap, f->db));
    REQUIRE(sqlite3_open_v2(f->db, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, cases[i].sql, NULL, NULL, NULL) == SQLITE_OK);
    REQUIRE(sql_int(db, "SELECT count(*) FROM pragma_integrity_check WHERE integrity_check='ok'", 1));
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    RUN(1, cases[i].expected, "verify");
    if (!strcmp(cases[i].expected, "STORE_DOMAIN")) {
      /* Even an unreadable guest term must not be decoded under another
         library. The metadata-only rename must respect this boundary too. */
      REQUIRE(sqlite3_open_v2(f->db, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK);
      REQUIRE(sqlite3_exec(db, "UPDATE objects SET body=x'ff'", NULL, NULL, NULL) == SQLITE_OK);
      REQUIRE(sqlite3_close(db) == SQLITE_OK);
      RUN(1, "STORE_DOMAIN", "verify");
      RUN(1, "STORE_DOMAIN", "query", "view");
      RUN(1, "STORE_DOMAIN", "update", "test/s4/lowercase.lang");
      RUN(1, "STORE_DOMAIN", "snapshot", refused);
      REQUIRE(lstat(refused, &info) != 0 && errno == ENOENT);
      RUN(1, "STORE_DOMAIN", "rename", "checkTest", "changedName");
      REQUIRE(sqlite3_open_v2(f->db, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK);
      REQUIRE(sql_int(db, "SELECT count(*) FROM pragma_journal_mode WHERE journal_mode='delete'", 1));
      REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
    if (i == 3) {
      RUN(1, "STORE_CORRUPT", "snapshot", refused);
      REQUIRE(lstat(refused, &info) != 0 && errno == ENOENT);
      RUN(1, "STORE_CORRUPT", "update", "test/s4/lowercase.lang");
    }
    REQUIRE(remove_test_db(f->db));
  }
  return 1;
}

static int vectors(void) {
  static const char *const input[] = {
    "", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"
  };
  static const char *const want[] = {
    "sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
    "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
    "sha256:248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
  };
  size_t i;
  for (i = 0; i < sizeof input / sizeof *input; i++) {
    Sha256 h;
    StoreHash result;
    size_t j;
    sha_init(&h);
    for (j = 0; input[i][j]; j++) REQUIRE(sha_update(&h, input[i] + j, 1));
    sha_finish(&h, &result);
    REQUIRE(strcmp(result.tag, want[i]) == 0);
  }
  return 1;
}

static int statement_started(unsigned event, void *context, void *statement, void *sql) {
  (void)statement;
  (void)sql;
  if (event == SQLITE_TRACE_STMT) *(int *)context = 1;
  return 0;
}

static int interrupt_after_prepare(void *context) {
  return *(int *)context;
}

/* Refuse an interrupted first step as an outside error. A short read
   does not establish that the version or algorithm is invalid. */
static int interrupted_read(Fixture *f) {
  Store s;
  Graph *g;
  int empty, started = 0;
  memset(&s, 0, sizeof s);
  arena_init(&s.arena, 1024 * STORE_MIB);
  REQUIRE(db_open(&s, f->db, SQLITE_OPEN_READONLY));
  REQUIRE(db_begin(&s, 0, 0, &empty) && !empty);
  g = new_graph(&s);
  REQUIRE(g && sqlite3_trace_v2(s.db, SQLITE_TRACE_STMT, statement_started, &started) == SQLITE_OK);
  sqlite3_progress_handler(s.db, 1, interrupt_after_prepare, &started);
  REQUIRE(!db_load(g) && started && s.diag.set);
  REQUIRE(s.outside && !strcmp(s.diag.code, "STORE_IO"));
  REQUIRE(db_end(&s, 0) && db_close(&s));
  arena_release(&s.arena);
  return 1;
}

/* A grouped telescope can be wider than the term nesting limit. Its
   proof is still an obligation, including without the law marker. */
static int grouped_proof(Fixture *f) {
  unsigned i;
  FILE *file = fopen(f->delta, "wb");
  REQUIRE(file && fputs("def wideProof : (", file) >= 0);
  for (i = 0; i < 193; i++) REQUIRE(fprintf(file, "a%u ", i) > 0);
  REQUIRE(fputs(": Type 0) -> Path (Type 0) a0 a0 := fun (", file) >= 0);
  for (i = 0; i < 193; i++) REQUIRE(fprintf(file, "a%u ", i) > 0);
  REQUIRE(fputs(": Type 0) => refl\n", file) >= 0 && fclose(file) == 0);
  snprintf(f->db, sizeof f->db, "%s/wide.sqlite", f->dir);
  RUN(0, "proofs=1", "update", f->delta);
  RUN(0, "wideProof", "query", "obligations", "passed");
  REQUIRE(change(f, "def wideProof : Nat := 0\n"));
  RUN(1, "CHECK_ROLE", "update", f->delta);
  RUN(0, "verified revision=1", "verify");
  return remove_test_db(f->db);
}

/* Start the actual snapshot reader before the commit. Delay its backup
   until another connection has made the next revision visible. */
static int update_during_snapshot(Fixture *f, const char *earlier) {
  Store s;
  Graph *g;
  sqlite3 *reader = NULL;
  char delayed[160];
  int empty, n = snprintf(delayed, sizeof delayed, "%s/delayed.sqlite", f->dir);
  REQUIRE(n > 0 && (size_t)n < sizeof delayed);
  memset(&s, 0, sizeof s);
  arena_init(&s.arena, 1024 * STORE_MIB);
  REQUIRE(db_open(&s, f->db, SQLITE_OPEN_READONLY));
  REQUIRE(db_begin(&s, 0, 0, &empty) && !empty);
  g = new_graph(&s);
  REQUIRE(g && db_load(g) && g->revision == 1);
  REQUIRE(change(f, "def newInput : Nat := 5\n"));
  RUN(0, "revision=2", "update", f->delta);
  REQUIRE(strstr(f->out, "reused=13 checked=10 tests=1 contracts=1 proofs=2"));
  RUN(0, "2\n", "query", "revision");
  REQUIRE(db_snapshot(g, delayed));
  REQUIRE(db_end(&s, 1) && db_close(&s));
  arena_release(&s.arena);
  REQUIRE(standalone(delayed));
  REQUIRE(sqlite3_open_v2(delayed, &reader, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK);
  REQUIRE(sql_int(reader, "SELECT revision FROM meta", 1) && same_rows(reader, earlier));
  REQUIRE(sqlite3_close(reader) == SQLITE_OK && standalone(delayed));
  return unlink(delayed) == 0;
}

static int run_checks(Fixture *f) {
  sqlite3 *reader = NULL;
  char before[128], after[128], early[160];
  RUN(0, "revision=1", "update", "test/s4/checks.lang", "test", "checkTest",
      "contract", "checkContract", "open", "pending", "law", "fixedClaim",
      "harness", "testHarness", "grammar", "grammarData");
  REQUIRE(interrupted_read(f));
  RUN(1, "DIM_KIND", "update", "test/s4/refuse/dimension.lang");
  RUN(1, "DIM_KIND", "update", "test/s4/refuse/binder.lang");
  REQUIRE(answers(f, "inputValue", 1));
  RUN(0, "sha256:", "query", "hash", "forwarded");
  REQUIRE(strlen(f->out) < sizeof before);
  strcpy(before, f->out);
  RUN(0, "renamed", "rename", "inputValue", "newInput");
  RUN(0, before, "query", "hash", "forwarded");
  REQUIRE(answers(f, "newInput", 1));
  {
    char longest[NAME_LIMIT + 2];
    memset(longest, 'a', sizeof longest);
    longest[NAME_LIMIT + 1] = 0;
    RUN(1, "REFUSE_NAME", "rename", "newInput", longest);
    longest[NAME_LIMIT] = 0;
    RUN(0, "renamed", "rename", "newInput", longest);
    RUN(0, before, "query", "hash", "forwarded");
    RUN(0, "renamed", "rename", longest, "newInput");
  }
  RUN(1, "REFUSE_NAME", "rename", "newInput", "Program");
  RUN(1, "REFUSE_NAME", "rename", "newInput", "forwarded");
  RUN(1, "REFUSE_NAME", "rename", "newInput", "a b");
  RUN(1, "REFUSE_NAME", "rename", "newInput", "law");
  RUN(1, "REFUSE_NAME", "rename", "newInput", "x--comment");
  snprintf(early, sizeof early, "%s/early.sqlite", f->dir);
  RUN(0, "revision=1", "snapshot", early);
  REQUIRE(sqlite3_open_v2(f->db, &reader, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK);
  REQUIRE(attach_copy(reader, early));
  REQUIRE(sqlite3_exec(reader, "BEGIN", NULL, NULL, NULL) == SQLITE_OK);
  REQUIRE(sql_int(reader, "SELECT revision FROM meta", 1));
  REQUIRE(same_attached_rows(reader));
  REQUIRE(update_during_snapshot(f, early));
  REQUIRE(sql_int(reader, "SELECT revision FROM meta", 1));
  REQUIRE(same_attached_rows(reader));
  REQUIRE(answers(f, "newInput", 2));
  REQUIRE(sqlite3_exec(reader, "COMMIT", NULL, NULL, NULL) == SQLITE_OK);
  REQUIRE(sqlite3_exec(reader, "DETACH DATABASE portable", NULL, NULL, NULL) == SQLITE_OK);
  REQUIRE(sql_int(reader, "SELECT revision FROM meta", 2));
  RUN(2, "STORE_EXISTS", "snapshot", early);
  REQUIRE(standalone(early));
  REQUIRE(unlink(early) == 0);
  RUN(0, "sha256:", "query", "hash", "forwarded");
  REQUIRE(strlen(f->out) < sizeof after && strcmp(f->out, before) != 0);
  strcpy(after, f->out);
  REQUIRE(change(f, "def newInput : Nat := 9\n"));
  RUN(1, "checkTest", "update", f->delta);
  REQUIRE(strstr(f->err, "TEST_FAILED"));
  REQUIRE(change(f, "def newInput : Nat := 8\n"));
  RUN(1, "checkContract", "update", f->delta);
  REQUIRE(strstr(f->err, "CONTRACT_FAILED"));
  REQUIRE(change(f, "def newInput : Nat := 7\n"));
  RUN(1, "checkProof", "update", f->delta);
  REQUIRE(strstr(f->err, "PATH_END"));
  REQUIRE(change(f, "def newInput : Nat := 6\n"));
  RUN(1, "ordinaryProof", "update", f->delta);
  REQUIRE(strstr(f->err, "PATH_END"));
  REQUIRE(change(f, "def newInput : Nat := 3\n"));
  RUN(1, "boundedIndex", "update", f->delta);
  REQUIRE(change(f, "def newInput : Nat := flagYes\n"));
  RUN(1, "TYPE_MISMATCH", "update", f->delta);
  REQUIRE(change(f, "def ordinaryProof : Nat := 0\n"));
  RUN(1, "CHECK_ROLE", "update", f->delta);
  REQUIRE(change(f, "def harnessInput : Fin 6 := 3\n"));
  RUN(1, "PIN_CHANGED", "update", f->delta);
  REQUIRE(change(f, "def grammarData : List (Fin 6) := nil\n"));
  RUN(1, "PIN_CHANGED", "update", f->delta);
  REQUIRE(change(f, "law def fixedClaim : Path Flag flagYes flagYes := refl\n"));
  RUN(1, "PIN_CHANGED", "update", f->delta);
  RUN(1, "REFUSE_AUTHORITY", "update", "test/s4/refuse/extra-receipt.lang");
  RUN(1, "REFUSE_TRAP", "update", "test/s2/refuse/carry.lang");
  RUN(1, "REFUSE_TARGET", "update", "test/s3/refuse/residual.lang");
  RUN(1, "REFUSE_BUDGET", "update", "test/s3/refuse/iteration.lang");
  RUN(1, "TYPE_MISMATCH", "query", "signature", "42");
  RUN(1, "PARSE_EXPECT", "query", "signature", "Nat := 7");
  RUN(0, after, "query", "hash", "forwarded");
  REQUIRE(sql_int(reader, "SELECT revision FROM meta", 2));
  REQUIRE(answers(f, "newInput", 2));
  REQUIRE(snapshot(f, reader, after));
  REQUIRE(sqlite3_close(reader) == SQLITE_OK);
  REQUIRE(partial_failure(f));
  RUN(0, "verified", "verify");
  RUN(0, after, "query", "hash", "forwarded");
  return 1;
}

/* Keep failures for inspection. Remove only files that this test owns
   in its private directory after the last connection has closed. */
static int release_fixture(const Fixture *f) {
  static const char *const dbs[] = {"live.sqlite", "aliases.sqlite"};
  char file[200];
  unsigned i;
  int n;
  for (i = 0; i < 2; i++) {
    n = snprintf(file, sizeof file, "%s/%s", f->dir, dbs[i]);
    REQUIRE(n > 0 && (size_t)n < sizeof file && remove_test_db(file));
  }
  REQUIRE(unlink(f->delta) == 0 && unlink(f->snap) == 0 && unlink(f->copy) == 0);
  n = snprintf(file, sizeof file, "%s/alone", f->dir);
  REQUIRE(n > 0 && (size_t)n < sizeof file && rmdir(file) == 0 && rmdir(f->dir) == 0);
  return 1;
}

int main(void) {
  Fixture f;
  memset(&f, 0, sizeof f);
  strcpy(f.dir, "build/store-XXXXXX");
  if (!mkdtemp(f.dir)) return 2;
  snprintf(f.delta, sizeof f.delta, "%s/delta.lang", f.dir);
  snprintf(f.snap, sizeof f.snap, "%s/snapshot.sqlite", f.dir);
  snprintf(f.copy, sizeof f.copy, "%s/alone", f.dir);
  if (mkdir(f.copy, 0700) != 0) return 2;
  snprintf(f.copy, sizeof f.copy, "%s/alone/copy.sqlite", f.dir);
  if (!vectors() || !grouped_proof(&f)) return 1;
  snprintf(f.db, sizeof f.db, "%s/live.sqlite", f.dir);
  if (!run_checks(&f) || !aliases(&f) || !damaged_copies(&f)) return 1;
  if (!release_fixture(&f)) return 2;
  return printf("checked store: passed (SQLite %s)\n", sqlite3_libversion()) < 0 ? 2 : 0;
}
