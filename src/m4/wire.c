/* Bounded fields use the M2 framing and digest convention. */
#include "m4/internal.h"

M4Status m4_emit(M2Status status) {
  if (status == M2_OK) return M4_OK;
  return status == M2_LIMIT ? M4_BUDGET : M4_TOOL;
}

int m4_take(M1Bytes *s, const char *prefix) {
  size_t n = strlen(prefix);
  if (s->len < n || memcmp(s->data, prefix, n)) return 0;
  s->data += n;
  s->len -= n;
  return 1;
}

int m4_number(M1Bytes *s, uint32_t *v) {
  size_t i = 0;
  uint32_t a = 0;
  while (i < s->len && s->data[i] >= '0' && s->data[i] <= '9') {
    unsigned digit = s->data[i] - '0';
    if ((i && !a) || a > (UINT32_MAX - digit) / 10u) return 0;
    a = a * 10u + digit;
    ++i;
  }
  if (!i) return 0;
  s->data += i;
  s->len -= i;
  *v = a;
  return 1;
}

int m4_same(Input x, Input y) {
  return x.n == y.n && x.limit == y.limit;
}

int m4_exact(Kind kind) {
  return kind == EXAMPLE || kind == TEST_CASE || kind == PROPOSAL;
}

const char *m4_name(Kind k) {
  switch (k) {
    case EXAMPLE: return "example";
    case TEST_CASE: return "test";
    case PRESERVE: return "preserve";
    case LIMIT: return "within-limit";
    case NO_PANIC: return "no-panic";
    case PROPOSAL: return "proposal";
  }
  return "unknown";
}

const char *m4_status(M4Status s) {
  switch (s) {
    case M4_OK: return "ok";
    case M4_INVALID: return "invalid";
    case M4_BUDGET: return "budget";
    case M4_UNSUPPORTED: return "unsupported";
    case M4_STALE: return "stale";
    case M4_OPEN: return "open";
    case M4_TOOL: return "tool";
  }
  return "unknown";
}

static M4Status request(const char *verb, M1Bytes packet, M2Buffer *out) {
  M1Bytes fields[8];
  size_t n = 0, i;
  if (!strcmp(verb, "draft") || !strcmp(verb, "quotes") ||
      !strcmp(verb, "proposals")) n = 3;
  else if (!strcmp(verb, "review")) n = 4;
  else if (!strcmp(verb, "program")) n = 5;
  else if (!strcmp(verb, "terms")) n = 7;
  else if (!strcmp(verb, "data")) n = 6;
  else if (!strcmp(verb, "calls") || !strcmp(verb, "questions")) n = 1;
  else if (!strcmp(verb, "baseline")) n = 2;
  else if (!strcmp(verb, "results") || !strcmp(verb, "distinguish")) n = 3;
  else return M4_INVALID;
  for (i = 0; i < n; ++i)
    if (!m2_frame(&packet, &fields[i])) return M4_INVALID;
  if (packet.len) return M4_INVALID;
  if (!strcmp(verb, "questions")) return m4_questions(fields[0], out);
  if (n >= 6) return m4_terms(n == 7, fields, out);
  if (n < 3 || !strcmp(verb, "results") || !strcmp(verb, "distinguish"))
    return m4_measure(verb, fields, out);
  return m4_compile(verb, fields, out);
}

M4Status m4_request(const char *verb, M1Bytes packet, M2Buffer *out) {
  M4Status status;
  if (!verb || !packet.data || !out || !out->data || !out->cap || out->len)
    return M4_INVALID;
  if (packet.len > M4_WIRE) return M4_BUDGET;
  status = request(verb, packet, out);
  if (status != M4_OK) out->len = 0;
  out->data[out->len] = 0;
  return status;
}
