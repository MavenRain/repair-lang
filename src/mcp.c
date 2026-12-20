/* Local MCP over stdio. No path arguments, store, execution or search. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdlib.h>
#include <string.h>
#include "guest.h"
#include "mcp.h"

#define FRAME_LIMIT (8 * SOURCE_MAX_BYTES)
#define VERSION "2025-11-25"

typedef enum { NEW, NEGOTIATED, READY } Phase;
typedef struct {
  const char *name, *description;
  SourceOperation operation;
} Tool;

static const Tool tools[] = {
  {"check", "Check repair-lang source and return ok or the first diagnostic.", SOURCE_CHECK},
  {"check_json", "Check repair-lang source and return repair-check-v1 progress and hints.", SOURCE_JSON},
  {"fmt", "Check and render repair-lang source in canonical format.", SOURCE_FORMAT}
};

static int object(const Json *v) { return v && v->kind == JSON_OBJECT; }
static int string(const Json *v) { return v && v->kind == JSON_STRING; }

/* Preserve the caller's UTF-8 and integer precision. */
static int header(FILE *out, const Json *id) {
  size_t i;
  if (fputs("{\"jsonrpc\":\"2.0\",\"id\":", out) < 0) return 0;
  if (!id) return fputs("null", out) >= 0;
  if (id->kind == JSON_INTEGER)
    return fwrite(id->value.data, 1, id->value.size, out) == id->value.size;
  if (fputc('"', out) == EOF) return 0;
  for (i = 0; i < id->value.size; i++) {
    unsigned c = (unsigned char)id->value.data[i];
    if (c < 32 || c == '"' || c == '\\') {
      if (fprintf(out, "\\u%04x", c) < 0) return 0;
    } else if (fputc((int)c, out) == EOF) return 0;
  }
  return fputc('"', out) != EOF;
}

static int error(FILE *out, const Json *id, int code, const char *message) {
  return header(out, id) && fprintf(out, ",\"error\":{\"code\":%d,\"message\":", code) > 0 &&
    json_quote(out, message) && fputs("}}\n", out) >= 0;
}

static int invalid(FILE *out, const Json *id) {
  return error(out, id, -32602, "Invalid params");
}

static int list(FILE *out, const Json *id) {
  size_t i;
  if (!header(out, id) || fputs(",\"result\":{\"tools\":[", out) < 0) return 0;
  for (i = 0; i < sizeof tools / sizeof *tools; i++) {
    if ((i && fputc(',', out) == EOF) || fputs("{\"name\":", out) < 0 ||
        !json_quote(out, tools[i].name) || fputs(",\"description\":", out) < 0 ||
        !json_quote(out, tools[i].description) ||
        fputs(",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"source\":"
              "{\"type\":\"string\"}},\"required\":[\"source\"],\"additionalProperties\":false}}", out) < 0)
      return 0;
  }
  return fputs("]}}\n", out) >= 0;
}

static int execute(FILE *out, const Json *id, SourceOperation op, Slice source) {
  Diag diag;
  int status, ok, internal;
  long size;
  char *buffer = malloc(SOURCE_MAX_BYTES + 2);
  FILE *stream = buffer ? fmemopen(buffer, SOURCE_MAX_BYTES + 2, "w") : NULL;
  if (!stream) {
    free(buffer);
    return error(out, id, -32603, "Cannot open compiler buffer");
  }
  buffer[0] = 0;
  status = langc_source(op, source.data, source.size, stream, &diag);
  internal = status == 2 && op != SOURCE_JSON &&
             (!diag.set || !diag.code || strcmp(diag.code, "IO_SIZE") != 0);
  if (status && !internal && op != SOURCE_JSON && diag.set) diag_print(&diag, stream);
  ok = !fflush(stream) && !ferror(stream);
  size = ftell(stream);
  if (size < 0 || (size_t)size > SOURCE_MAX_BYTES) ok = 0;
  if (fclose(stream)) ok = 0;
  if (!ok || internal || (status && !size)) {
    free(buffer);
    return error(out, id, -32603, "Cannot return compiler result");
  }
  buffer[size] = 0;
  ok = header(out, id) && fputs(",\"result\":{\"content\":[{\"type\":\"text\",\"text\":", out) >= 0 &&
    json_quote(out, buffer) && fprintf(out, "}],\"isError\":%s}}\n", status ? "true" : "false") > 0;
  free(buffer);
  return ok;
}

static int call(FILE *out, const Json *id, const Json *params) {
  Json *name = mcp_field(params, "name");
  Json *args = mcp_field(params, "arguments");
  size_t i;
  if (!object(params) || !string(name) || (args && !object(args))) return invalid(out, id);
  for (i = 0; i < sizeof tools / sizeof *tools; i++)
    if (mcp_string(name, tools[i].name)) {
      Json *source = mcp_field(args, "source");
      if (!string(source) || args->first->next) return invalid(out, id);
      return execute(out, id, tools[i].operation, source->value);
    }
  return error(out, id, -32602, "Unknown tool");
}

static int dispatch(FILE *out, Phase *phase, const Json *root) {
  Json *id = mcp_field(root, "id");
  Json *method = mcp_field(root, "method");
  Json *params = mcp_field(root, "params");
  Json *result = mcp_field(root, "result");
  Json *err = mcp_field(root, "error");
  int good_id = id && (string(id) || id->kind == JSON_INTEGER);
  if (!root) return error(out, NULL, -32700, "Parse error");
  if (!mcp_string(mcp_field(root, "jsonrpc"), "2.0") || !string(method) ||
      (id && !good_id) || result || err)
    return error(out, good_id && (method || (!result && !err)) ? id : NULL, -32600, "Invalid request");
  if (!id) {
    if (*phase == NEGOTIATED && mcp_string(method, "notifications/initialized") &&
        (!params || object(params))) *phase = READY;
    return 1;
  }
  if (mcp_string(method, "ping")) {
    if (params && !object(params)) return invalid(out, id);
    return header(out, id) && fputs(",\"result\":{}}\n", out) >= 0;
  }
  if (mcp_string(method, "initialize")) {
    Json *info = mcp_field(params, "clientInfo");
    if (*phase != NEW) return error(out, id, -32600, "Already initialized");
    if (!object(params) || !string(mcp_field(params, "protocolVersion")) ||
        !object(mcp_field(params, "capabilities")) ||
        !string(mcp_field(info, "name")) || !string(mcp_field(info, "version"))) return invalid(out, id);
    *phase = NEGOTIATED;
    return header(out, id) && fputs(",\"result\":{\"protocolVersion\":\"" VERSION "\","
      "\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"repair-lang\",\"version\":\"1\"}}}\n", out) >= 0;
  }
  if (*phase != READY) return error(out, id, -32600, "Initialization required");
  if (mcp_string(method, "tools/list"))
    return (params && !object(params)) || mcp_field(params, "cursor") ? invalid(out, id) : list(out, id);
  if (mcp_string(method, "tools/call")) return call(out, id, params);
  return error(out, id, -32601, "Method not found");
}

int mcp_serve(FILE *in, FILE *out) {
  Phase phase = NEW;
  char *line = malloc(FRAME_LIMIT);
  JsonFrame *frame = malloc(sizeof *frame);
  int ok = line && frame;
  while (ok) {
    size_t n = 0;
    int c, too_long = 0;
    Json *root;
    while ((c = fgetc(in)) != EOF && c != '\n') {
      if (n == FRAME_LIMIT) too_long = 1;
      else ((unsigned char *)line)[n++] = (unsigned char)c;
    }
    if (ferror(in)) { ok = 0; break; }
    if (c == EOF && !n) break;
    root = too_long || c == EOF ? NULL : mcp_parse(frame, line, n);
    ok = dispatch(out, &phase, root) && !fflush(out) && !ferror(out);
    if (c == EOF) break;
  }
  free(frame);
  free(line);
  return ok ? 0 : 2;
}
