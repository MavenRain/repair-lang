/* Exercise the public driver. SQLite reads the reports independently. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "driver.h"
#include "guest.h"
#include "store.h"

typedef struct {
  char out[32768], err[2048];
  int status;
} Reply;

static int collect(FILE *f, char *buf, size_t cap) {
  size_t n;
  if (fflush(f) || fseek(f, 0, SEEK_SET)) return 0;
  n = fread(buf, 1, cap, f);
  if (n == cap || ferror(f) || !feof(f) || memchr(buf, 0, n)) return 0;
  buf[n] = 0;
  return 1;
}

static int invoke_argv(Reply *r, int argc, char **args) {
  FILE *out = tmpfile(), *err = tmpfile();
  int ok = 0;
  if (out && err) {
    r->status = langc_run(argc, args, out, err);
    ok = collect(out, r->out, sizeof r->out) && collect(err, r->err, sizeof r->err);
  }
  if (out && fclose(out)) ok = 0;
  if (err && fclose(err)) ok = 0;
  return ok;
}

static int invoke(Reply *r, char *verb, char *flag, char *path) {
  char *args[] = {"langc", verb, flag ? flag : path, flag ? path : NULL, NULL};
  return invoke_argv(r, flag ? 4 : 3, args);
}

static const char *expected_hint(const char *code) {
  if (!code) return "";
  if (!strcmp(code, "USAGE")) return "langc check --json PROG";
  if (!strcmp(code, "IO")) return "file permissions";
  if (!strcmp(code, "IO_SIZE")) return "below 1 MiB";
  if (!strcmp(code, "LEX_NAT_RANGE")) return "18446744073709551615";
  if (!strcmp(code, "LEX_CHAR")) return "separate names from numbers";
  if (!strcmp(code, "PARSE_EXPECT")) return "def NAME : TYPE := TERM";
  if (!strcmp(code, "NAME_UNKNOWN")) return "before its first use";
  if (!strcmp(code, "REFUSE_NAME")) return "outside the reserved domain";
  if (!strcmp(code, "REFUSE_DATA")) return "closed domain";
  if (!strcmp(code, "REFUSE_REC")) return "structural fold";
  if (!strcmp(code, "REFUSE_AXIOM")) return "definition with a body";
  if (!strcmp(code, "REFUSE_AUTHORITY")) return "authorized adapter";
  if (!strcmp(code, "LAW_TYPE")) return "Path or PathP";
  if (!strcmp(code, "PATH_END")) return "Compare the endpoints";
  if (!strcmp(code, "DIM_KIND")) return "Use I for equality";
  if (!strcmp(code, "FIN_RANGE")) return "below the Fin bound";
  if (!strcmp(code, "REFUSE_TRAP")) return "addFits or mulFits";
  if (!strcmp(code, "REFUSE_PARTIAL")) return "Use nonZero";
  if (!strcmp(code, "REFUSE_TARGET") || !strcmp(code, "REFUSE_WASM"))
    return "bounded word operations";
  if (!strcmp(code, "TYPE_INFER")) return "explicit type";
  if (!strncmp(code, "TYPE_", 5)) return "dependent indices";
  if (strstr(code, "LIMIT") || strstr(code, "BUDGET") || strstr(code, "DEPTH") ||
      strstr(code, "FUEL") || !strcmp(code, "OOM"))
    return "published resource bounds";
  return "Check the named rule in the kernel guide";
}

typedef struct {
  char *path;
  int status, parsed, typed, proofs;
  const char *code, *name;
  int line, col;
  const char *hint;
} Case;

static int report(sqlite3 *db, const Case *c, const char *line) {
  static const char sql[] =
    "SELECT json_valid(?1) AND json_extract(?1,'$.schema')='repair-check-v1' "
    "AND json_type(?1,'$.ok')=iif(?2=0,'true','false') "
    "AND json_extract(?1,'$.counts.parsed')=?3 "
    "AND json_extract(?1,'$.counts.typed')=?4 "
    "AND json_extract(?1,'$.counts.laws_discharged')=?5 "
    "AND json_array_length(?1,'$.diagnostics')=(?2!=0) AND (?2=0 OR ("
    "json_extract(?1,'$.diagnostics[0].code')=?6 AND "
    "json_extract(?1,'$.diagnostics[0].def')=?7 AND "
    "json_extract(?1,'$.diagnostics[0].line')=?8 AND "
    "json_extract(?1,'$.diagnostics[0].col')=?9 AND "
    "length(json_extract(?1,'$.diagnostics[0].message'))>0 AND "
    "json_type(?1,'$.diagnostics[0].hint')='text' AND "
    "instr(json_extract(?1,'$.diagnostics[0].hint'),?10)>0))";
  sqlite3_stmt *q = NULL;
  const char *lf = strchr(line, '\n');
  const char *want_hint = c->hint ? c->hint : expected_hint(c->code);
  int ok = lf && !lf[1] && sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK &&
    sqlite3_bind_text(q, 1, line, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_bind_int(q, 2, c->status) == SQLITE_OK &&
    sqlite3_bind_int(q, 3, c->parsed) == SQLITE_OK &&
    sqlite3_bind_int(q, 4, c->typed) == SQLITE_OK &&
    sqlite3_bind_int(q, 5, c->proofs) == SQLITE_OK &&
    sqlite3_bind_text(q, 6, c->code, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_bind_text(q, 7, c->name, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_bind_int(q, 8, c->line) == SQLITE_OK &&
    sqlite3_bind_int(q, 9, c->col) == SQLITE_OK &&
    sqlite3_bind_text(q, 10, want_hint, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_step(q) == SQLITE_ROW &&
    sqlite3_column_int(q, 0) == 1 && sqlite3_step(q) == SQLITE_DONE;
  if (sqlite3_finalize(q) != SQLITE_OK) ok = 0;
  return ok;
}

static int check_case(sqlite3 *db, const Case *c) {
  Reply plain, json, fmt;
  if (!invoke(&plain, "check", NULL, c->path) ||
      !invoke(&json, "check", "--json", c->path)) return 0;
  if (plain.status != c->status || json.status != plain.status ||
      strcmp(plain.out, c->status ? "" : "ok\n") ||
      strcmp(json.err, plain.err) || !report(db, c, json.out)) {
    fprintf(stderr, "%s: check %d, json %d\n%s%s", c->path, plain.status, json.status,
            json.err, json.out);
    return 0;
  }
  if (!c->status) return !plain.err[0];
  return strstr(plain.err, c->code) &&
    invoke(&fmt, "fmt", NULL, c->path) && fmt.status == c->status &&
    !fmt.out[0] && !strcmp(fmt.err, plain.err) &&
    invoke(&fmt, "fmt", "--check", c->path) && fmt.status == c->status &&
    !fmt.out[0] && !strcmp(fmt.err, plain.err);
}

/* Inspect the compiler's accepted prefix separately. Use the store's
   proposition classifier for the small telescopes in this corpus. */
static int refusal_prefix(sqlite3 *db, char *path) {
  Case c = {path, 1, 0, 0, 0, NULL, NULL, 0, 0, NULL};
  Guest g;
  Arena arena;
  Diag diag, sense;
  size_t i, n;
  char *source;
  int ok;
  arena_init(&arena, GUEST_ARENA_BYTES);
  diag_init(&diag);
  diag_init(&sense);
  ok = read_source(&arena, path, &source, &n, &diag);
  if (ok && compile_guest(&g, &arena, &diag, path, source, n)) {
    target_release(&g.image);
    ok = 0;
  }
  if (ok && diag.set) {
    c.code = diag.code;
    c.name = diag.def;
    c.line = diag.line;
    c.col = diag.col;
    c.hint = expected_hint(diag.code);
    for (i = 0; i < g.decls.count; i++) {
      const Decl *d = &g.decls.items[i];
      if (d->origin == ORIGIN_PROGRAM) c.parsed++;
    }
    if (g.machine.def_count > 0) {
      Machine view = g.machine;
      Arena scratch;
      size_t bytes = view.def_count * sizeof *view.defs;
      arena_init(&scratch, GUEST_ARENA_BYTES);
      view.arena = &scratch;
      view.diag = &sense;
      view.depth = 0;
      view.converted = NULL;
      view.wall_env = NULL;
      view.has_probe = 0;
      view.in_const_check = 0;
      view.quote_expand = 0;
      view.fuel = EVAL_FUEL_STEPS;
      view.defs = arena_alloc(&scratch, bytes);
      if (!view.defs) {
        diag_fail(&sense, "OOM", NULL, "no space to count checked proofs");
      } else {
        memcpy(view.defs, g.machine.defs, bytes);
        for (i = 0; i < view.def_count && !sense.set; i++) {
          const DefInfo *d = &view.defs[i];
          if (d->origin != ORIGIN_PROGRAM) continue;
          c.typed++;
          view.def = d->name;
          if (d->law_only || check_proposition(&view, d->type)) c.proofs++;
        }
      }
      arena_release(&scratch);
    }
  }
  arena_release(&arena);
  return ok && diag.set && !sense.set && check_case(db, &c);
}

static int formatting(void) {
  static const char want[] =
    "def s0v0 : Nat -> Nat := fun s1v0 => s1v0\n"
    "def twin : Nat -> Nat := fun s1v0 => s1v0\n"
    "def seen : Nat := s0v0 7\n";
  char *source = "test/s15/mixed.lang";
  Reply r;
  return invoke(&r, "fmt", NULL, source) && !r.status && !r.err[0] &&
         !strcmp(r.out, want) && invoke(&r, "fmt", "--check", source) &&
         r.status == 1 && !r.out[0] && strstr(r.err, "FMT_DIFF") &&
         invoke(&r, "fmt", NULL, source) && !r.status && !strcmp(r.out, want);
}

static int size_checks(sqlite3 *db) {
  char name[] = "build/report-XXXXXX";
  Case c = {name, 0, 0, 0, 0, NULL, NULL, 0, 0, NULL};
  Reply r;
  int fd = mkstemp(name);
  int ok;
  if (fd < 0) return 0;
  ok = check_case(db, &c) &&
       invoke(&r, "fmt", NULL, name) && !r.status && !r.out[0] && !r.err[0] &&
       invoke(&r, "fmt", "--check", name) && !r.status && !r.out[0] && !r.err[0] &&
       write(fd, "--", 2) == 2 &&
       ftruncate(fd, 1048576) == 0 && check_case(db, &c) &&
       invoke(&r, "fmt", NULL, name) && !r.status && !r.out[0] && !r.err[0] &&
       invoke(&r, "fmt", "--check", name) && r.status == 1 && !r.out[0] && strstr(r.err, "FMT_DIFF") &&
       ftruncate(fd, 1048577) == 0;
  if (close(fd)) ok = 0;
  c.status = 2;
  c.code = "IO_SIZE";
  c.name = "-";
  c.hint = "below 1 MiB";
  if (ok) ok = check_case(db, &c);
  if (unlink(name)) ok = 0;
  return ok;
}

static int roundtrip_fmt(sqlite3 *db, char *name, const Case *c) {
  Reply r;
  FILE *file;
  int ok;
  if (!check_case(db, c) || !invoke(&r, "fmt", NULL, name) || r.status || r.err[0]) return 0;
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs(r.out, file) >= 0;
  return !fclose(file) && ok && check_case(db, c) &&
         invoke(&r, "fmt", "--check", name) && !r.status && !r.out[0] && !r.err[0];
}

static int bounded_format(sqlite3 *db, char *name) {
  Reply r;
  FILE *file;
  unsigned i;
  int ok;
  Case c = {name, 0, 1, 1, 1, NULL, NULL, 0, 0, NULL};
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("def wide : (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Type 0) -> Path (Type 0) a0 a0 := fun (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Type 0) => refl\n", file) >= 0;
  if (fclose(file) || !ok || !check_case(db, &c) ||
      !invoke(&r, "fmt", NULL, name) || r.status || !strstr(r.out, "s0v192")) return 0;
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs(r.out, file) >= 0;
  if (fclose(file) || !ok || !check_case(db, &c) ||
      !invoke(&r, "fmt", "--check", name) || r.status || r.out[0] || r.err[0]) return 0;

  /* Wide non-entry Nat path proofs (both law def and plain def) must pass,
     while an actual scalar entry with >16 Nat parameters stays refused. */
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("law def wideNat : (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) -> Path Nat a0 a0 := fun (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) => refl\ndef wideNatPlain : (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "b%u ", i) > 0;
  if (ok) ok = fputs(": Nat) -> Path Nat b0 b0 := fun (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "b%u ", i) > 0;
  if (ok) ok = fputs(": Nat) => refl\n", file) >= 0;
  c = (Case){name, 0, 2, 2, 2, NULL, NULL, 0, 0, NULL};
  if (fclose(file) || !ok || !roundtrip_fmt(db, name, &c)) return 0;

  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("def tooWideEntry : (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) -> Nat := fun (", file) >= 0;
  for (i = 0; ok && i < 193; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) => a0\n", file) >= 0;
  c = (Case){name, 1, 1, 1, 0, "REFUSE_BUDGET", "tooWideEntry", 1, 1, "published resource bounds"};
  if (fclose(file) || !ok || !check_case(db, &c)) return 0;

  /* Each declaration is within scope. Expanding the aliases reveals
     320 parameters ending in a path, without 320 nested syntax nodes. */
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("def Inner : Type 0 := (", file) >= 0;
  for (i = 0; ok && i < 160; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) -> Path Nat 0 0\ndef Outer : Type 0 := (", file) >= 0;
  for (i = 0; ok && i < 160; i++) ok = fprintf(file, "b%u ", i) > 0;
  if (ok) ok = fputs(": Nat) -> Inner\ndef preserve : Outer -> Outer := fun witness => witness\n"
                     "def mkOuter : Outer := fun (", file) >= 0;
  for (i = 0; ok && i < 160; i++) ok = fprintf(file, "b%u ", i) > 0;
  if (ok) ok = fputs(": Nat) => fun (", file) >= 0;
  for (i = 0; ok && i < 160; i++) ok = fprintf(file, "a%u ", i) > 0;
  if (ok) ok = fputs(": Nat) => refl\n", file) >= 0;
  c = (Case){name, 0, 4, 4, 2, NULL, NULL, 0, 0, NULL};
  if (fclose(file) || !ok || !check_case(db, &c)) return 0;

  /* Admission of a marked law retains the original scope bound. */
  file = fopen(name, "ab");
  if (!file) return 0;
  ok = fputs("law def tooWide : Outer -> Outer := fun witness => witness\n", file) >= 0;
  c = (Case){name, 1, 5, 4, 2, "SCOPE_LIMIT", "tooWide", 5, 1, "published resource bounds"};
  if (fclose(file) || !ok || !check_case(db, &c)) return 0;

  /* Canonical printing must not amplify parser depth across lambdas,
     applications, arrow/sigma chains, or flat interval joins. */
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("def bareLam : (", file) >= 0;
  for (i = 0; ok && i < 64; i++) ok = fprintf(file, "x%u ", i) > 0;
  if (ok) ok = fputs(": Unit) -> Unit := fun", file) >= 0;
  for (i = 0; ok && i < 64; i++) ok = fprintf(file, " x%u", i) > 0;
  if (ok) ok = fputs(" => unit\ndef call64 : Unit := bareLam", file) >= 0;
  for (i = 0; ok && i < 64; i++) ok = fputs(" unit", file) >= 0;
  if (ok) ok = fputs("\ndef arrow96 : Type 0 := ", file) >= 0;
  for (i = 0; ok && i < 96; i++) ok = fputs("Unit -> ", file) >= 0;
  if (ok) ok = fputs("Unit\ndef sigma96 : Type 0 := ", file) >= 0;
  for (i = 0; ok && i < 96; i++) ok = fprintf(file, "(a%u : Unit) * ", i) > 0;
  if (ok) ok = fputs("Unit\ndef join185 : (i : I) -> Path Nat 0 0 -> Nat := fun i p => p @ (i", file) >= 0;
  for (i = 0; ok && i < 185; i++) ok = fputs(" \\/ i", file) >= 0;
  if (ok) ok = fputs(")\ndef deepUniv : Unit -> Type 1 := fun x => ", file) >= 0;
  for (i = 0; ok && i < 189; i++) ok = fputs("Unit -> ", file) >= 0;
  if (ok) ok = fputs("Option Type 0\n", file) >= 0;
  c = (Case){name, 0, 6, 6, 0, NULL, NULL, 0, 0, NULL};
  if (fclose(file) || !ok || !roundtrip_fmt(db, name, &c) ||
      !invoke(&r, "fmt", NULL, name) || r.status ||
      !strstr(r.out, "Option Type 0") || strstr(r.out, "(Type 0)")) return 0;

  /* 255-byte vs 256-byte names, including line/col on truncated Diag.def. */
  c = (Case){name, 0, 1, 1, 0, NULL, NULL, 0, 0, NULL};
  for (i = 255; i <= 256; i++) {
    char key[257];
    memset(key, 'a', i);
    key[i] = 0;
    file = fopen(name, "wb");
    if (!file) return 0;
    ok = fprintf(file, "def %s : Type 0 := Nat\n", key) > 0;
    if (fclose(file) || !ok || !check_case(db, &c) || !invoke(&r, "fmt", NULL, name)) return 0;
    if (i == 255 && (r.status || !strstr(r.out, key))) return 0;
    if (i == 256 && (r.status != 1 || r.out[0] || !strstr(r.err, "REFUSE_NAME"))) return 0;
  }
  {
    char p255[256], p256[257];
    memset(p255, 'a', 255);
    p255[255] = 0;
    memset(p256, 'a', 256);
    p256[256] = 0;
    file = fopen(name, "wb");
    if (!file) return 0;
    ok = fprintf(file, "def %s : Nat := 0\n", p256) > 0;
    c = (Case){name, 1, 1, 1, 0, "REFUSE_BUDGET", p255, 1, 1, "published resource bounds"};
    if (fclose(file) || !ok || !check_case(db, &c)) return 0;

    file = fopen(name, "wb");
    if (!file) return 0;
    ok = fprintf(file, "def %s : Type 0 := Nat\ndef %s : Nat := 0\n", p255, p256) > 0;
    c = (Case){name, 1, 2, 2, 0, "REFUSE_BUDGET", p255, 2, 1, "published resource bounds"};
    if (fclose(file) || !ok || !check_case(db, &c)) return 0;
  }

  /* EVAL_FUEL must map to the resource-bounds hint, not the generic fallback. */
  file = fopen(name, "wb");
  if (!file) return 0;
  ok = fputs("def T0 : Type 0 := Nat\ndef t0 : T0 := 0\n", file) >= 0;
  for (i = 1; ok && i <= 24; i++)
    ok = fprintf(file, "def T%u : Type 0 := Prod T%u T%u\ndef t%u : T%u := pair t%u t%u\n",
                 i, i - 1, i - 1, i, i, i - 1, i - 1) > 0;
  if (ok) ok = fputs("def deepFuel : Path T24 t24 t24 := refl\n", file) >= 0;
  c = (Case){name, 1, 51, 50, 0, "EVAL_FUEL", "deepFuel", 51, 1, "published resource bounds"};
  if (fclose(file) || !ok || !check_case(db, &c)) return 0;

  /* 512 bindings format cleanly; 513 exceed FMT_LIMIT. */
  c = (Case){name, 0, 512, 512, 0, NULL, NULL, 0, 0, NULL};
  file = fopen(name, "wb");
  if (!file) return 0;
  for (i = 0; ok && i < 512; i++) ok = fprintf(file, "def binding%u : Type 0 := Nat\n", i) > 0;
  if (fclose(file) || !ok || !check_case(db, &c) ||
      !invoke(&r, "fmt", NULL, name) || r.status || r.err[0] || !strstr(r.out, "binding511") ||
      !invoke(&r, "fmt", "--check", name) || r.status || r.out[0] || r.err[0]) return 0;

  file = fopen(name, "ab");
  if (!file) return 0;
  ok = fputs("def binding512 : Type 0 := Nat\n", file) >= 0;
  c.parsed = c.typed = 513;
  if (fclose(file) || !ok || !check_case(db, &c) ||
      !invoke(&r, "fmt", NULL, name) || r.status != 1 || r.out[0] || !strstr(r.err, "FMT_LIMIT") ||
      !invoke(&r, "fmt", "--check", name) || r.status != 1 || r.out[0] || !strstr(r.err, "FMT_LIMIT"))
    return 0;

  /* Rendered output exceeding 1 MiB from a compact input must refuse with FMT_LIMIT. */
  {
    char long_alias[256];
    memset(long_alias, 'q', 255);
    long_alias[255] = 0;
    file = fopen(name, "wb");
    if (!file) return 0;
    ok = fprintf(file, "def %s : Type 0 := Nat\ndef b : Type 0 := Nat\n", long_alias) > 0;
    for (i = 0; ok && i < 260; i++)
      ok = fprintf(file, "def c%u : Type 0 := b -> b -> b -> b -> b -> b -> b -> b -> "
                         "b -> b -> b -> b -> b -> b -> b -> b\n", i) > 0;
    c = (Case){name, 0, 262, 262, 0, NULL, NULL, 0, 0, NULL};
    if (fclose(file) || !ok || !check_case(db, &c) ||
        !invoke(&r, "fmt", NULL, name) || r.status != 1 || r.out[0] ||
        !strstr(r.err, "FMT_LIMIT") || !strstr(r.err, "1 MiB") ||
        !invoke(&r, "fmt", "--check", name) || r.status != 1 || r.out[0] ||
        !strstr(r.err, "FMT_LIMIT") || !strstr(r.err, "1 MiB")) return 0;
  }
  return 1;
}

static int boundary_cases(sqlite3 *db) {
  char name[] = "build/bounds-XXXXXX";
  int fd = mkstemp(name);
  int ok;
  if (fd < 0) return 0;
  ok = !close(fd) && bounded_format(db, name);
  if (unlink(name)) ok = 0;
  if (!ok) fprintf(stderr, "Format bounds or proof telescope failed\n");
  return ok;
}

static int usage_json(sqlite3 *db) {
  static char *const json_bad[][5] = {
    {"langc", "check", "--json", NULL, NULL},
    {"langc", "check", "--json", "a", "b"},
    {"langc", "check", "--json", "--flag", NULL},
    {"langc", "check", "--json", "", NULL}
  };
  static char *const plain_bad[][5] = {
    {"langc", "check", "", NULL, NULL},
    {"langc", "fmt", "", NULL, NULL},
    {"langc", "fmt", "--check", NULL, NULL},
    {"langc", "fmt", "--check", "--flag", NULL},
    {"langc", "fmt", "--check", "", NULL},
    {"langc", "fmt", "--bad", NULL, NULL},
    {"langc", "fmt", "--bad", "a", NULL},
    {"langc", "mcp", "extra", NULL, NULL}
  };
  Reply r;
  Case c = {NULL, 2, 0, 0, 0, "USAGE", "-", 0, 0, "langc check --json PROG"};
  size_t i;
  for (i = 0; i < sizeof json_bad / sizeof *json_bad; i++) {
    int argc = 0;
    char *argv[6];
    while (argc < 5 && json_bad[i][argc]) {
      argv[argc] = json_bad[i][argc];
      argc++;
    }
    argv[argc] = NULL;
    if (!invoke_argv(&r, argc, argv) || r.status != 2 ||
        !strstr(r.err, "langc: USAGE:") || !strstr(r.err, "usage:") ||
        !report(db, &c, r.out)) {
      fprintf(stderr, "JSON usage check failed at %zu\n", i);
      return 0;
    }
  }
  for (i = 0; i < sizeof plain_bad / sizeof *plain_bad; i++) {
    int argc = 0;
    char *argv[6];
    while (argc < 5 && plain_bad[i][argc]) {
      argv[argc] = plain_bad[i][argc];
      argc++;
    }
    argv[argc] = NULL;
    if (!invoke_argv(&r, argc, argv) || r.status != 2 || r.out[0] ||
        !strstr(r.err, "langc: USAGE:") || !strstr(r.err, "usage:")) {
      fprintf(stderr, "Plain usage check failed at %zu\n", i);
      return 0;
    }
  }
  /* Broken stdout must not suppress stderr diagnostics on check --json usage. */
  {
    char *args[] = {"langc", "check", "--json", NULL};
    FILE *ro = fopen("examples/checked.lang", "rb"), *err = tmpfile();
    int ok = ro && err && langc_run(3, args, ro, err) == 2 &&
             collect(err, r.err, sizeof r.err) &&
             strstr(r.err, "langc: USAGE:") && strstr(r.err, "usage:");
    if (ro && fclose(ro)) ok = 0;
    if (err && fclose(err)) ok = 0;
    if (!ok) {
      fprintf(stderr, "Broken stdout suppressed JSON usage stderr\n");
      return 0;
    }
  }
  /* Null non-empty inline source must report IO with exit 2. */
  {
    Diag d;
    FILE *out = tmpfile();
    Case io = {NULL, 2, 0, 0, 0, "IO", "-", 0, 0, "file permissions"};
    int ok = out && langc_source(SOURCE_JSON, NULL, 1, out, &d) == 2 &&
             d.set && !strcmp(d.code, "IO") &&
             collect(out, r.out, sizeof r.out) && report(db, &io, r.out);
    if (out && fclose(out)) ok = 0;
    if (!ok) {
      fprintf(stderr, "Null inline source did not exit 2 with IO\n");
      return 0;
    }
  }
  /* First-failure-wins: lex_source must not overwrite existing Diag line/col. */
  {
    Arena a;
    TokenList toks;
    Diag d;
    int ok;
    arena_init(&a, 65536);
    diag_init(&d);
    d.line = 7;
    d.col = 9;
    diag_fail(&d, "PRIOR", "first", "already failed");
    ok = !lex_source(&a, "test", "#", 1, &toks, &d) &&
         !strcmp(d.code, "PRIOR") && d.line == 7 && d.col == 9;
    arena_release(&a);
    if (!ok) {
      fprintf(stderr, "lex_source overwrote prior Diag position\n");
      return 0;
    }
  }
  return 1;
}

/* Exhaust only the reporting budget after checking. An earlier
   checker refusal must stay first, with the incomplete count marked. */
static int report_limit(sqlite3 *db, int rejected) {
  static const char input[] =
    "def accepted : Path Nat 0 0 := refl\n"
    "def refused : Path Nat 0 1 := refl\n";
  const char *first = strchr(input, '\n');
  size_t n = rejected ? sizeof input - 1 : (size_t)(first - input) + 1;
  char buf[4096];
  Guest g;
  Arena arena, tiny;
  Diag d;
  sqlite3_stmt *s = NULL;
  FILE *out = tmpfile();
  int compiled, ok;
  diag_init(&d);
  arena_init(&arena, GUEST_ARENA_BYTES);
  arena_init(&tiny, 1);
  compiled = compile_guest(&g, &arena, &d, "test", input, n);
  if (compiled) target_release(&g.image);
  g.machine.arena = &tiny;
  ok = compiled == !rejected && out &&
    guest_report(&g, &d, rejected, out) == (rejected ? 1 : 2) &&
    collect(out, buf, sizeof buf) &&
    sqlite3_prepare_v2(db,
      "SELECT json_type(?1,'$.ok')='false' AND json_type(?1,'$.counts_complete')='false' "
      "AND json_extract(?1,'$.counts.typed')=1 AND json_array_length(?1,'$.diagnostics')=1+?2 "
      "AND json_extract(?1,'$.diagnostics[#-1].code')='OOM' "
      "AND instr(json_extract(?1,'$.diagnostics[#-1].hint'),'published resource bounds')>0 "
      "AND (?2=0 OR (json_extract(?1,'$.diagnostics[0].code')='PATH_END' "
      "AND instr(json_extract(?1,'$.diagnostics[0].hint'),'Compare the endpoints')>0))",
      -1, &s, NULL) == SQLITE_OK && sqlite3_bind_text(s, 1, buf, -1, SQLITE_STATIC) == SQLITE_OK &&
    sqlite3_bind_int(s, 2, rejected) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW &&
    sqlite3_column_int(s, 0) == 1 && sqlite3_step(s) == SQLITE_DONE;
  if (sqlite3_finalize(s) != SQLITE_OK) ok = 0;
  if (out && fclose(out)) ok = 0;
  arena_release(&tiny);
  arena_release(&arena);
  if (!ok) fprintf(stderr, "Missing incomplete report, prior refusal %d\n", rejected);
  return ok;
}

int protocol_checks(sqlite3 *db);

int main(int argc, char **argv) {
  static const Case cases[] = {
    {"examples/checked.lang", 0, 4, 4, 2, NULL, NULL, 0, 0, NULL},
    {"examples/skill/spare.lang", 0, 2, 2, 1, NULL, NULL, 0, 0, NULL},
    {"examples/skill/advance.lang", 0, 2, 2, 1, NULL, NULL, 0, 0, NULL},
    {"examples/skill/divide.lang", 0, 2, 2, 1, NULL, NULL, 0, 0, NULL},
    {"examples/skill/proposal.lang", 0, 4, 4, 1, NULL, NULL, 0, 0, NULL},
    {"test/s15/forms.lang", 0, 10, 10, 2, NULL, NULL, 0, 0, NULL},
    {"test/s15/mixed.lang", 0, 3, 3, 0, NULL, NULL, 0, 0, NULL},
    {"test/s15/lex.lang", 1, 0, 0, 0, "LEX_CHAR", "-", 2, 1, "separate names from numbers"},
    {"test/parse/nat-range.lang", 1, 0, 0, 0, "LEX_NAT_RANGE", "-", 1, 16, "18446744073709551615"},
    {"test/s2/refuse/reversal.lang", 1, 0, 0, 0, "DIM_KIND", "-", 2, 24, "Use I for equality"},
    {"test/s15/parse.lang", 1, 1, 0, 0, "PARSE_EXPECT", "broken", 3, 1, "def NAME : TYPE := TERM"},
    {"test/check/axiom.lang", 1, 1, 0, 0, "REFUSE_AXIOM", "magic", 1, 1, "definition with a body"},
    {"test/s15/partial.lang", 1, 4, 2, 1, "PATH_END", "refused", 3, 1, "Compare the endpoints"},
    {"test/s2/refuse/residual-option.lang", 1, 3, 3, 1, "REFUSE_TARGET", "residualOption", 3, 1, "bounded word operations"},
    {"no/\"such\\input\n\377", 2, 0, 0, 0, "IO", "-", 0, 0, "file permissions"}
  };
  size_t i;
  int j;
  sqlite3 *db = NULL;
  int ok;
  if (argc < 2) {
    fprintf(stderr, "usage: s15-test REFUSAL...\n");
    return 2;
  }
  ok = sqlite3_open(":memory:", &db) == SQLITE_OK;
  for (i = 0; ok && i < sizeof cases / sizeof *cases; i++) ok = check_case(db, &cases[i]);
  for (j = 1; ok && j < argc; j++) {
    ok = refusal_prefix(db, argv[j]);
    if (!ok) fprintf(stderr, "refusal prefix mismatch for %s\n", argv[j]);
  }
  if (ok) ok = size_checks(db) && formatting() && boundary_cases(db) &&
               usage_json(db) && report_limit(db, 0) && report_limit(db, 1) &&
               protocol_checks(db);
  if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
  if (!ok) {
    fprintf(stderr, "S15 command checks failed after case %zu\n", i);
    return 1;
  }
  return printf("S15: checked guest counts, plain diagnostics, formatting and %d refusal prefixes\n",
                argc - 1) < 0 ? 2 : 0;
}
