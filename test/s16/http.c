/* Start the actual loopback binary. All grants in this test are synthetic. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include "driver.h"
#include "guest.h"
#include "store/hash.h"

#ifndef HTTP_BIN
#define HTTP_BIN "build/repair-http"
#endif
#define EXPECT(x) do { if (!(x)) { fprintf(stderr, "http test line %d: %s\n", \
  __LINE__, #x); return 0; } } while (0)
#define KEY_A "0123456789abcdef0123456789abcdef"
#define KEY_B "11111111111111111111111111111111"
#define KEY_C "22222222222222222222222222222222"
#define KEY_D "33333333333333333333333333333333"
#define TOKEN_A KEY_A KEY_A
#define TOKEN_B KEY_B KEY_B
#define TOKEN_C KEY_C KEY_C
#define TOKEN_D KEY_D KEY_D
#define KEY(k) "Idempotency-Key: " k "\r\n"
#define TICKET(v) "Repair-Receipt: " v "\r\n"
#define SMALL "{\"source\":\"def word : Nat := 7\\n\"}"
#define SMALL_REPORT "{\"schema\":\"repair-check-v1\",\"ok\":true,\"counts\":" \
  "{\"parsed\":1,\"typed\":1,\"laws_discharged\":0},\"diagnostics\":[]}\n"
#define JSON "Content-Type: application/json\r\n"

typedef struct {
  pid_t pid;
  FILE *stream;
  unsigned port;
} Server;

static int read_text(const char *path, char *buf, size_t cap) {
  FILE *f = fopen(path, "rb");
  size_t n;
  int ok;
  if (!f || !cap) return 0;
  n = fread(buf, 1, cap, f);
  ok = n < cap && !ferror(f);
  if (fclose(f) || !ok) return 0;
  buf[n] = 0;
  return 1;
}

static int grant(sqlite3 *db, const char *token, const char *op, int cents, int expired) {
  sqlite3_stmt *s = NULL;
  Sha256 h;
  StoreHash digest;
  int ok;
  sha_init(&h);
  EXPECT(sha_update(&h, token, strlen(token)));
  sha_finish(&h, &digest);
  EXPECT(sqlite3_prepare_v2(db,
    "INSERT INTO receipt(receipt_hash, operation, currency, cents, valid_until) "
    "VALUES(?,?,'USD',?,?)", -1, &s, NULL) == SQLITE_OK);
  ok = sqlite3_bind_text(s, 1, digest.tag, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
       sqlite3_bind_text(s, 2, op, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
       sqlite3_bind_int(s, 3, cents) == SQLITE_OK &&
       sqlite3_bind_int64(s, 4, expired ? 1 : INT64_C(4102444800)) == SQLITE_OK &&
       sqlite3_step(s) == SQLITE_DONE;
  EXPECT(sqlite3_finalize(s) == SQLITE_OK && ok);
  return 1;
}

static int seed(sqlite3 *db) {
  char sql[4096];
  EXPECT(read_text("docs/receipts.sql", sql, sizeof sql));
  EXPECT(sqlite3_exec(db, "PRAGMA journal_mode=DELETE", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(sqlite3_exec(db, "INSERT INTO profile VALUES(1,'fixture')", NULL, NULL, NULL) == SQLITE_OK);
  /* Reject malformed digest spellings in the schema CHECK constraints. */
  EXPECT(sqlite3_exec(db,
    "INSERT INTO receipt(receipt_hash,operation,currency,cents,valid_until) VALUES("
    "'sha256:0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef','check_json','USD',1,4102444800)",
    NULL, NULL, NULL) != SQLITE_OK);
  EXPECT(sqlite3_exec(db,
    "INSERT INTO receipt(receipt_hash,operation,currency,cents,valid_until) VALUES("
    "'SHA256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef','check_json','USD',1,4102444800)",
    NULL, NULL, NULL) != SQLITE_OK);
  EXPECT(sqlite3_exec(db,
    "INSERT INTO receipt(receipt_hash,operation,currency,cents,valid_until) VALUES("
    "'sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde' || char(0),'check_json','USD',1,4102444800)",
    NULL, NULL, NULL) != SQLITE_OK);
  EXPECT(grant(db, KEY_B KEY_D, "check_json", 1, 0));
  EXPECT(sqlite3_exec(db,
    "UPDATE receipt SET request_hash='sha256:ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ'",
    NULL, NULL, NULL) != SQLITE_OK);
  EXPECT(sqlite3_exec(db, "UPDATE receipt SET currency='EUR'", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(grant(db, TOKEN_A, "check_json", 1, 0));
  EXPECT(grant(db, TOKEN_B, "check_json", 1, 0));
  EXPECT(grant(db, TOKEN_C, "check_json", 2, 0));
  EXPECT(grant(db, TOKEN_D, "check_json", 1, 1));
  EXPECT(grant(db, KEY_A KEY_B, "fmt", 1, 0));
  EXPECT(grant(db, KEY_C KEY_D, "check_json", 1, 0));
  EXPECT(grant(db, KEY_D KEY_A, "check_json", 1, 0));
  return 1;
}

static int start(Server *s, const char *port, const char *ledger, const char *limit, const char *mode) {
  int fd[2], n;
  char line[256], want[256];
  pid_t pid;
  EXPECT(pipe(fd) == 0);
  pid = fork();
  if (pid == 0) {
    if (close(fd[0]) || dup2(fd[1], STDOUT_FILENO) < 0 || close(fd[1])) _exit(125);
    if (ledger) execl(HTTP_BIN, HTTP_BIN, port, limit, ledger, (char *)NULL);
    else execl(HTTP_BIN, HTTP_BIN, port, limit, (char *)NULL);
    _exit(126);
  }
  if (pid < 0) { close(fd[0]); close(fd[1]); return 0; }
  s->pid = pid;
  EXPECT(close(fd[1]) == 0);
  s->stream = fdopen(fd[0], "r");
  if (!s->stream) { close(fd[0]); return 0; }
  EXPECT(fgets(line, sizeof line, s->stream));
  EXPECT(sscanf(line, "{\"port\":%5u", &s->port) == 1 && s->port && s->port <= 65535);
  n = snprintf(want, sizeof want, "{\"port\":%u,\"mode\":\"%s\"}\n", s->port, mode);
  EXPECT(n > 0 && (size_t)n < sizeof want && !strcmp(line, want));
  return 1;
}

static int stop(Server *s, const char *expected) {
  char line[2048];
  int status = 0;
  pid_t reaped;
  EXPECT(fgets(line, sizeof line, s->stream));
  if (strcmp(line, expected)) {
    fprintf(stderr, "usage mismatch: %s", line);
    return 0;
  }
  EXPECT(fgetc(s->stream) == EOF && !ferror(s->stream));
  do reaped = waitpid(s->pid, &status, 0); while (reaped < 0 && errno == EINTR);
  EXPECT(reaped == s->pid);
  s->pid = 0;
  EXPECT(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  status = fclose(s->stream);
  s->stream = NULL;
  EXPECT(status == 0);
  return 1;
}

static int send_all(int fd, const char *buf, size_t n) {
  while (n) {
    ssize_t done = send(fd, buf, n, 0);
    if (done < 0 && errno == EINTR) continue;
    if (done <= 0) return 0;
    buf += (size_t)done;
    n -= (size_t)done;
  }
  return 1;
}

static int exchange_host(Server *s, const char *line, const char *host, const char *fields,
                         const char *body, int status, const char *expected) {
  char hdr[2048], reply[32768], want[80];
  struct sockaddr_in addr;
  int n, fd, ok;
  size_t used = 0;
  char *content;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_port = htons((uint16_t)s->port);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (host) {
    n = snprintf(hdr, sizeof hdr,
      "%s HTTP/1.1\r\nHost: %s\r\n%sContent-Length: %zu\r\n\r\n",
      line, host, fields, strlen(body));
  } else {
    n = snprintf(hdr, sizeof hdr,
      "%s HTTP/1.1\r\n%sContent-Length: %zu\r\n\r\n",
      line, fields, strlen(body));
  }
  EXPECT(n > 0 && (size_t)n < sizeof hdr);
  fd = socket(AF_INET, SOCK_STREAM, 0);
  EXPECT(fd >= 0);
  ok = connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0 &&
       send_all(fd, hdr, (size_t)n) && send_all(fd, body, strlen(body));
  while (ok && used < sizeof reply - 1) {
    ssize_t got = recv(fd, reply + used, sizeof reply - 1 - used, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got < 0) perror("http receive");
    if (got <= 0) { ok = got == 0; break; }
    used += (size_t)got;
  }
  EXPECT(close(fd) == 0 && ok && used < sizeof reply - 1);
  reply[used] = 0;
  EXPECT(strlen(reply) == used);
  content = strstr(reply, "\r\n\r\n");
  EXPECT(content);
  content[2] = 0;
  content += 4;
  n = snprintf(want, sizeof want, "HTTP/1.1 %d ", status);
  EXPECT(n > 0 && (size_t)n < sizeof want);
  if (strncmp(reply, want, (size_t)n)) {
    fprintf(stderr, "expected %d, got %.40s\n", status, reply);
    return 0;
  }
  n = snprintf(want, sizeof want, "\r\nContent-Length: %zu\r\n", strlen(content));
  EXPECT(n > 0 && (size_t)n < sizeof want && strstr(reply, want));
  EXPECT(strstr(reply, "\r\nContent-Type: application/json\r\n"));
  EXPECT(strstr(reply, "\r\nCache-Control: no-store\r\n"));
  EXPECT(strstr(reply, "\r\nConnection: close\r\n"));
  if (status == 405) EXPECT(strstr(reply, "\r\nAllow: POST\r\n"));
  EXPECT(!strcmp(content, expected));
  return 1;
}

static int exchange(Server *s, const char *line, const char *fields, const char *body,
                    int status, const char *expected) {
  char host[32];
  int n = snprintf(host, sizeof host, "127.0.0.1:%u", s->port);
  EXPECT(n > 0 && (size_t)n < sizeof host);
  return exchange_host(s, line, host, fields, body, status, expected);
}

#define POST(s,h,b,n,e) exchange(s,"POST /v1/check",JSON h,b,n,e)
#define FAIL(code) "{\"error\":\"" code "\"}\n"
#define OFFER(error,mode) "{\"error\":\"" error "\",\"offer\":{\"operation\":\"check_json\"," \
  "\"method\":\"POST\",\"path\":\"/v1/check\",\"currency\":\"USD\",\"amount\":\"0.01\"," \
  "\"unit\":\"report\",\"includes_refusals\":true,\"scheme\":\"prepaid-receipt-v1\"," \
  "\"mode\":\"" mode "\"}}\n"

/* Compare response bytes to the file command, including the final LF. */
static int compare_report(Server *s, const char *fields, const char *path, int status) {
  char source[32768], report[32768];
  FILE *out, *err;
  char *args[] = {"langc", "check", "--json", (char *)path};
  char *json;
  int rc, ok;
  EXPECT(read_text(path, source, sizeof source));
  out = fmemopen(report, sizeof report, "w");
  err = tmpfile();
  if (!out || !err) {
    if (out) fclose(out);
    if (err) fclose(err);
    return 0;
  }
  rc = langc_run(4, args, out, err);
  ok = !ferror(out) && !ferror(err);
  if (fclose(out)) ok = 0;
  if (fclose(err)) ok = 0;
  EXPECT(ok && rc == (status == 200 ? 0 : 1));
  json = malloc(6 * strlen(source) + 32);
  EXPECT(json);
  out = fmemopen(json, 6 * strlen(source) + 32, "w");
  if (!out) { free(json); return 0; }
  ok = fputs("{\"source\":", out) >= 0 && json_quote(out, source) && fputc('}', out) != EOF;
  if (fclose(out)) ok = 0;
  ok = ok && exchange(s, "POST /v1/check", fields, json, status, report);
  free(json);
  EXPECT(ok);
  return 1;
}

/* A test must never produce a live count or expose a credential in telemetry. */
#define TOTALS(mode,requests,first,repeats,unkeyed,bad,offers,invalid,conflicts,yes,no,down,uses) \
  "{\"schema\":\"repair-usage-v1\",\"mode\":\"" mode "\",\"requests\":" #requests \
  ",\"first_keys\":" #first ",\"repeat_keys\":" #repeats ",\"unkeyed\":" #unkeyed \
  ",\"bad_requests\":" #bad ",\"unpaid\":" #offers ",\"invalid_receipts\":" #invalid \
  ",\"conflicts\":" #conflicts ",\"accepted\":" #yes ",\"refused\":" #no \
  ",\"unavailable\":" #down ",\"redemptions\":" #uses ",\"write_failures\":0," \
  "\"live_requests\":null,\"live_redemptions\":null,\"settlements\":null}\n"

static int preview(Server *s) {
  const size_t limit = 1048576;
  char *big;
  int ok;
  EXPECT(start(s, "0", NULL, "27", "preview"));
  EXPECT(POST(s, "", SMALL, 402, OFFER("payment_required", "preview")));
  EXPECT(POST(s, KEY(KEY_A) TICKET(TOKEN_A), SMALL, 402, OFFER("invalid_receipt", "preview")));
  EXPECT(exchange(s, "POST /v1/check?x", JSON, SMALL, 404, FAIL("not_found")));
  EXPECT(exchange(s, "GET /v1/check", JSON, "", 405, FAIL("method_not_allowed")));
  EXPECT(exchange(s, "POST /v1/check", "Content-Type: text/plain\r\n", SMALL,
                  415, FAIL("unsupported_media_type")));
  EXPECT(POST(s, "", "{\"source\":\"a\",\"sourc\\u0065\":\"b\"}", 400, FAIL("bad_request")));
  EXPECT(POST(s, "", "{\"path\":\"input.lang\"}", 400, FAIL("bad_request")));
  EXPECT(POST(s, KEY("bad"), SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, "Transfer-Encoding: chunked\r\n", SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, "Content-Length: 0\r\n", SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, "", "{\"source\":\"\xff\"}", 400, FAIL("bad_request")));
  EXPECT(POST(s, TICKET(TOKEN_A), SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, KEY(KEY_A) TICKET(TOKEN_A) TICKET(TOKEN_B), SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, "Host: wrong\r\n", SMALL, 400, FAIL("bad_request")));
  EXPECT(exchange_host(s, "POST /v1/check", "wrong", JSON, SMALL, 400, FAIL("bad_request")));
  EXPECT(exchange_host(s, "POST /v1/check", NULL, JSON, SMALL, 400, FAIL("bad_request")));
  EXPECT(exchange_host(s, "OPTIONS /v1/check", "wrong", "", "", 400, FAIL("bad_request")));
  EXPECT(exchange(s, "GET /v1/check", "Origin: null\r\n", "", 400, FAIL("bad_request")));
  EXPECT(exchange_host(s, "GET /v1/check", NULL, "", "", 400, FAIL("bad_request")));
  EXPECT(exchange(s, " /v1/check", "", "", 400, FAIL("bad_request")));
  EXPECT(exchange(s, "POST ", "", "", 400, FAIL("bad_request")));
  EXPECT(exchange(s, "GET /other", "NotAHeader\r\n", "", 400, FAIL("bad_request")));
  EXPECT(POST(s, "Origin: null\r\n", SMALL, 400, FAIL("bad_request")));
  EXPECT(POST(s, KEY(KEY_A) KEY(KEY_B), SMALL, 400, FAIL("bad_request")));
  big = malloc(limit + 32);
  EXPECT(big);
  memcpy(big, "{\"source\":\"", 11);
  memset(big + 11, 'x', limit + 1);
  memcpy(big + 12 + limit, "\"}", 3);
  ok = POST(s, "", big, 413, FAIL("too_large"));
  memcpy(big + 11 + limit, "\"}", 3);
  ok = ok && POST(s, "", big, 402, OFFER("payment_required", "preview"));
  free(big);
  EXPECT(ok);
  EXPECT(POST(s, "", "{\"source\":\"\",\"mode\":\"prepaid\"}", 400, FAIL("bad_request")));
  return stop(s, TOTALS("preview",27,1,0,2,24,2,1,0,0,0,0,0));
}

#define INVALID(s,v) POST(s, KEY(KEY_A) TICKET(v), SMALL, 402, OFFER("invalid_receipt","fixture"))
#define USED(s,k,v) POST(s, KEY(k) TICKET(v), SMALL, 409, FAIL("already_redeemed"))

static int paid(Server *s, sqlite3 *db, const char *ledger) {
  sqlite3_stmt *counts = NULL;
  char same_port[16];
  unsigned prior_port;
  int correct, n;
  EXPECT(start(s, "0", ledger, "18", "fixture"));
  EXPECT(POST(s, KEY(KEY_A), SMALL, 402, OFFER("payment_required", "fixture")));
  EXPECT(INVALID(s, "bad"));
  EXPECT(INVALID(s, TOKEN_C));
  EXPECT(INVALID(s, TOKEN_D));
  EXPECT(INVALID(s, KEY_A KEY_B));
  EXPECT(INVALID(s, KEY_B KEY_D));
  EXPECT(INVALID(s, KEY_A KEY_D));
  EXPECT(POST(s, KEY(KEY_A) TICKET(TOKEN_A), "{}", 400, FAIL("bad_request")));
  EXPECT(sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(POST(s, KEY(KEY_A) TICKET(TOKEN_A), SMALL, 503, FAIL("unavailable")));
  EXPECT(sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL) == SQLITE_OK);
  /* A reader allows BEGIN IMMEDIATE and UPDATE, then blocks COMMIT.
     Withhold the report and allow the same request to succeed later. */
  EXPECT(sqlite3_exec(db, "BEGIN", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(sqlite3_exec(db, "SELECT count(*) FROM receipt", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(POST(s, KEY(KEY_D) TICKET(KEY_D KEY_A), SMALL, 503, FAIL("unavailable")));
  EXPECT(sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL) == SQLITE_OK);
  EXPECT(compare_report(s, JSON KEY(KEY_A) TICKET(TOKEN_A), "examples/checked.lang", 200));
  EXPECT(USED(s, KEY_A, TOKEN_A));
  EXPECT(USED(s, KEY_D, TOKEN_A));
  EXPECT(USED(s, KEY_A, TOKEN_B));
  EXPECT(compare_report(s, JSON KEY(KEY_B) TICKET(TOKEN_B), "test/s15/partial.lang", 422));
  EXPECT(compare_report(s, JSON KEY(KEY_C) TICKET(KEY_C KEY_D), "test/s15/forms.lang", 200));
  EXPECT(POST(s, KEY(KEY_D) TICKET(KEY_D KEY_A), SMALL, 200, SMALL_REPORT));
  EXPECT(USED(s, KEY_D, KEY_D KEY_A));
  prior_port = s->port;
  n = snprintf(same_port, sizeof same_port, "%u", prior_port);
  EXPECT(n > 0 && (size_t)n < sizeof same_port);
  EXPECT(stop(s, TOTALS("fixture",18,4,13,0,1,1,6,4,3,1,2,4)));
  /* Restart immediately on the same port to exercise SO_REUSEADDR over TIME_WAIT. */
  EXPECT(start(s, same_port, ledger, "2", "fixture"));
  EXPECT(s->port == prior_port);
  EXPECT(USED(s, KEY_A, TOKEN_A));
  EXPECT(USED(s, KEY_B, TOKEN_B));
  EXPECT(stop(s, TOTALS("fixture",2,2,0,0,0,0,0,2,0,0,0,0)));
  EXPECT(sqlite3_prepare_v2(db, "SELECT count(*),count(DISTINCT request_hash) "
    "FROM receipt WHERE request_hash IS NOT NULL AND length(request_hash)=71 "
    "AND request_hash GLOB 'sha256:*'", -1, &counts, NULL) == SQLITE_OK);
  correct = sqlite3_step(counts) == SQLITE_ROW && sqlite3_column_int(counts, 0) == 4 &&
            sqlite3_column_int(counts, 1) == 4;
  EXPECT(sqlite3_finalize(counts) == SQLITE_OK && correct);
  return 1;
}

static int expect_startup_fail(const char *port, const char *ledger) {
  int fd[2], status = 0, byte = EOF, ok = 1;
  pid_t pid, reaped;
  FILE *stream = NULL;
  EXPECT(pipe(fd) == 0);
  pid = fork();
  if (pid == 0) {
    if (close(fd[0]) || dup2(fd[1], STDOUT_FILENO) < 0 || close(fd[1])) _exit(125);
    if (ledger) execl(HTTP_BIN, HTTP_BIN, port, "1", ledger, (char *)NULL);
    else execl(HTTP_BIN, HTTP_BIN, port, "1", (char *)NULL);
    _exit(126);
  }
  if (pid < 0) { close(fd[0]); close(fd[1]); return 0; }
  if (close(fd[1]) != 0) ok = 0;
  stream = fdopen(fd[0], "r");
  if (!stream) {
    close(fd[0]);
    ok = 0;
  } else {
    byte = fgetc(stream);
    if (byte != EOF || ferror(stream)) ok = 0;
    if (fclose(stream) != 0) ok = 0;
  }
  if (!ok) kill(pid, SIGTERM);
  do reaped = waitpid(pid, &status, 0); while (reaped < 0 && errno == EINTR);
  EXPECT(ok && reaped == pid && WIFEXITED(status) && WEXITSTATUS(status) == 2);
  return 1;
}

static int startup_refusals(void) {
  struct sockaddr_in addr;
  socklen_t len = sizeof addr;
  char port_text[16], incomplete[] = "build/incomplete-XXXXXX";
  int sock, fd, n, ok = 1;
  sqlite3 *db = NULL;
  Arena arena;
  /* Deterministic arena limit exhaustion must not set host_oom. */
  arena_init(&arena, 1);
  EXPECT(arena_alloc(&arena, 64) == NULL && !arena.host_oom);
  arena_release(&arena);
  /* Occupied port must fail with exit 2 and empty stdout (no usage line). */
  sock = socket(AF_INET, SOCK_STREAM, 0);
  EXPECT(sock >= 0);
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_port = 0;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ok = bind(sock, (struct sockaddr *)&addr, sizeof addr) == 0 &&
       listen(sock, 1) == 0 &&
       getsockname(sock, (struct sockaddr *)&addr, &len) == 0;
  if (ok) {
    n = snprintf(port_text, sizeof port_text, "%u", (unsigned)ntohs(addr.sin_port));
    ok = n > 0 && (size_t)n < sizeof port_text && expect_startup_fail(port_text, NULL);
  }
  if (close(sock)) ok = 0;
  EXPECT(ok);
  /* Ledger missing the receipt table must be refused before serving. */
  fd = mkstemp(incomplete);
  ok = fd >= 0 && !close(fd) &&
       sqlite3_open_v2(incomplete, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK &&
       sqlite3_exec(db,
         "CREATE TABLE profile (singleton INTEGER PRIMARY KEY CHECK (singleton = 1),"
         "mode TEXT NOT NULL CHECK (mode IN ('fixture','prepaid'))) STRICT;"
         "INSERT INTO profile VALUES(1,'fixture');",
         NULL, NULL, NULL) == SQLITE_OK;
  if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
  ok = ok && expect_startup_fail("0", incomplete);
  if (fd >= 0 && unlink(incomplete)) ok = 0;
  EXPECT(ok);
  return 1;
}

int main(void) {
  char ledger[] = "build/fixture-XXXXXX";
  Server server = {0};
  sqlite3 *db = NULL;
  int ok, fd;
  if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return 2;
  if (!startup_refusals() || !preview(&server)) ok = 0;
  else {
    fd = mkstemp(ledger);
    ok = fd >= 0 && !close(fd) &&
         sqlite3_open_v2(ledger, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK &&
         seed(db) && paid(&server, db, ledger);
    if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
    if (fd >= 0 && unlink(ledger)) ok = 0;
  }
  if (!ok) {
    if (server.pid > 0) {
      kill(server.pid, SIGTERM);
      while (waitpid(server.pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    if (server.stream) fclose(server.stream);
    return 1;
  }
  return puts("http: 47 loopback requests, 4 fixture redemptions, no live settlement") < 0;
}
