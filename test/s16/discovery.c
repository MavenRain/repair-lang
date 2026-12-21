/* Check the public records and compare the registry metadata to stdio. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "driver.h"
#include "mcp.h"

#define EXPECT(x) do { if (!(x)) { fprintf(stderr, "discovery test line %d: %s\n", \
  __LINE__, #x); return 0; } } while (0)
#define REPO "https://github.com/MavenRain/repair-lang"
#define SPONSORS "https://github.com/sponsors/MavenRain"
#define META "$._meta.\"io.modelcontextprotocol.registry/publisher-provided\"."
#define OP "$.paths.\"/v1/check\".post."
#define CAP 65536

static int load(const char *path, char *data) {
  FILE *in = fopen(path, "rb");
  size_t i, n;
  int ok;
  EXPECT(in);
  n = fread(data, 1, CAP, in);
  ok = n && n < CAP && data[n - 1] == '\n' && !ferror(in);
  EXPECT(fclose(in) == 0 && ok);
  data[n] = 0;
  for (i = 0; i < n; i++)
    EXPECT(data[i] == '\n' || (data[i] >= 32 && data[i] <= 126));
  EXPECT(!strstr(data, "file:") && !strstr(data, ".kanon-") && !strstr(data, "~/"));
  return 1;
}

static int confirm(sqlite3 *db, const char *check, const char *data,
                   const char *first, const char *second) {
  sqlite3_stmt *s = NULL;
  int ok;
  EXPECT(sqlite3_prepare_v2(db, check, -1, &s, NULL) == SQLITE_OK);
  ok = sqlite3_bind_text(s, 1, data, -1, SQLITE_TRANSIENT) == SQLITE_OK &&
       (!first || sqlite3_bind_text(s, 2, first, -1, SQLITE_TRANSIENT) == SQLITE_OK) &&
       (!second || sqlite3_bind_text(s, 3, second, -1, SQLITE_TRANSIENT) == SQLITE_OK) &&
       sqlite3_step(s) == SQLITE_ROW && sqlite3_column_int(s, 0) == 1 &&
       sqlite3_step(s) == SQLITE_DONE;
  EXPECT(sqlite3_finalize(s) == SQLITE_OK && ok);
  return 1;
}

static int document(sqlite3 *db, const char *path, char *data) {
  return load(path, data) && confirm(db,
    "SELECT json_valid(?1) AND NOT EXISTS (SELECT 1 FROM json_tree(?1) "
    "GROUP BY parent,key HAVING count(*)>1)", data, NULL, NULL);
}

static int registry(sqlite3 *db, char *data) {
  char calls[] =
    "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{"
    "\"protocolVersion\":\"2025-11-25\",\"capabilities\":{},"
    "\"clientInfo\":{\"name\":\"discovery\",\"version\":\"1\"}}}\n"
    "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}\n";
  char replies[8192], *tools;
  FILE *in, *out;
  int ok;
  EXPECT(document(db, "server.json", data));
  in = fmemopen(calls, sizeof calls - 1, "r");
  out = fmemopen(replies, sizeof replies, "w");
  if (!in || !out) {
    if (in) fclose(in);
    if (out) fclose(out);
    return 0;
  }
  ok = !mcp_serve(in, out) && !ferror(in) && !ferror(out);
  if (fclose(in)) ok = 0;
  if (fclose(out)) ok = 0;
  EXPECT(ok);
  tools = strchr(replies, '\n');
  EXPECT(tools);
  *tools++ = 0;
  EXPECT(confirm(db,
    "SELECT json_extract(?1,'$.name')='io.github.MavenRain/repair-lang' "
    "AND json_extract(?1,'$.repository.url')='" REPO "' "
    "AND json_extract(?1,'$.websiteUrl')='" REPO "/blob/main/docs/MCP.md#connect' "
    "AND json_type(?1,'$.packages') IS NULL AND json_type(?1,'$.remotes') IS NULL "
    "AND json_extract(?1,'$.version')=json_extract(?2,'$.result.serverInfo.version') "
    "AND json_extract(?1,'" META "protocolVersion')=json_extract(?2,'$.result.protocolVersion') "
    "AND json_extract(?1,'" META "command')='build/langc' "
    "AND json_extract(?1,'" META "args')='[\"mcp\"]' "
    "AND json_extract(?1,'" META "transport')='stdio' "
    "AND json_extract(?1,'" META "sourceLimitBytes')=1048576 "
    "AND json_type(?1,'" META "releaseTag')='null' "
    "AND json_type(?1,'" META "registered')='false' "
    "AND json_extract(?1,'" META "tools')=(SELECT json_group_array(json_extract(value,'$.name')) "
    "FROM json_each(?3,'$.result.tools')) AND json_array_length(?3,'$.result.tools')=3 "
    "AND (SELECT count(*) FROM json_each(?3,'$.result.tools') WHERE "
    "json_extract(value,'$.inputSchema.required')='[\"source\"]' "
    "AND json_extract(value,'$.inputSchema.properties.source.type')='string' "
    "AND json_type(value,'$.inputSchema.additionalProperties')='false')=3",
    data, replies, tools));
  return 1;
}

#define ERR_CODE(code, name) \
  "AND json_extract(?1,'" OP "responses.\"" code "\".content.\"application/json\".schema.allOf[0].\"$ref\"')='#/components/schemas/Error' " \
  "AND json_extract(?1,'" OP "responses.\"" code "\".content.\"application/json\".schema.allOf[1].properties.error.const')='" name "' "

static int description(sqlite3 *db, char *data) {
  EXPECT(document(db, "openapi.json", data));
  EXPECT(confirm(db,
    "SELECT json_extract(?1,'$.openapi')='3.2.1' "
    "AND json_extract(?1,'$.servers[0].url')='http://127.0.0.1:{port}' "
    "AND json_array_length(?1,'$.servers')=1 "
    "AND (SELECT count(*) FROM json_each(?1,'$.paths'))=1 "
    "AND (SELECT count(*) FROM json_each(?1,'$.paths.\"/v1/check\"'))=1 "
    "AND json_extract(?1,'" OP "operationId')='check_json' "
    "AND json_extract(?1,'" OP "security')='[{\"Receipt\":[]},{}]' "
    "AND json_array_length(?1,'" OP "parameters')=1 "
    "AND json_extract(?1,'" OP "parameters[0].name')='Idempotency-Key' "
    "AND json_extract(?1,'" OP "parameters[0].in')='header' "
    "AND json_extract(?1,'" OP "parameters[0].schema.type')='string' "
    "AND json_extract(?1,'" OP "parameters[0].schema.pattern')='^[0-9a-f]{32}$' "
    "AND json_extract(?1,'$.components.securitySchemes.Receipt.type')='apiKey' "
    "AND json_extract(?1,'$.components.securitySchemes.Receipt.in')='header' "
    "AND json_extract(?1,'$.components.securitySchemes.Receipt.name')='Repair-Receipt' "
    "AND json_type(?1,'" OP "requestBody.required')='true' "
    "AND json_extract(?1,'" OP "requestBody.content.\"application/json\".schema.required')='[\"source\"]' "
    "AND json_type(?1,'" OP "requestBody.content.\"application/json\".schema.additionalProperties')='false' "
    "AND json_extract(?1,'" OP "requestBody.content.\"application/json\".schema.properties.source.type')='string' "
    "AND json_extract(?1,'" OP "requestBody.content.\"application/json\".schema.properties.source.\"x-maxBytes\"')=1048576 "
    "AND json_type(?1,'$.components.schemas.Offer.additionalProperties')='false' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.amount.const')='0.01' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.currency.const')='USD' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.operation.const')='check_json' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.unit.const')='report' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.path.const')='/v1/check' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.method.const')='POST' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.scheme.const')='prepaid-receipt-v1' "
    "AND json_type(?1,'$.components.schemas.Offer.properties.includes_refusals.const')='true' "
    "AND json_extract(?1,'$.components.schemas.Offer.properties.mode.enum')='[\"preview\",\"fixture\",\"prepaid\"]' "
    "AND json_type(?1,'$.components.schemas.Report.additionalProperties')='false' "
    "AND json_extract(?1,'$.components.schemas.Report.required')='[\"schema\",\"ok\",\"counts\",\"diagnostics\"]' "
    "AND json_extract(?1,'$.components.schemas.Report.properties.schema.const')='repair-check-v1' "
    "AND json_extract(?1,'$.components.schemas.Report.properties.counts.required')='[\"parsed\",\"typed\",\"laws_discharged\"]' "
    "AND json_type(?1,'$.components.schemas.Report.properties.counts.additionalProperties')='false' "
    "AND json_extract(?1,'$.components.schemas.Report.properties.diagnostics.maxItems')=1 "
    "AND json_extract(?1,'$.components.schemas.Report.properties.diagnostics.items.required')='[\"code\",\"def\",\"line\",\"col\",\"message\",\"hint\"]' "
    "AND json_type(?1,'$.components.schemas.Report.properties.diagnostics.items.additionalProperties')='false' "
    "AND json_type(?1,'$.components.schemas.Error.additionalProperties')='false' "
    "AND json_extract(?1,'$.components.schemas.Error.properties.error.enum')='[\"bad_request\",\"not_found\",\"method_not_allowed\",\"timeout\",\"already_redeemed\",\"too_large\",\"unsupported_media_type\",\"unavailable\"]' "
    "AND (SELECT count(*) FROM json_each(?1,'" OP "responses'))=11 "
    "AND (SELECT count(*) FROM json_each(?1,'" OP "responses') WHERE key IN "
    "('200','400','402','404','405','408','409','413','415','422','503'))=11 "
    "AND json_extract(?1,'" OP "responses.\"200\".content.\"application/json\".schema.allOf[0].\"$ref\"')='#/components/schemas/Report' "
    "AND json_type(?1,'" OP "responses.\"200\".content.\"application/json\".schema.allOf[1].properties.ok.const')='true' "
    "AND json_extract(?1,'" OP "responses.\"200\".content.\"application/json\".schema.allOf[1].properties.diagnostics.maxItems')=0 "
    "AND json_extract(?1,'" OP "responses.\"422\".content.\"application/json\".schema.allOf[0].\"$ref\"')='#/components/schemas/Report' "
    "AND json_type(?1,'" OP "responses.\"422\".content.\"application/json\".schema.allOf[1].properties.ok.const')='false' "
    "AND json_extract(?1,'" OP "responses.\"422\".content.\"application/json\".schema.allOf[1].properties.diagnostics.minItems')=1 "
    "AND json_extract(?1,'" OP "responses.\"402\".content.\"application/json\".schema.required')='[\"error\",\"offer\"]' "
    "AND json_type(?1,'" OP "responses.\"402\".content.\"application/json\".schema.additionalProperties')='false' "
    "AND json_extract(?1,'" OP "responses.\"402\".content.\"application/json\".schema.properties.error.enum')='[\"payment_required\",\"invalid_receipt\"]' "
    "AND json_extract(?1,'" OP "responses.\"402\".content.\"application/json\".schema.properties.offer.\"$ref\"')='#/components/schemas/Offer' "
    "AND json_type(?1,'" OP "responses.\"405\".headers.Allow.required')='true' "
    "AND json_extract(?1,'" OP "responses.\"405\".headers.Allow.schema.const')='POST' "
    ERR_CODE("400", "bad_request")
    ERR_CODE("404", "not_found")
    ERR_CODE("405", "method_not_allowed")
    ERR_CODE("408", "timeout")
    ERR_CODE("409", "already_redeemed")
    ERR_CODE("413", "too_large")
    ERR_CODE("415", "unsupported_media_type")
    ERR_CODE("503", "unavailable"),
    data, NULL, NULL));
  return 1;
}

static int funding(sqlite3 *db, char *data) {
  EXPECT(load(".github/FUNDING.yml", data));
  EXPECT(!strcmp(data, "github: MavenRain\n"));
  EXPECT(document(db, "funding.json", data));
  EXPECT(confirm(db,
    "SELECT json_extract(?1,'$.schema')='repair-funding-v1' "
    "AND json_extract(?1,'$.repository')='" REPO "' "
    "AND json_array_length(?1,'$.sponsorship')=1 "
    "AND json_extract(?1,'$.sponsorship[0].url')='" SPONSORS "' "
    "AND json_type(?1,'$.service.live')='false' "
    "AND json_type(?1,'$.service.payee')='null' "
    "AND json_type(?1,'$.service.paymentProvider')='null' "
    "AND json_type(?1,'$.service.publicUrl')='null' "
    "AND json_extract(?1,'$.service.contract')='openapi.json' "
    "AND json_extract(?1,'$.service.unit')='report' "
    "AND json_type(?1,'$.service.includes_refusals')='true' "
    "AND json_extract(?1,'$.service.operation')='check_json' "
    "AND json_extract(?1,'$.service.currency')='USD' "
    "AND json_extract(?1,'$.service.amount')='0.01'", data, NULL, NULL));
  return 1;
}

static int links(char *data) {
  char *at, *end, *intro_link;
  unsigned sections = 0, count = 0;
  EXPECT(load("llms.txt", data));
  EXPECT(strstr(data, "# repair-lang\n\n> ") == data);
  at = strstr(data, "\n## ");
  EXPECT(at);
  intro_link = strstr(data, "](");
  EXPECT(!intro_link || intro_link > at);
  EXPECT(strstr(at, "](docs/MCP.md)") && strstr(at, "](SKILL.md)") &&
         strstr(at, "](server.json)") && strstr(at, "](openapi.json)") &&
         strstr(at, "](funding.json)") && strstr(at, "](" SPONSORS ")"));
  for (at++; *at; at = end + 1) {
    char *p;
    FILE *linked;
    struct stat st;
    end = strchr(at, '\n');
    EXPECT(end);
    *end = 0;
    if (!*at) continue;
    if (!strncmp(at, "## ", 3)) {
      EXPECT(at[3] && (!sections || count));
      sections++;
      count = 0;
      continue;
    }
    EXPECT(!strncmp(at, "- [", 3) && end[-1] == ')');
    p = strstr(at, "](");
    EXPECT(p && p > at + 3);
    p += 2;
    end[-1] = 0;
    count++;
    if (!strcmp(p, SPONSORS)) continue;
    EXPECT(*p && *p != '/' && !strstr(p, "..") && !strchr(p, ':'));
    EXPECT(lstat(p, &st) == 0 && S_ISREG(st.st_mode));
    linked = fopen(p, "rb");
    EXPECT(linked && fclose(linked) == 0);
  }
  EXPECT(sections && count);
  return 1;
}

static int guest(sqlite3 *db) {
  char report[4096];
  char *args[] = {"langc", "check", "--json", "test/s16/use.lang"};
  FILE *out = fmemopen(report, sizeof report, "w");
  FILE *err = tmpfile();
  int rc, ok;
  long bytes;
  if (!out || !err) {
    if (out) fclose(out);
    if (err) fclose(err);
    return 0;
  }
  rc = langc_run(4, args, out, err);
  ok = !fflush(out) && !ferror(out) && !ferror(err);
  bytes = ftell(out);
  if (fclose(out)) ok = 0;
  if (fclose(err)) ok = 0;
  EXPECT(ok && rc == 0 && bytes > 0 && (size_t)bytes < sizeof report);
  report[bytes] = 0;
  EXPECT(confirm(db,
    "SELECT json_valid(?1) AND json_extract(?1,'$.schema')='repair-check-v1' "
    "AND json_type(?1,'$.ok')='true' "
    "AND json_type(?1,'$.counts_complete') IS NULL "
    "AND json_extract(?1,'$.counts.parsed')=22 "
    "AND json_extract(?1,'$.counts.typed')=22 "
    "AND json_extract(?1,'$.counts.laws_discharged')=3 "
    "AND json_array_length(?1,'$.diagnostics')=0",
    report, NULL, NULL));
  return 1;
}

int main(void) {
  sqlite3 *db = NULL;
  char data[CAP];
  int ok = sqlite3_open(":memory:", &db) == SQLITE_OK && registry(db, data) &&
           description(db, data) && funding(db, data) && links(data) && guest(db);
  if (db && sqlite3_close(db) != SQLITE_OK) ok = 0;
  if (!ok) return 1;
  return puts("discovery: stdio, HTTP contract, funding, local links and guest laws agree") < 0;
}
