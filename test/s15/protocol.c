/* Drive the real stdio dispatch and decode every reply with SQLite. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sqlite3.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "driver.h"
#include "mcp.h"

#ifndef LANGC_BIN
#define LANGC_BIN "build/langc"
#endif

#define START "{\"jsonrpc\":\"2.0\","
#define REQ(n, m) START "\"id\":" #n ",\"method\":\"" m "\""
#define INIT REQ(1, "initialize") ",\"params\":{\"capabilities\":{}," \
  "\"protocolVersion\":\"2025-11-25\",\"clientInfo\":{\"name\":\"test\",\"version\":\"1\"}}}\n"
#define CALL(n, name) REQ(n, "tools/call") ",\"params\":{\"name\":\"" name "\",\"arguments\":"
#define END "}}\n"

typedef struct {
  const char *line;
  const char *test;
  const char *raw;
} Exchange;

static const Exchange cases[] = {
  /* Phase NEW: notifications/initialized is ignored, ping works, tools fail. */
  {START "\"method\":\"notifications/initialized\"}\n", NULL, NULL},
  {REQ(0, "tools/list") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=0 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(100, "tools/list") ",\"params\":[]}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=100 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(101, "tools/call") ",\"params\":{\"name\":\"check\",\"arguments\":{\"source\":\"\"}}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=101 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(102, "ping") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=102 AND json_type(?1,'$.result')='object'", NULL},
  {REQ(0, "initialize") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=0 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {INIT, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=1 "
    "AND json_extract(?1,'$.result.protocolVersion')='2025-11-25' "
    "AND json_type(?1,'$.result.capabilities.tools')='object' "
    "AND json_extract(?1,'$.result.serverInfo.name')='repair-lang'", NULL},
  /* Phase NEGOTIATED: ping works, repeated initialize and tools fail. */
  {REQ(103, "ping") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=103 AND json_type(?1,'$.result')='object'", NULL},
  {REQ(104, "initialize") ",\"params\":[]}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=104 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(2, "tools/list") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=2 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(105, "tools/call") ",\"params\":{\"name\":\"check\",\"arguments\":{\"source\":\"\"}}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=105 AND json_extract(?1,'$.error.code')=-32600", NULL},
  /* Transition to READY. */
  {START "\"method\":\"notifications/initialized\"}\n", NULL, NULL},
  {START "\"method\":\"notifications/ignored\"}\n", NULL, NULL},
  {START "\"method\":\"ping\"}\n", NULL, NULL},
  /* tools/list with omitted params and empty object params. */
  {REQ(106, "tools/list") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=106 AND json_array_length(?1,'$.result.tools')=3", NULL},
  {REQ(3, "tools/list") ",\"params\":{}}\r\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=3 AND json_array_length(?1,'$.result.tools')=3 "
    "AND (SELECT group_concat(json_extract(value,'$.name')) FROM json_each(?1,'$.result.tools') "
    "WHERE json_extract(value,'$.inputSchema.properties.source.type')='string' "
    "AND json_extract(value,'$.inputSchema.required[0]')='source' "
    "AND json_type(value,'$.inputSchema.additionalProperties')='false')='check,check_json,fmt'", NULL},
  {INIT,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=1 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(107, "initialize") ",\"params\":[]}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=107 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(4, "run") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=4 AND json_extract(?1,'$.error.code')=-32601", NULL},
  {REQ(108, "run") ",\"params\":[]}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=108 AND json_extract(?1,'$.error.code')=-32601", NULL},
  {CALL(5, "run") "{\"source\":\"\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=5 AND json_extract(?1,'$.error.code')=-32602 "
    "AND json_extract(?1,'$.error.message')='Unknown tool'", NULL},
  {REQ(109, "tools/call") ",\"params\":{\"name\":\"run\",\"arguments\":{}}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=109 AND json_extract(?1,'$.error.code')=-32602 "
    "AND json_extract(?1,'$.error.message')='Unknown tool'", NULL},
  {REQ(110, "tools/call") ",\"params\":{\"name\":\"run\"}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=110 AND json_extract(?1,'$.error.code')=-32602 "
    "AND json_extract(?1,'$.error.message')='Unknown tool'", NULL},
  {REQ(111, "tools/call") ",\"params\":{\"name\":123,\"arguments\":{\"source\":\"\"}}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=111 AND json_extract(?1,'$.error.code')=-32602 "
    "AND json_extract(?1,'$.error.message')='Invalid params'", NULL},
  {REQ(112, "tools/call") ",\"params\":{\"name\":\"check\",\"arguments\":[]}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=112 AND json_extract(?1,'$.error.code')=-32602 "
    "AND json_extract(?1,'$.error.message')='Invalid params'", NULL},
  {CALL(6, "check") "{\"path\":\"guest\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=6 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {CALL(7, "fmt") "{\"source\":null}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=7 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {CALL(8, "check") "{\"source\":\"\",\"x\":true}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=8 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {CALL(9, "check") "{\"source\":\"\\u0000\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=9 AND json_type(?1,'$.result.isError')='true' "
    "AND json_extract(?1,'$.result.content[0].text') LIKE 'langc: LEX_CHAR: -: input:1:1:%'", NULL},
  {CALL(9, "fmt") "{\"source\":\"-- empty\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=9 "
    "AND json_type(?1,'$.result.isError')='false' AND json_extract(?1,'$.result.content[0].text')=''", NULL},
  {CALL(113, "check") "{\"source\":\"-- \\u0000\\n\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=113 "
    "AND json_type(?1,'$.result.isError')='false' AND json_extract(?1,'$.result.content[0].text')=char(111,107,10)", NULL},
  {CALL(9, "check_json") "{\"source\":\"def bad : Nat := 12x\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=9 AND json_type(?1,'$.result.isError')='true' "
    "AND json_extract(json_extract(?1,'$.result.content[0].text'),'$.diagnostics[0].code')='LEX_CHAR' "
    "AND json_extract(json_extract(?1,'$.result.content[0].text'),'$.diagnostics[0].col')=20 "
    "AND json_extract(json_extract(?1,'$.result.content[0].text'),'$.diagnostics[0].message') LIKE 'input:1:20:%'", NULL},
  {CALL(10, "check") "{\"sour\\u0063e\":\"def x : Nat := 3\\n\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=10 "
    "AND json_extract(?1,'$.result.content[0].text')=char(111,107,10)", NULL},
  {CALL(114, "check") "{\"source\\u0000x\":\"\"}" END,
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=114 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {CALL(11, "check") "{\"source\":\"\",\"so\\u0075rce\":\"\"}" END,
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {REQ(12, "ping") ",\"id\":12}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {REQ(13, "ping") ",\"params\":true}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=13 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {REQ(14, "tools/list") ",\"params\":{\"cursor\":\"other\"}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=14 AND json_extract(?1,'$.error.code')=-32602", NULL},
  {REQ(null, "ping") "}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(1.2, "ping") "}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(1e2, "ping") "}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {REQ(1.0, "ping") "}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"[]\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"1.0\",\"method\":\"ping\",\"id\":1}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=1 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":123}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=7 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":\"req-7\"}\n",
    "json_extract(?1,'$.id')='req-7' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\",\"result\":{}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=7 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\",\"error\":{}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=7 AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":7,\"result\":{}}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"{\"jsonrpc\":\"2.0\",\"id\":7,\"error\":{}}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32600", NULL},
  {"\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\\ud800\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\\udc00\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\\ud800\\u0041\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\001\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\300\200\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\340\200\200\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\355\240\200\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\364\220\200\200\",\"method\":\"ping\"}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {REQ(01, "ping") "}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {REQ(1, "ping") "}{}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {"[1,]\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {"{\"a\":1,}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {"{broken\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  /* Exact depth 32 accept vs depth 33 reject. */
  {REQ(115, "ping") ",\"params\":{\"a\":[[[[[[[[[[[[[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]]]]]]]]]]]]]}}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=115 AND json_type(?1,'$.result')='object'", NULL},
  {REQ(116, "ping") ",\"params\":{\"a\":[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]}}\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]\n",
    "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL},
  {START "\"id\":\"\\u00e9\\ud83c\\udf31\\\"\",\"method\":\"ping\"}\n",
    "json_extract(?1,'$.id')=char(233,127793,34) AND json_type(?1,'$.result')='object'", NULL},
  {START "\"id\":\"\303\251\342\202\254\360\237\214\261\",\"method\":\"ping\"}\n",
    "json_extract(?1,'$.id')=char(233,8364,127793) AND json_type(?1,'$.result')='object'", NULL},
  {START "\"id\":\"a\\u0000b\",\"method\":\"ping\",\"params\":{\"a\\u0000b\":1,\"a\\u0000c\":2}}\n",
    "json_type(?1,'$.result')='object'", "\"id\":\"a\\u0000b\""},
  {REQ(-19, "ping") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=-19 AND json_type(?1,'$.result')='object'", NULL},
  {REQ(9007199254740993, "ping") "}\n",
    "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=9007199254740993 AND json_type(?1,'$.result')='object'",
    "\"id\":9007199254740993"},
  {REQ(123456789012345678901234567890, "ping") "}\n",
    "json_type(?1,'$.result')='object'", "\"id\":123456789012345678901234567890"}
};

static int response_raw(sqlite3 *db, FILE *out, const char *test, const char *want, const char *raw) {
  char buf[16384], sql[2048];
  sqlite3_stmt *s = NULL;
  int n, ok;
  if (!test) return 1;
  n = snprintf(sql, sizeof sql, "SELECT json_valid(?1) AND json_extract(?1,'$.jsonrpc')='2.0' AND (%s)", test);
  ok = n > 0 && (size_t)n < sizeof sql && fgets(buf, sizeof buf, out) &&
    strchr(buf, '\n') && (!raw || strstr(buf, raw) != NULL) &&
    sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK &&
    sqlite3_bind_text(s, 1, buf, -1, SQLITE_STATIC) == SQLITE_OK &&
    (!want || sqlite3_bind_text(s, 2, want, -1, SQLITE_STATIC) == SQLITE_OK) &&
    sqlite3_step(s) == SQLITE_ROW && sqlite3_column_int(s, 0) == 1 &&
    sqlite3_step(s) == SQLITE_DONE;
  if (sqlite3_finalize(s) != SQLITE_OK) ok = 0;
  if (!ok) fprintf(stderr, "MCP expected %s\n", test);
  return ok;
}

static int response(sqlite3 *db, FILE *out, const char *test, const char *want) {
  return response_raw(db, out, test, want, NULL);
}

static int compare(sqlite3 *db, FILE *stream, int send, char *path, int op, int refused) {
  char buf[4096];
  FILE *input;
  size_t n;
  int ok;
  if (send) {
    static const char *const names[] = {"check", "check_json", "fmt"};
    sqlite3_stmt *s = NULL;
    input = fopen(path, "rb");
    if (!input) return 0;
    n = fread(buf, 1, sizeof buf, input);
    ok = n < sizeof buf && feof(input) && !ferror(input);
    if (fclose(input) || !ok) return 0;
    ok = sqlite3_prepare_v2(db, "SELECT json_quote(?1)", -1, &s, NULL) == SQLITE_OK &&
      sqlite3_bind_text(s, 1, buf, (int)n, SQLITE_STATIC) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW &&
      sqlite3_column_text(s, 0) && fprintf(stream, REQ(42, "tools/call")
        ",\"params\":{\"name\":\"%s\",\"arguments\":{\"source\":%s}}}\n",
        names[op], (const char *)sqlite3_column_text(s, 0)) > 0;
    if (sqlite3_finalize(s) != SQLITE_OK) ok = 0;
  } else {
    char *args[] = {"langc", op == 2 ? "fmt" : "check", op == 1 ? "--json" : path, path, NULL};
    FILE *out = tmpfile(), *err = tmpfile();
    ok = out && err && langc_run(op == 1 ? 4 : 3, args, out, err) == refused;
    input = refused && op != 1 ? err : out;
    if (ok) ok = !fflush(input) && !fseek(input, 0, SEEK_SET);
    n = ok ? fread(buf, 1, sizeof buf, input) : 0;
    if (ok) ok = n && n < sizeof buf && feof(input) && !ferror(input);
    if (out && fclose(out)) ok = 0;
    if (err && fclose(err)) ok = 0;
    if (!ok) return 0;
    buf[n] = 0;
    ok = response(db, stream, refused ?
      "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=42 AND json_type(?1,'$.result.isError')='true' "
      "AND json_extract(?1,'$.result.content[0].text')=?2" :
      "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=42 AND json_type(?1,'$.result.isError')='false' "
      "AND json_extract(?1,'$.result.content[0].text')=?2", buf);
  }
  return ok;
}

static int send_nodes(FILE *stream, int id, unsigned zeros) {
  unsigned i;
  if (fprintf(stream, START "\"id\":%d,\"method\":\"ping\",\"params\":{\"a\":[", id) < 0) return 0;
  for (i = 0; i < zeros; i++)
    if (fputs(i ? ",0" : "0", stream) < 0) return 0;
  return fputs("]}}\n", stream) >= 0;
}

static int exchanges(sqlite3 *db, FILE *stream, int send) {
  size_t i;
  int op;
  for (i = 0; i < sizeof cases / sizeof *cases; i++) {
    if (send ? fputs(cases[i].line, stream) < 0 : !response_raw(db, stream, cases[i].test, NULL, cases[i].raw)) {
      fprintf(stderr, "MCP exchange %zu\n", i);
      return 0;
    }
  }
  for (op = 0; op < 3; op++) {
    if (!compare(db, stream, send, "test/s15/forms.lang", op, 0) ||
        !compare(db, stream, send, "test/s15/partial.lang", op, 1)) return 0;
  }
  if (send) {
    char block[4096], key[257];
    memset(block, ' ', sizeof block);
    /* Exact 2048 nodes (6 wrapper + 2042 zeros) accept vs 2049 reject. */
    if (!send_nodes(stream, 200, 2042) || !send_nodes(stream, 201, 2043)) return 0;
    /* Exact 1 MiB source accept (check) vs 1 MiB + 1 byte IO_SIZE refusal. */
    if (fputs(CALL(202, "check") "{\"source\":\"", stream) < 0) return 0;
    for (i = 0; i < 256; i++)
      if (fwrite(block, 1, sizeof block, stream) != sizeof block) return 0;
    if (fputs("\"}" END, stream) < 0) return 0;
    if (fputs(CALL(98, "check_json") "{\"source\":\"", stream) < 0) return 0;
    for (i = 0; i < 256; i++)
      if (fwrite(block, 1, sizeof block, stream) != sizeof block) return 0;
    if (fputs(" \"}" END, stream) < 0) return 0;
    /* Post-check MCP fmt refusals: 256-byte name (REFUSE_NAME) and 513 bindings (FMT_LIMIT). */
    memset(key, 'k', 256);
    key[256] = 0;
    if (fprintf(stream, CALL(203, "fmt") "{\"source\":\"def %s : Type 0 := Nat\\n\"}" END, key) < 0) return 0;
    if (fputs(CALL(204, "fmt") "{\"source\":\"", stream) < 0) return 0;
    for (i = 0; i < 513; i++)
      if (fprintf(stream, "def b%zu : Type 0 := Nat\\n", i) < 0) return 0;
    if (fputs("\"}" END, stream) < 0) return 0;
    /* Exact 8 MiB frame accept, exact 8 MiB + 1 valid JSON reject,
       multi-block oversized valid JSON drain, then recovery and unterminated EOF. */
    {
      static const char ok_head[] = REQ(205, "ping") "}";
      static const char over1_head[] = REQ(206, "ping") "}";
      static const char over2_head[] = REQ(207, "ping") "}";
      size_t pad;
      pad = 8u * 1048576u - (sizeof ok_head - 1);
      if (fputs(ok_head, stream) < 0) return 0;
      while (pad > 0) {
        size_t chunk = pad > sizeof block ? sizeof block : pad;
        if (fwrite(block, 1, chunk, stream) != chunk) return 0;
        pad -= chunk;
      }
      if (fputc('\n', stream) == EOF) return 0;

      pad = 8u * 1048576u + 1u - (sizeof over1_head - 1);
      if (fputs(over1_head, stream) < 0) return 0;
      while (pad > 0) {
        size_t chunk = pad > sizeof block ? sizeof block : pad;
        if (fwrite(block, 1, chunk, stream) != chunk) return 0;
        pad -= chunk;
      }
      if (fputc('\n', stream) == EOF) return 0;

      pad = 8u * 1048576u + 4096u - (sizeof over2_head - 1);
      if (fputs(over2_head, stream) < 0) return 0;
      while (pad > 0) {
        size_t chunk = pad > sizeof block ? sizeof block : pad;
        if (fwrite(block, 1, chunk, stream) != chunk) return 0;
        pad -= chunk;
      }
      if (fputc('\n', stream) == EOF) return 0;
    }
    return fputs(REQ(99, "ping") "}\n{", stream) >= 0;
  }
  return response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=200 "
           "AND json_type(?1,'$.result')='object'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=202 "
           "AND json_type(?1,'$.result.isError')='false' "
           "AND json_extract(?1,'$.result.content[0].text')=char(111,107,10)", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=98 "
           "AND json_type(?1,'$.result.isError')='true' AND "
           "json_extract(json_extract(?1,'$.result.content[0].text'),'$.diagnostics[0].code')='IO_SIZE'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=203 "
           "AND json_type(?1,'$.result.isError')='true' "
           "AND json_extract(?1,'$.result.content[0].text') LIKE '%REFUSE_NAME%'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=204 "
           "AND json_type(?1,'$.result.isError')='true' "
           "AND json_extract(?1,'$.result.content[0].text') LIKE '%FMT_LIMIT%'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=205 "
           "AND json_type(?1,'$.result')='object'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=99 "
           "AND json_type(?1,'$.result')='object'", NULL) &&
         response(db, stream, "json_type(?1,'$.id')='null' AND json_extract(?1,'$.error.code')=-32700", NULL) &&
         fgetc(stream) == EOF && !ferror(stream);
}

static int subprocess_check(sqlite3 *db) {
  int to_child[2], from_child[2];
  FILE *e = NULL, *w = NULL, *r = NULL;
  pid_t pid, waited;
  struct sigaction ignore_pipe, old_pipe;
  int pipe_saved = 0, st = 0, ok = 0;
  if (pipe(to_child) < 0) return 0;
  if (pipe(from_child) < 0) { close(to_child[0]); close(to_child[1]); return 0; }
  e = tmpfile();
  if (!e) {
    close(to_child[0]); close(to_child[1]);
    close(from_child[0]); close(from_child[1]);
    return 0;
  }
  pid = fork();
  if (pid < 0) {
    close(to_child[0]); close(to_child[1]);
    close(from_child[0]); close(from_child[1]);
    fclose(e);
    return 0;
  }
  if (pid == 0) {
    char *argv[] = {LANGC_BIN, "mcp", NULL};
    int fds[5], i;
    fds[0] = to_child[0];
    fds[1] = to_child[1];
    fds[2] = from_child[0];
    fds[3] = from_child[1];
    fds[4] = fileno(e);
    if (dup2(to_child[0], STDIN_FILENO) < 0 ||
        dup2(from_child[1], STDOUT_FILENO) < 0 ||
        dup2(fds[4], STDERR_FILENO) < 0) _exit(126);
    for (i = 0; i < 5; i++)
      if (fds[i] > STDERR_FILENO) close(fds[i]);
    execv(LANGC_BIN, argv);
    _exit(127);
  }
  close(to_child[0]);
  close(from_child[1]);
  memset(&ignore_pipe, 0, sizeof ignore_pipe);
  ignore_pipe.sa_handler = SIG_IGN;
  sigemptyset(&ignore_pipe.sa_mask);
  pipe_saved = sigaction(SIGPIPE, &ignore_pipe, &old_pipe) == 0;
  w = fdopen(to_child[1], "w");
  r = fdopen(from_child[0], "r");
  if (pipe_saved && w && r) {
    /* Interactive turn-by-turn over real pipes proves stdout flushing. */
    ok = fputs(INIT, w) >= 0 && !fflush(w) &&
         response(db, r, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=1 "
           "AND json_extract(?1,'$.result.protocolVersion')='2025-11-25'", NULL) &&
         fputs(START "\"method\":\"notifications/initialized\"}\n"
               REQ(2, "tools/list") "}\n", w) >= 0 && !fflush(w) &&
         response(db, r, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=2 "
           "AND json_array_length(?1,'$.result.tools')=3", NULL) &&
         fputs(CALL(3, "fmt") "{\"source\":\"def word : Nat := 007\\n\"}" END, w) >= 0 && !fflush(w) &&
         response(db, r, "json_type(?1,'$.id')='integer' AND json_extract(?1,'$.id')=3 "
           "AND json_type(?1,'$.result.isError')='false' "
           "AND json_extract(?1,'$.result.content[0].text')='def word : Nat := 7'||char(10)", NULL);
  }
  if (w) { if (fclose(w)) ok = 0; } else close(to_child[1]);
  if (pipe_saved && sigaction(SIGPIPE, &old_pipe, NULL) < 0) ok = 0;
  if (r) { if (fgetc(r) != EOF || ferror(r)) ok = 0; if (fclose(r)) ok = 0; } else close(from_child[0]);
  do {
    waited = waitpid(pid, &st, 0);
  } while (waited < 0 && errno == EINTR);
  if (waited != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) ok = 0;
  if (fflush(e) || fseek(e, 0, SEEK_END) || ftell(e) != 0) ok = 0;
  if (fclose(e)) ok = 0;
  if (!ok) fprintf(stderr, "MCP subprocess check failed\n");
  return ok;
}

static int transport_error_check(void) {
  FILE *in = tmpfile(), *ro = fopen("examples/checked.lang", "rb");
  int ok = in && ro && fputs(REQ(1, "ping") "}\n", in) >= 0 &&
           !fflush(in) && !fseek(in, 0, SEEK_SET) && mcp_serve(in, ro) == 2;
  if (in && fclose(in)) ok = 0;
  if (ro && fclose(ro)) ok = 0;
  if (!ok) fprintf(stderr, "MCP transport error check failed\n");
  return ok;
}

int protocol_checks(sqlite3 *db) {
  char *args[] = {"langc", "mcp", NULL};
  FILE *in = tmpfile(), *out = tmpfile(), *err = tmpfile();
  int saved = dup(STDIN_FILENO), redirected = 0;
  int ok = saved >= 0 && in && out && err && exchanges(db, in, 1) && !fflush(in) && !fseek(in, 0, SEEK_SET);
  if (ok) {
    redirected = dup2(fileno(in), STDIN_FILENO) >= 0;
    if (redirected) clearerr(stdin);
    ok = redirected && !langc_run(2, args, out, err) &&
      !fflush(err) && ftell(err) == 0 && !fflush(out) && !fseek(out, 0, SEEK_SET) && exchanges(db, out, 0);
  }
  if (saved >= 0) {
    if (redirected) {
      if (dup2(saved, STDIN_FILENO) < 0) ok = 0;
      clearerr(stdin);
    }
    if (close(saved) < 0) ok = 0;
  }
  if (in && fclose(in)) ok = 0;
  if (out && fclose(out)) ok = 0;
  if (err && fclose(err)) ok = 0;
  if (ok) ok = transport_error_check() && subprocess_check(db);
  if (!ok) fprintf(stderr, "MCP stdio checks failed\n");
  return ok && puts("MCP: framing, lifecycle, tools, errors, recovery and compiler parity") >= 0;
}
