/* One connection per command. A reader holds its transaction through the
   last comparison. A writer locks before resolving any program inputs. */
#include "store/internal.h"

static const char *const schema[] = {
  "CREATE TABLE meta(singleton INTEGER PRIMARY KEY CHECK(singleton=1),"
    "format INTEGER NOT NULL,algorithm TEXT NOT NULL,revision INTEGER NOT NULL,"
    "domain TEXT NOT NULL,library BLOB NOT NULL,seal TEXT NOT NULL)",
  "CREATE TABLE objects(hash TEXT PRIMARY KEY,signature TEXT NOT NULL,"
    "type BLOB NOT NULL,body BLOB NOT NULL,type_core BLOB NOT NULL,body_core BLOB NOT NULL) WITHOUT ROWID",
  "CREATE TABLE names(slot INTEGER PRIMARY KEY,name TEXT UNIQUE NOT NULL,"
    "hash TEXT NOT NULL REFERENCES objects(hash),marked INTEGER NOT NULL,role INTEGER NOT NULL,"
    "proof INTEGER NOT NULL,pin INTEGER NOT NULL,pinned TEXT NOT NULL)",
  "CREATE TABLE edges(caller TEXT NOT NULL REFERENCES objects(hash),"
    "callee TEXT NOT NULL REFERENCES objects(hash),uses INTEGER NOT NULL,"
    "PRIMARY KEY(caller,callee)) WITHOUT ROWID",
  "CREATE INDEX reverse_edges ON edges(callee)",
  "CREATE INDEX signatures ON objects(signature)",
  "CREATE INDEX aliases ON names(hash)"
};

#define SCHEMA_COUNT (sizeof schema / sizeof *schema)

int db_error(Store *s, const char *action) {
  const char *detail = s->db ? sqlite3_errmsg(s->db) : "cannot open database";
  s->outside = 1;
  return diag_fail(&s->diag, "STORE_IO", NULL, "%s: %s", action, detail);
}

static int corrupt(Store *s) {
  return problem(s, "STORE_CORRUPT", NULL, "invalid store row, count or dependency");
}

int db_exec(Store *s, const char *sql) {
  return sqlite3_exec(s->db, sql, NULL, NULL, NULL) == SQLITE_OK || db_error(s, "SQLite statement");
}

static int prepare(Store *s, sqlite3_stmt **q, const char *sql) {
  return sqlite3_prepare_v2(s->db, sql, -1, q, NULL) == SQLITE_OK || db_error(s, "prepare");
}

static int done(Store *s, sqlite3_stmt *q, int ok) {
  if (sqlite3_finalize(q) != SQLITE_OK && !s->diag.set) return db_error(s, "finish statement");
  if (!ok && !s->diag.set) return corrupt(s);
  return ok;
}

static int complete(Store *s, sqlite3_stmt *q) {
  int code = sqlite3_step(q);
  if (code == SQLITE_DONE) return 1;
  return code == SQLITE_ROW ? corrupt(s) : db_error(s, "read store");
}

/* The caller diagnoses a missing row. A failed step is an outside
   failure even when there were no successful reads. */
static int first_row(Store *s, sqlite3_stmt *q) {
  int code = sqlite3_step(q);
  if (code == SQLITE_ROW) return 1;
  return code == SQLITE_DONE ? 0 : db_error(s, "read store");
}

static int scalar(Store *s, const char *sql, sqlite3_int64 *value) {
  sqlite3_stmt *q = NULL;
  int ok;
  if (!prepare(s, &q, sql)) return 0;
  ok = first_row(s, q) && sqlite3_column_type(q, 0) == SQLITE_INTEGER;
  if (ok) *value = sqlite3_column_int64(q, 0);
  if (ok) ok = complete(s, q);
  return done(s, q, ok);
}

static const char *string_at(sqlite3_stmt *q, int i, unsigned max) {
  const unsigned char *s;
  int n;
  if (sqlite3_column_type(q, i) != SQLITE_TEXT) return NULL;
  s = sqlite3_column_text(q, i);
  n = sqlite3_column_bytes(q, i);
  if (!s || n < 0 || (unsigned)n > max || memchr(s, 0, (size_t)n)) return NULL;
  return (const char *)s;
}

static int bounded(sqlite3_stmt *q, int i, unsigned max, unsigned *out) {
  sqlite3_int64 n;
  if (sqlite3_column_type(q, i) != SQLITE_INTEGER) return 0;
  n = sqlite3_column_int64(q, i);
  if (n < 0 || n > (sqlite3_int64)max) return 0;
  *out = (unsigned)n;
  return 1;
}

static int hash_at(sqlite3_stmt *q, int i, StoreHash *out) {
  const char *p = string_at(q, i, HASH_CHARS);
  if (!valid_hash(p)) return 0;
  memcpy(out->tag, p, HASH_CHARS + 1);
  return 1;
}

static int blob_at(Graph *g, sqlite3_stmt *q, int i, Blob *out) {
  const void *p;
  unsigned char *copy;
  int n;
  if (sqlite3_column_type(q, i) != SQLITE_BLOB) return 0;
  n = sqlite3_column_bytes(q, i);
  if (n <= 0 || (unsigned)n > TERM_BYTES || (unsigned)n > GRAPH_BYTES - g->bytes) return 0;
  p = sqlite3_column_blob(q, i);
  if (!p) return db_error(g->store, "read object");
  copy = arena_alloc(&g->store->arena, (size_t)n);
  if (!copy) return problem(g->store, "OOM", NULL, "no space for a store row");
  memcpy(copy, p, (size_t)n);
  out->data = copy;
  out->size = (uint32_t)n;
  g->bytes += (uint32_t)n;
  return 1;
}

static int meter(void *arg) {
  Store *s = arg;
  if (!s->progress) return 1;
  s->progress--;
  return 0;
}

int db_close(Store *s) {
  if (!s->db) return 1;
  if (sqlite3_close(s->db) != SQLITE_OK) return db_error(s, "close");
  s->db = NULL;
  return 1;
}

int db_open(Store *s, const char *path, int mode) {
  sqlite3_int64 size, pages;
  int code;
  if (!*path || !strcmp(path, ":memory:") || !strncmp(path, "file:", 5))
    return outside(s, "STORE_PATH", "expected a local SQLite file path");
#ifdef SQLITE_OPEN_NOFOLLOW
  mode |= SQLITE_OPEN_NOFOLLOW;
#endif
  code = sqlite3_open_v2(path, &s->db, mode, NULL);
  if (code != SQLITE_OK) return db_error(s, "open");
  sqlite3_limit(s->db, SQLITE_LIMIT_LENGTH, (int)(GRAPH_BYTES + STORE_MIB));
  sqlite3_limit(s->db, SQLITE_LIMIT_SQL_LENGTH, 65536);
  sqlite3_limit(s->db, SQLITE_LIMIT_ATTACHED, 0);
  s->progress = 100000;
  sqlite3_progress_handler(s->db, 1000, meter, s);
  if (!db_exec(s, "PRAGMA trusted_schema=OFF") || !db_exec(s, "PRAGMA foreign_keys=ON") ||
      !db_exec(s, "PRAGMA cache_size=-4096") || !db_exec(s, "PRAGMA mmap_size=0") ||
      !scalar(s, "PRAGMA page_size", &size) || !scalar(s, "PRAGMA page_count", &pages)) return 0;
  if (size < 512 || size > 65536 || pages < 0 || pages > 134217728 / size)
    return problem(s, "STORE_LIMIT", NULL, "database exceeds the page bound");
  if (mode & SQLITE_OPEN_READWRITE) {
    char sql[64];
    int n = snprintf(sql, sizeof sql, "PRAGMA max_page_count=%u", (unsigned)(134217728 / size));
    if (n < 0 || (size_t)n >= sizeof sql || !db_exec(s, sql)) return 0;
  }
  return 1;
}

/* Do not create tables in a different application database, or let a
   trigger turn a metadata rename into an edit of definitions. */
static int inspect(Store *s, int *empty) {
  sqlite3_stmt *q = NULL;
  unsigned seen = 0;
  int code, ok = 1;
  if (!prepare(s, &q, "SELECT sql FROM sqlite_master WHERE sql IS NOT NULL")) return 0;
  while ((code = sqlite3_step(q)) == SQLITE_ROW) {
    const char *sql = string_at(q, 0, 2048);
    unsigned i;
    for (i = 0; sql && i < SCHEMA_COUNT; i++) if (!strcmp(sql, schema[i])) break;
    if (!sql || i == SCHEMA_COUNT || (seen & (1u << i))) {
      ok = 0;
      break;
    }
    seen |= 1u << i;
  }
  if (ok && code != SQLITE_DONE) ok = db_error(s, "read schema");
  *empty = seen == 0;
  if (!ok || (seen && seen != (1u << SCHEMA_COUNT) - 1u))
    ok = problem(s, "STORE_FORMAT", NULL, "expected repair store format 1");
  return done(s, q, ok);
}

static int wal(Store *s) {
  sqlite3_stmt *q = NULL;
  const char *mode;
  int ok;
  if (!prepare(s, &q, "PRAGMA journal_mode=WAL")) return 0;
  mode = sqlite3_step(q) == SQLITE_ROW ? string_at(q, 0, 16) : NULL;
  ok = mode && !strcmp(mode, "wal") && complete(s, q);
  if (!ok) db_error(s, "enable WAL");
  return done(s, q, ok) && db_exec(s, "PRAGMA synchronous=FULL");
}

static int check_header(Store *s, const char *rename_to);

int db_begin(Store *s, int update, int rename_only, int *empty) {
  unsigned i;
  int write = update || rename_only;
  /* Switching a single-file snapshot to WAL changes its header outside
     the transaction. Check compatibility first, and again under the lock. */
  if (write && (!inspect(s, empty) || (!*empty && !check_header(s, NULL)) || !wal(s))) return 0;
  if (!db_exec(s, write ? "BEGIN IMMEDIATE" : "BEGIN") || !inspect(s, empty)) return 0;
  if (!*empty) return 1;
  if (!update) return problem(s, "STORE_FORMAT", NULL, "an empty file is not a checked revision");
  for (i = 0; i < SCHEMA_COUNT; i++)
    if (!db_exec(s, schema[i])) return 0;
  return 1;
}

int db_end(Store *s, int commit) {
  if (!s->db || sqlite3_get_autocommit(s->db)) return 1;
  if (commit && db_exec(s, "COMMIT")) return 1;
  sqlite3_progress_handler(s->db, 0, NULL, NULL);
  if (!sqlite3_get_autocommit(s->db) && !db_exec(s, "ROLLBACK")) return 0;
  return !commit;
}

static int metadata(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  const char *algorithm;
  int ok;
  unsigned version;
  if (!prepare(s, &q, "SELECT format,algorithm,revision,domain,library,seal,singleton FROM meta")) return 0;
  ok = first_row(s, q) && bounded(q, 0, STORE_FORMAT, &version) && version == STORE_FORMAT &&
       (algorithm = string_at(q, 1, 16)) != NULL && !strcmp(algorithm, "sha256") &&
       sqlite3_column_type(q, 2) == SQLITE_INTEGER && (g->revision = sqlite3_column_int64(q, 2)) > 0 &&
       hash_at(q, 3, &g->domain) && blob_at(g, q, 4, &g->library) && hash_at(q, 5, &g->seal) &&
       sqlite3_column_type(q, 6) == SQLITE_INTEGER && sqlite3_column_int64(q, 6) == 1 && complete(s, q);
  if (!ok) problem(s, "STORE_FORMAT", NULL, "invalid revision, algorithm or store version");
  return done(s, q, ok);
}

static int binding(Graph *g, sqlite3_stmt *q) {
  Store *s = g->store;
  unsigned slot, marked, role, proof, pin;
  const char *name, *pinned;
  Binding *b;
  Object *o;
  if (g->count >= STORE_LIMIT || !bounded(q, 0, STORE_LIMIT, &slot) || slot != g->count)
    return corrupt(s);
  b = &g->items[g->count];
  o = &b->object;
  name = string_at(q, 1, NAME_LIMIT);
  pinned = string_at(q, 7, HASH_CHARS);
  if (!name || !pinned || !check_name(s, name) || !hash_at(q, 2, &o->key) ||
      !bounded(q, 3, 1, &marked) || !bounded(q, 4, CHECK_OPEN, &role) || !bounded(q, 5, 1, &proof) ||
      !bounded(q, 6, PIN_GRAMMAR, &pin) || (pin ? strcmp(pinned, o->key.tag) != 0 : *pinned != 0) ||
      !hash_at(q, 8, &o->signature) || !blob_at(g, q, 9, &o->type) || !blob_at(g, q, 10, &o->body) ||
      !blob_at(g, q, 11, &o->type_core) || !blob_at(g, q, 12, &o->body_core)) return corrupt(s);
  b->decl.kind = DECL_DEF;
  b->decl.origin = ORIGIN_PROGRAM;
  b->decl.is_law = (int)marked;
  {
    char *copy = arena_alloc(&s->arena, NAME_LIMIT + 1);
    if (!copy) return problem(s, "OOM", NULL, "no space for a binding");
    memcpy(copy, name, strlen(name) + 1);
    b->decl.name = copy;
  }
  b->role = (Role)role;
  b->proof = (int)proof;
  b->pin = (Pin)pin;
  if (pin) b->pinned = o->key;
  g->count++;
  return 1;
}

static int load_bindings(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  sqlite3_int64 count;
  unsigned objects = 0, i;
  int code, ok = 1;
  if (!prepare(s, &q, "SELECT n.slot,n.name,n.hash,n.marked,n.role,n.proof,n.pin,n.pinned,"
                       "o.signature,o.type,o.body,o.type_core,o.body_core "
                       "FROM names n LEFT JOIN objects o ON n.hash=o.hash ORDER BY n.slot")) return 0;
  while ((code = sqlite3_step(q)) == SQLITE_ROW) {
    if (!binding(g, q)) {
      ok = 0;
      break;
    }
  }
  if (ok && code != SQLITE_DONE) ok = db_error(s, "read bindings");
  if (!done(s, q, ok) || !scalar(s, "SELECT count(*) FROM objects", &count)) return 0;
  for (i = 0; i < g->count; i++)
    if (by_hash(g, i, g->items[i].object.key.tag) < 0) objects++;
  return (objects && objects == count) || corrupt(s);
}

static int check_edges(Graph *g) {
  Store *s = g->store;
  unsigned i, j, seen = 0, expected = 0;
  sqlite3_stmt *q = NULL;
  int code, ok = 1;
  for (i = 0; i < g->count; i++) {
    if (by_hash(g, i, g->items[i].object.key.tag) >= 0) continue;
    for (j = 0; j < i; j++) if (g->refs[i][j]) expected++;
  }
  if (!prepare(s, &q, "SELECT caller,callee,uses FROM edges")) return 0;
  while ((code = sqlite3_step(q)) == SQLITE_ROW) {
    StoreHash caller, callee;
    unsigned uses;
    int a, b;
    if (++seen > expected || !hash_at(q, 0, &caller) || !hash_at(q, 1, &callee) ||
        !bounded(q, 2, 3, &uses) || !uses ||
        (a = by_hash(g, g->count, caller.tag)) < 0 || (b = by_hash(g, g->count, callee.tag)) < 0 ||
        g->refs[a][b] != uses) {
      ok = corrupt(s);
      break;
    }
  }
  if (ok && code != SQLITE_DONE) ok = db_error(s, "read dependencies");
  return done(s, q, ok && seen == expected);
}

/* Compatibility must precede decoding any saved term. Rebuild just the
   current library with an empty guest and release it before graph checking.
   Rename uses the same prelude to check the new name without reading edges. */
static int compatible(const Graph *saved, const char *rename_to) {
  Store *s = saved->store;
  Store scratch;
  Graph *active;
  DeclList prelude;
  int ok;
  memset(&scratch, 0, sizeof scratch);
  arena_init(&scratch.arena, 128 * STORE_MIB);
  active = new_graph(&scratch);
  ok = active && front_load(&scratch.arena, "store", "", 0, &prelude, &scratch.diag) &&
       check_program(&scratch.arena, &prelude, &active->machine, &scratch.diag) &&
       encode_terms(active) && !scratch.diag.set;
  if (ok && (strcmp(saved->domain.tag, active->domain.tag) ||
             !same_blob(saved->library, active->library)))
    ok = problem(s, "STORE_DOMAIN", NULL, "the closed domain has changed");
  if (ok && rename_to) ok = check_available(&active->machine, rename_to);
  if (scratch.diag.set) {
    s->diag = scratch.diag;
    s->outside = scratch.outside;
    ok = 0;
  }
  arena_release(&scratch.arena);
  return ok || problem(s, "STORE_CHECK", NULL, "cannot check the active library");
}

static int check_header(Store *s, const char *rename_to) {
  Graph *saved = new_graph(s);
  return saved && metadata(saved) && compatible(saved, rename_to);
}

int db_load(Graph *g) {
  return metadata(g) && compatible(g, NULL) && load_bindings(g) &&
         verify_revision(g) && check_edges(g);
}

int db_same(const Graph *a, const Graph *b) {
  unsigned i;
  if (a->revision != b->revision || a->count != b->count || strcmp(a->seal.tag, b->seal.tag) ||
      strcmp(a->domain.tag, b->domain.tag) || !same_blob(a->library, b->library)) return 0;
  for (i = 0; i < a->count; i++) {
    const Binding *x = &a->items[i], *y = &b->items[i];
    if (strcmp(x->decl.name, y->decl.name) || strcmp(x->object.key.tag, y->object.key.tag) ||
        x->decl.is_law != y->decl.is_law || x->proof != y->proof || x->role != y->role ||
        x->pin != y->pin || strcmp(x->pinned.tag, y->pinned.tag) ||
        strcmp(x->object.signature.tag, y->object.signature.tag) ||
        memcmp(a->refs[i], b->refs[i], a->count) ||
        !same_blob(x->object.type, y->object.type) || !same_blob(x->object.body, y->object.body) ||
        !same_blob(x->object.type_core, y->object.type_core) ||
        !same_blob(x->object.body_core, y->object.body_core)) return 0;
  }
  return 1;
}

static int bind_text(sqlite3_stmt *q, int i, const char *s) {
  return sqlite3_bind_text(q, i, s, -1, SQLITE_STATIC) == SQLITE_OK;
}

static int bind_blob(sqlite3_stmt *q, int i, Blob b) {
  return b.size <= TERM_BYTES && sqlite3_bind_blob(q, i, b.data, (int)b.size, SQLITE_STATIC) == SQLITE_OK;
}

static int write_row(Store *s, sqlite3_stmt *q, int ready) {
  if (!ready || sqlite3_step(q) != SQLITE_DONE || sqlite3_reset(q) != SQLITE_OK ||
      sqlite3_clear_bindings(q) != SQLITE_OK) return db_error(s, "write checked revision");
  return 1;
}

static int save_meta(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  int ok;
  if (!prepare(s, &q, "INSERT OR REPLACE INTO meta VALUES(1,?1,'sha256',?2,?3,?4,?5)")) return 0;
  ok = sqlite3_bind_int(q, 1, STORE_FORMAT) == SQLITE_OK &&
       sqlite3_bind_int64(q, 2, g->revision) == SQLITE_OK && bind_text(q, 3, g->domain.tag) &&
       bind_blob(q, 4, g->library) && bind_text(q, 5, g->seal.tag);
  ok = write_row(s, q, ok);
  return done(s, q, ok);
}

static int save_objects(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  unsigned i;
  int ok = 1;
  if (!prepare(s, &q, "INSERT OR IGNORE INTO objects VALUES(?1,?2,?3,?4,?5,?6)")) return 0;
  for (i = 0; i < g->count && ok; i++) {
    const Object *o = &g->items[i].object;
    if (!g->items[i].affected) continue;
    ok = write_row(s, q, bind_text(q, 1, o->key.tag) && bind_text(q, 2, o->signature.tag) &&
                   bind_blob(q, 3, o->type) && bind_blob(q, 4, o->body) &&
                   bind_blob(q, 5, o->type_core) && bind_blob(q, 6, o->body_core));
  }
  return done(s, q, ok);
}

static int save_names(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  unsigned i;
  int ok = 1;
  if (!prepare(s, &q, "INSERT INTO names VALUES(?1,?2,?3,?4,?5,?6,?7,?8) "
                      "ON CONFLICT(slot) DO UPDATE SET hash=?3,marked=?4,role=?5,proof=?6,pin=?7,pinned=?8 "
                      "WHERE hash<>?3 OR marked<>?4 OR role<>?5 OR proof<>?6 OR pin<>?7 OR pinned<>?8")) return 0;
  for (i = 0; i < g->count && ok; i++) {
    const Binding *b = &g->items[i];
    ok = write_row(s, q, sqlite3_bind_int(q, 1, (int)i) == SQLITE_OK && bind_text(q, 2, b->decl.name) &&
                   bind_text(q, 3, b->object.key.tag) && sqlite3_bind_int(q, 4, b->decl.is_law) == SQLITE_OK &&
                   sqlite3_bind_int(q, 5, b->role) == SQLITE_OK && sqlite3_bind_int(q, 6, b->proof) == SQLITE_OK &&
                   sqlite3_bind_int(q, 7, b->pin) == SQLITE_OK && bind_text(q, 8, b->pinned.tag));
  }
  return done(s, q, ok);
}

static int save_edges(Graph *g) {
  Store *s = g->store;
  sqlite3_stmt *q = NULL;
  unsigned i, j;
  int ok = 1;
  if (!prepare(s, &q, "INSERT OR IGNORE INTO edges VALUES(?1,?2,?3)")) return 0;
  for (i = 0; i < g->count && ok; i++) {
    if (!g->items[i].affected) continue;
    for (j = 0; j < i && ok; j++) {
      if (!g->refs[i][j]) continue;
      ok = write_row(s, q, bind_text(q, 1, g->items[i].object.key.tag) &&
                     bind_text(q, 2, g->items[j].object.key.tag) &&
                     sqlite3_bind_int(q, 3, g->refs[i][j]) == SQLITE_OK);
    }
  }
  return done(s, q, ok);
}

int db_save(Graph *g) {
  Store *s = g->store;
  Graph *readback;
  Store audit;
  int ok;
  if (!save_objects(g) || !save_names(g) || !save_edges(g) ||
      !db_exec(s, "DELETE FROM edges WHERE caller NOT IN (SELECT hash FROM names)") ||
      !db_exec(s, "DELETE FROM objects WHERE hash NOT IN (SELECT hash FROM names)") ||
      !save_meta(g)) return 0;
  /* A cold open must be able to reproduce the same checked terms with
     its own fuel and arena. Borrow the writer connection, never its cache. */
  memset(&audit, 0, sizeof audit);
  audit.db = s->db;
  arena_init(&audit.arena, 1024 * STORE_MIB);
  readback = new_graph(&audit);
  ok = readback && db_load(readback) && db_same(g, readback);
  if (audit.diag.set) {
    s->diag = audit.diag;
    s->outside = audit.outside;
  }
  arena_release(&audit.arena);
  return ok || corrupt(s);
}

int db_rename(Store *s, const char *from, const char *to) {
  sqlite3_stmt *q = NULL;
  int ok, result;
  if (!check_name(s, from) || !check_name(s, to) || !check_header(s, to)) return 0;
  if (!prepare(s, &q, "UPDATE names SET name=?1 WHERE name=?2")) return 0;
  ok = bind_text(q, 1, to) && bind_text(q, 2, from);
  result = ok ? sqlite3_step(q) : SQLITE_ERROR;
  if ((result & 255) == SQLITE_CONSTRAINT)
    ok = problem(s, "REFUSE_NAME", to, "name already bound");
  else if (result != SQLITE_DONE) ok = db_error(s, "rename");
  else if (sqlite3_changes(s->db) != 1) ok = problem(s, "NAME_UNKNOWN", from, "no such binding");
  return done(s, q, ok);
}
