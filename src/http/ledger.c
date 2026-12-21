/* A ledger is a private, trusted input, separate from the definition store.
   The writer lock covers admission, computation and the redemption decision. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ledger.h"

const char *mode_name(Mode mode) {
  switch (mode) {
    case PREVIEW: return "preview";
    case FIXTURE: return "fixture";
    case PREPAID: return "prepaid";
  }
  return "unknown";
}

static const char LOOKUP_SQL[] =
  "SELECT request_hash IS NOT NULL OR EXISTS"
  "(SELECT 1 FROM receipt WHERE request_hash=?2) FROM receipt "
  "WHERE receipt_hash=?1 AND operation='check_json' AND currency='USD' "
  "AND cents=1 AND valid_until>unixepoch()";

static const char REDEEM_SQL[] =
  "UPDATE receipt SET request_hash=?2 WHERE receipt_hash=?1 AND request_hash IS NULL";

static int execute(sqlite3 *db, const char *sql) {
  return sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK;
}

static int check_statement(sqlite3 *db, const char *sql) {
  sqlite3_stmt *s = NULL;
  int ok = sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK;
  if (sqlite3_finalize(s) != SQLITE_OK) ok = 0;
  return ok;
}

int ledger_close(Ledger *ledger) {
  int ok = !ledger->broken;
  if (ledger->db) {
    if (sqlite3_close(ledger->db) != SQLITE_OK) {
      (void)sqlite3_close_v2(ledger->db);
      ok = 0;
    }
    ledger->db = NULL;
  }
  return ok;
}

int ledger_open(Ledger *ledger, const char *path) {
  struct stat info;
  sqlite3_stmt *s = NULL;
  Mode mode = PREVIEW;
  int ok = 0;
  ledger->db = NULL;
  ledger->mode = PREVIEW;
  ledger->broken = 0;
  if (!path) return 1;
  if (lstat(path, &info) || !S_ISREG(info.st_mode) ||
      info.st_uid != geteuid() || (info.st_mode & 077)) return 0;
  if (sqlite3_open_v2(path, &ledger->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOFOLLOW,
                      NULL) == SQLITE_OK && !sqlite3_db_readonly(ledger->db, "main") &&
      sqlite3_busy_timeout(ledger->db, 1000) == SQLITE_OK &&
      execute(ledger->db, "PRAGMA trusted_schema=OFF") &&
      execute(ledger->db, "PRAGMA synchronous=FULL") &&
      sqlite3_prepare_v2(ledger->db, "SELECT mode FROM profile WHERE singleton=1",
                         -1, &s, NULL) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW) {
    if (sqlite3_column_type(s, 0) == SQLITE_TEXT) {
      const unsigned char *name = sqlite3_column_text(s, 0);
      if (name && sqlite3_column_bytes(s, 0) == 7) {
        if (!memcmp(name, "fixture", 7)) mode = FIXTURE;
        if (!memcmp(name, "prepaid", 7)) mode = PREPAID;
      }
    }
    ok = mode != PREVIEW && sqlite3_step(s) == SQLITE_DONE;
  }
  if (sqlite3_finalize(s) != SQLITE_OK) ok = 0;
  if (ok) ok = check_statement(ledger->db, LOOKUP_SQL) && check_statement(ledger->db, REDEEM_SQL);
  if (!ok) {
    (void)ledger_close(ledger);
    return 0;
  }
  ledger->mode = mode;
  return 1;
}

static int bind_pair(sqlite3 *db, sqlite3_stmt **s, const char *sql,
                     const Receipt *receipt, const RequestKey *key) {
  return sqlite3_prepare_v2(db, sql, -1, s, NULL) == SQLITE_OK &&
         sqlite3_bind_text(*s, 1, receipt->digest.tag, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
         sqlite3_bind_text(*s, 2, key->digest.tag, -1, SQLITE_TRANSIENT) == SQLITE_OK;
}

static Admission lookup(sqlite3 *db, const Receipt *receipt, const RequestKey *key) {
  sqlite3_stmt *s = NULL;
  Admission result = LEDGER_ERROR;
  if (bind_pair(db, &s, LOOKUP_SQL, receipt, key)) {
    int rc = sqlite3_step(s);
    if (rc == SQLITE_DONE) result = INVALID_RECEIPT;
    else if (rc == SQLITE_ROW) {
      result = sqlite3_column_int(s, 0) ? ALREADY_USED : RESERVED;
      if (sqlite3_step(s) != SQLITE_DONE) result = LEDGER_ERROR;
    }
  }
  return sqlite3_finalize(s) == SQLITE_OK ? result : LEDGER_ERROR;
}

int finish_report(Ledger *ledger, int complete) {
  sqlite3 *db = ledger->db;
  if (!db || sqlite3_get_autocommit(db)) return 0;
  if (complete && execute(db, "COMMIT")) return 1;
  if (!sqlite3_get_autocommit(db) && !execute(db, "ROLLBACK")) {
    /* Stop accepting receipts if the connection cannot be recovered. */
    ledger->broken = 1;
    (void)ledger_close(ledger);
    return 0;
  }
  return !complete;
}

Admission reserve(Ledger *ledger, const Receipt *receipt, const RequestKey *key) {
  sqlite3 *db = ledger->db;
  sqlite3_stmt *s = NULL;
  Admission result;
  if (ledger->broken) return LEDGER_ERROR;
  if (ledger->mode == PREVIEW) return INVALID_RECEIPT;
  if (!db || !execute(db, "BEGIN IMMEDIATE")) return LEDGER_ERROR;
  result = lookup(db, receipt, key);
  if (result == RESERVED) {
    if (!bind_pair(db, &s, REDEEM_SQL, receipt, key) ||
        sqlite3_step(s) != SQLITE_DONE || sqlite3_changes(db) != 1)
      result = LEDGER_ERROR;
    if (sqlite3_finalize(s) != SQLITE_OK) result = LEDGER_ERROR;
  }
  if (result != RESERVED && !finish_report(ledger, 0)) return LEDGER_ERROR;
  return result;
}
