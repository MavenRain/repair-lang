/* Back up the open read transaction. Publish only a closed, independently
   checked DELETE-mode file. link() refuses to replace an earlier output. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "store/internal.h"

#define PATH_CAP 4096

static int clear_path(Store *s, const char *path, int sidecars_only) {
  static const char *const suffix[] = {"", "-wal", "-shm", "-journal"};
  char file[PATH_CAP];
  struct stat st;
  unsigned i;
  for (i = sidecars_only ? 1u : 0u; i < sizeof suffix / sizeof *suffix; i++) {
    int n = snprintf(file, sizeof file, "%s%s", path, suffix[i]);
    if (n <= 0 || (size_t)n >= sizeof file) return outside(s, "STORE_PATH", "snapshot path too long");
    if (lstat(file, &st) == 0) return outside(s, "STORE_EXISTS", "snapshot or sidecar already exists");
    if (errno != ENOENT) return outside(s, "STORE_IO", "cannot inspect snapshot path");
  }
  return 1;
}

static int answer(Store *s, const char *sql, const char *expected) {
  sqlite3_stmt *q = NULL;
  const unsigned char *text;
  int ok = sqlite3_prepare_v2(s->db, sql, -1, &q, NULL) == SQLITE_OK &&
           sqlite3_step(q) == SQLITE_ROW && (text = sqlite3_column_text(q, 0)) != NULL &&
           !strcmp((const char *)text, expected) && sqlite3_step(q) == SQLITE_DONE;
  if (sqlite3_finalize(q) != SQLITE_OK) ok = 0;
  return ok || outside(s, "SNAPSHOT_CHECK", "expected one complete standalone database");
}

static int backup(Store *to, Store *from) {
  sqlite3_backup *job = sqlite3_backup_init(to->db, "main", from->db, "main");
  int code, finish;
  if (!job) return db_error(to, "start snapshot");
  code = sqlite3_backup_step(job, -1);
  finish = sqlite3_backup_finish(job);
  if (code != SQLITE_DONE || finish != SQLITE_OK) return db_error(to, "finish snapshot");
  return answer(to, "PRAGMA journal_mode=DELETE", "delete");
}

static int verify_copy(Store *to, Graph *source, const char *file) {
  int empty;
  Graph *copy = new_graph(to);
  int ok = copy && clear_path(to, file, 1) && db_open(to, file, SQLITE_OPEN_READONLY) &&
           db_begin(to, 0, 0, &empty) && answer(to, "PRAGMA journal_mode", "delete") &&
           answer(to, "PRAGMA integrity_check(1)", "ok") && db_load(copy) && db_same(source, copy);
  if (!db_end(to, ok)) ok = 0;
  if (!db_close(to)) ok = 0;
  return ok && clear_path(to, file, 1);
}

/* The private directory has no other writers. Some VFS implementations
   leave a shared-memory index after a successful switch back to DELETE.
   Remove scratch state only here, after closing the backup. The next
   read must independently prove the file is complete on its own. */
static int cleanup(Store *s, const char *file, int include_main) {
  static const char *const suffix[] = {"-wal", "-shm", "-journal", ""};
  char name[PATH_CAP];
  unsigned i;
  int ok = 1;
  for (i = 0; i < (include_main ? 4u : 3u); i++) {
    int n = snprintf(name, sizeof name, "%s%s", file, suffix[i]);
    if (n <= 0 || (size_t)n >= sizeof name || (unlink(name) != 0 && errno != ENOENT))
      ok = outside(s, "STORE_IO", "cannot remove private snapshot scratch file");
  }
  return ok;
}

int db_snapshot(Graph *g, const char *path) {
  Store *s = g->store;
  Store tmp;
  char file[PATH_CAP], dir[PATH_CAP];
  int fd, n, ok;
  n = snprintf(dir, sizeof dir, "%s.s4.XXXXXX", path);
  if (!*path || n < 0 || (size_t)n + 18 >= sizeof file)
    return outside(s, "STORE_PATH", "bad snapshot path");
  if (!clear_path(s, path, 0)) return 0;
  if (!mkdtemp(dir)) return outside(s, "STORE_IO", "cannot create private snapshot directory");
  n = snprintf(file, sizeof file, "%s/checked", dir);
  if (n < 0 || (size_t)n >= sizeof file) {
    if (rmdir(dir) != 0) return outside(s, "STORE_IO", "cannot remove private snapshot directory");
    return outside(s, "STORE_PATH", "bad snapshot path");
  }
  memset(&tmp, 0, sizeof tmp);
  diag_init(&tmp.diag);
  arena_init(&tmp.arena, 1024 * STORE_MIB);
  fd = open(file, O_CREAT | O_EXCL | O_RDWR, 0600);
  ok = fd >= 0 && close(fd) == 0 && db_open(&tmp, file, SQLITE_OPEN_READWRITE) &&
       answer(&tmp, "PRAGMA locking_mode=EXCLUSIVE", "exclusive") && backup(&tmp, s);
  if (!db_close(&tmp)) ok = 0;
  if (ok) ok = cleanup(&tmp, file, 0) && verify_copy(&tmp, g, file);
  if (!ok) outside(s, "SNAPSHOT_CHECK", tmp.diag.set ? tmp.diag.msg : "snapshot readback mismatch");
  arena_release(&tmp.arena);
  if (ok) ok = clear_path(s, path, 0);
  if (ok && link(file, path) != 0)
    ok = outside(s, errno == EEXIST ? "STORE_EXISTS" : "STORE_IO", "cannot publish snapshot");
  if (!cleanup(s, file, 1)) ok = 0;
  if (rmdir(dir) != 0) ok = outside(s, "STORE_IO", "cannot remove private snapshot directory");
  return ok;
}
