#ifndef REPAIR_HTTP_SERVICE_H
#define REPAIR_HTTP_SERVICE_H

#include "ledger.h"
#include "mcp.h"

#define MAX_REQUESTS 1024
#define REPORT_BYTES 32768

typedef enum {
  OK_REPORT, REFUSED_REPORT, OFFER, INVALID, CONFLICT, DOWN,
  BAD, NOT_FOUND, METHOD, TOO_LARGE, MEDIA, TIMEOUT, RESULT_COUNT
} Result;

typedef struct {
  unsigned totals[RESULT_COUNT], writes_failed;
  unsigned first, repeats, unkeyed;
  RequestKey keys[MAX_REQUESTS];
} Usage;

typedef struct {
  const char *receipt, *key;
  Slice source;
} Request;

typedef struct {
  Ledger ledger;
  Usage usage;
  char report[REPORT_BYTES];
} Service;

Result check_request(Service *service, const Request *request);
int usage_report(const Service *service, FILE *out);

#endif
