/* Bounded stdin/stdout adapter. Errand owns isolation and all tool runs.
   The adapter never opens a workspace, candidate, law or harness path. */
#include "m1/policy.h"
#include <stdio.h>
#include <string.h>

enum { LINE_CAP = M1_OPERATION_CAP + 128 };

static int read_hash(const char *s, StoreHash *out) {
  if (!valid_hash(s)) return 0;
  memcpy(out->tag, s, sizeof out->tag);
  return 1;
}

static int length_arg(const char *s, size_t *len) {
  size_t i, count = 0;
  if (!s[0] || s[0] == '0') return 0;
  for (i = 0; s[i]; ++i) {
    if (s[i] < '0' || s[i] > '9' || i >= 4) return 0;
    count = count * 10 + (unsigned)(s[i] - '0');
    if (count > M1_SOURCE_CAP) return 0;
  }
  *len = count;
  return 1;
}

static M1Status describe(M1Bytes src, const M1Policy *p, const char *token,
                         M1Edit *e, char line[LINE_CAP]) {
  char text[M1_OPERATION_CAP];
  int n;
  M1Status status = m1_bind(p->input, token, e);
  if (status != M1_OK) return status;
  status = m1_operation(src, e, text, sizeof text);
  if (status != M1_OK) return status;
  n = snprintf(line, LINE_CAP, "{\"profile\":\"%s\",\"edit\":%s}", p->profile.tag, text);
  if (n < 0) return M1_TOOL;
  return n < LINE_CAP ? M1_OK : M1_BUDGET;
}

static M1Status locate(M1Bytes src, const char *function, const char *profile,
                       M1Site *site, M1Policy *p) {
  M1Edit anchor;
  M1Bytes key;
  char text[M1_OPERATION_CAP];
  M1Status status;
  if (!read_hash(profile, &p->profile)) return M1_STALE;
  status = m1_discover(src, "counter.rs", function, site);
  if (status != M1_OK) return status;
  p->input = site;
  p->budget = M1_ROWS;
  status = m1_bind(site, site->op, &anchor);
  if (status != M1_OK) return status;
  status = m1_operation(src, &anchor, text, sizeof text);
  if (status != M1_OK) return status;
  key.data = (const unsigned char *)text;
  key.len = strlen(text);
  return m1_hash(key, &p->anchor) ? M1_OK : M1_TOOL;
}

static M1Status output_bytes(const unsigned char *s, size_t n) {
  return fwrite(s, 1, n, stdout) == n && !ferror(stdout) ? M1_OK : M1_TOOL;
}

static M1Status plan(M1Bytes src, M1Policy *p, const char *budget,
                     const char *const *events) {
  M1Output rows;
  M1Edit e;
  char lines[M1_ROWS][LINE_CAP];
  size_t i;
  M1Status status;
  if (budget) {
    if (budget[0] < '0' || budget[0] > '6' || budget[1]) return M1_BUDGET;
    p->budget = (unsigned)(budget[0] - '0');
  }
  status = m1_policy(p, NULL, events, &rows);
  if (status != M1_OK) return status;
  if (events) {
    status = describe(src, p, rows.selected, &e, lines[0]);
    if (status != M1_OK) return status;
    return puts(lines[0]) < 0 ? M1_TOOL : M1_OK;
  }
  for (i = 0; i < M1_ROWS; ++i) {
    status = describe(src, p, rows.token[i], &e, lines[i]);
    if (status != M1_OK) return status;
  }
  for (i = 0; i < M1_ROWS; ++i) if (puts(lines[i]) < 0) return M1_TOOL;
  return M1_OK;
}

/* Require exact agreement with a canonical operation from this run.
   Do not accept caller-supplied offsets, duplicate JSON keys or extra edits. */
static M1Status request(M1Bytes src, const M1Policy *p, const char *line, M1Edit *e) {
  char actual[LINE_CAP];
  M1Output rows;
  size_t i;
  M1Status status = m1_policy(p, NULL, NULL, &rows);
  if (status != M1_OK) return status;
  for (i = 0; i < M1_ROWS; ++i) {
    status = describe(src, p, rows.token[i], e, actual);
    if (status != M1_OK) return status;
    if (!strcmp(line, actual)) return M1_OK;
  }
  return M1_STALE;
}

static M1Status apply(M1Bytes src, const M1Edit *e) {
  M1Site parsed;
  unsigned char dest[M1_SOURCE_CAP];
  M1Bytes result;
  M1Status status = m1_apply(src, e, 1, dest, sizeof dest, &result.len);
  if (status != M1_OK) return status;
  result.data = dest;
  status = m1_readback(src, e, result, &parsed);
  if (status != M1_OK) return status;
  return output_bytes(result.data, result.len);
}

static M1Status record(M1Bytes src, const M1Policy *p, const M1Edit *e,
                       M1Bytes actual, char **args) {
  M1Site dest;
  M1Readback r;
  M1Output rows;
  M1Status status;
  if (!read_hash(args[0], &r.law) || !read_hash(args[1], &r.harness) || !args[2][0] ||
      !read_hash(args[2] + 1, &r.evidence)) return M1_STALE;
  status = m1_readback(src, e, actual, &dest);
  if (status != M1_OK) return status;
  r.parsed = &dest;
  r.rule = e->rule;
  r.verdict = args[2][0];
  status = m1_policy(p, &r, NULL, &rows);
  if (status != M1_OK) return status;
  if (printf("{\"candidate\":\"%s\",\"syntax\":\"%s\",\"profile\":\"%s\","
             "\"law\":\"%s\",\"harness\":\"%s\",\"record\":\"%s\","
             "\"observation\":\"%c\",\"pending\":%s,\"scope\":\"external\"}\n",
             dest.source.tag, dest.subtree.tag, p->profile.tag,
             r.law.tag, r.harness.tag, r.evidence.tag, r.verdict,
             rows.pending ? "true" : "false") < 0) return M1_TOOL;
  return M1_OK;
}

static M1Status run(int argc, char **argv) {
  unsigned char wire[2 * M1_SOURCE_CAP + 1];
  size_t n, split;
  M1Bytes src, dest;
  M1Policy p;
  M1Site s;
  M1Edit edit;
  M1Status status;
  if (argc < 4) return M1_TOOL;
  n = fread(wire, 1, sizeof wire, stdin);
  if (ferror(stdin)) return M1_TOOL;
  if (!feof(stdin) || n == sizeof wire) return M1_BUDGET;
  split = n;
  if (!strcmp(argv[1], "record") &&
      (argc != 9 || !length_arg(argv[5], &split) || split >= n)) return M1_MISMATCH;
  src.data = wire;
  src.len = split;
  status = locate(src, argv[2], argv[3], &s, &p);
  if (status != M1_OK) return status;
  if (argc == 5 && !strcmp(argv[1], "plan")) return plan(src, &p, argv[4], NULL);
  if (argc == 4 + M1_ROWS && !strcmp(argv[1], "choose")) {
    const char *events[M1_ROWS];
    size_t i;
    for (i = 0; i < M1_ROWS; ++i) events[i] = argv[4 + i];
    return plan(src, &p, NULL, events);
  }
  if ((argc != 5 || strcmp(argv[1], "apply")) &&
      (argc != 9 || strcmp(argv[1], "record"))) return M1_TOOL;
  status = request(src, &p, argv[4], &edit);
  if (status != M1_OK) return status;
  if (argc == 5) return apply(src, &edit);
  dest.data = wire + split;
  dest.len = n - split;
  return record(src, &p, &edit, dest, argv + 6);
}

int main(int argc, char **argv) {
  M1Status status = run(argc, argv);
  if (fflush(stdout)) status = M1_TOOL;
  if (status == M1_OK) return 0;
  if (fprintf(stderr, "m1: %s\n", m1_status(status)) < 0) return 2;
  return status == M1_TOOL ? 2 : 1;
}
