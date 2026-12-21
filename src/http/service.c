/* Keep the payment boundary outside the compiler and the guest. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <string.h>
#include "guest.h"
#include "service.h"

static int identifier(const char *value, size_t length, StoreHash *digest) {
  Sha256 h;
  if (strlen(value) != length || strspn(value, "0123456789abcdef") != length) return 0;
  sha_init(&h);
  if (!sha_update(&h, value, length)) return 0;
  sha_finish(&h, digest);
  return 1;
}

/* Count retries separately from durable conflicts. An unpaid challenge
   and its paid retry can be two requests for a single report. */
static int note_key(Usage *usage, const RequestKey *key) {
  unsigned i;
  for (i = 0; i < usage->first; i++) {
    if (!strcmp(usage->keys[i].digest.tag, key->digest.tag)) {
      usage->repeats++;
      return 1;
    }
  }
  if (usage->first >= MAX_REQUESTS) return 0;
  usage->keys[usage->first++] = *key;
  return 1;
}

static Result compile_report(Service *service, Slice source) {
  Diag diag;
  char *text = service->report;
  FILE *out = fmemopen(text, REPORT_BYTES, "w");
  int status, ok;
  long bytes;
  if (!out) return DOWN;
  status = langc_source(SOURCE_JSON, source.data, source.size, out, &diag);
  ok = !fflush(out) && !ferror(out);
  bytes = ftell(out);
  if (fclose(out) || !ok || bytes <= 0 || bytes >= REPORT_BYTES) return DOWN;
  text[bytes] = 0;
  if (text[bytes - 1] != '\n' || strlen(text) != (size_t)bytes ||
      strstr(text, "\"counts_complete\":false")) return DOWN;
  if (!status) return OK_REPORT;
  if (status == 1 && diag.set && diag.code && !diag.host_oom &&
      strcmp(diag.code, "INTERNAL") && strcmp(diag.code, "REFUSE"))
    return REFUSED_REPORT;
  return DOWN;
}

Result check_request(Service *service, const Request *request) {
  RequestKey key;
  Receipt receipt;
  Result result;
  if (service->ledger.broken) return DOWN;
  if (!request->key) {
    if (request->receipt) return BAD;
    service->usage.unkeyed++;
    return OFFER;
  }
  if (!identifier(request->key, 32, &key.digest)) return BAD;
  if (!note_key(&service->usage, &key)) return DOWN;
  if (!request->receipt) return OFFER;
  if (!identifier(request->receipt, 64, &receipt.digest)) return INVALID;
  switch (reserve(&service->ledger, &receipt, &key)) {
    case INVALID_RECEIPT: return INVALID;
    case ALREADY_USED: return CONFLICT;
    case LEDGER_ERROR: return DOWN;
    case RESERVED:
      result = compile_report(service, request->source);
      if (!finish_report(&service->ledger, result == OK_REPORT || result == REFUSED_REPORT))
        return DOWN;
      return result;
  }
  return DOWN;
}

int usage_report(const Service *service, FILE *out) {
  const Usage *u = &service->usage;
  const unsigned *n = u->totals;
  unsigned bad = n[BAD] + n[NOT_FOUND] + n[METHOD] + n[TOO_LARGE] + n[MEDIA] + n[TIMEOUT];
  unsigned uses = n[OK_REPORT] + n[REFUSED_REPORT];
  unsigned total = bad + uses + n[OFFER] + n[INVALID] + n[CONFLICT] + n[DOWN];
  if (fprintf(out, "{\"schema\":\"repair-usage-v1\",\"mode\":\"%s\",\"requests\":%u,"
      "\"first_keys\":%u,\"repeat_keys\":%u,\"unkeyed\":%u,\"bad_requests\":%u,"
      "\"unpaid\":%u,\"invalid_receipts\":%u,\"conflicts\":%u,\"accepted\":%u,"
      "\"refused\":%u,\"unavailable\":%u,\"redemptions\":%u,\"write_failures\":%u,",
      mode_name(service->ledger.mode), total, u->first, u->repeats, u->unkeyed, bad,
      n[OFFER], n[INVALID], n[CONFLICT], n[OK_REPORT], n[REFUSED_REPORT], n[DOWN],
      uses, u->writes_failed) < 0) return 0;
  if (service->ledger.mode == PREPAID) {
    if (fprintf(out, "\"live_requests\":%u,\"live_redemptions\":%u,", total, uses) < 0)
      return 0;
  } else if (fputs("\"live_requests\":null,\"live_redemptions\":null,", out) < 0) return 0;
  return fputs("\"settlements\":null}\n", out) >= 0 && !fflush(out) && !ferror(out);
}
