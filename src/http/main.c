/* Bounded loopback HTTP/1.1. One request per connection, no proxy or TLS. */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "guest.h"
#include "service.h"

#define HEADER_LIMIT 8192u
#define BODY_LIMIT (8u * SOURCE_MAX_BYTES)

typedef struct {
  const char *status;
  const char *error;
} Reply;

static const Reply replies[RESULT_COUNT] = {
  [OK_REPORT] = {"200 OK", NULL},
  [REFUSED_REPORT] = {"422 Unprocessable Content", NULL},
  [OFFER] = {"402 Payment Required", "payment_required"},
  [INVALID] = {"402 Payment Required", "invalid_receipt"},
  [CONFLICT] = {"409 Conflict", "already_redeemed"},
  [DOWN] = {"503 Service Unavailable", "unavailable"},
  [BAD] = {"400 Bad Request", "bad_request"},
  [NOT_FOUND] = {"404 Not Found", "not_found"},
  [METHOD] = {"405 Method Not Allowed", "method_not_allowed"},
  [TOO_LARGE] = {"413 Content Too Large", "too_large"},
  [MEDIA] = {"415 Unsupported Media Type", "unsupported_media_type"},
  [TIMEOUT] = {"408 Request Timeout", "timeout"}
};

static int number(const char *s, unsigned max, unsigned *value) {
  unsigned n = 0;
  if (!*s || (*s == '0' && s[1])) return 0;
  while (*s) {
    unsigned d = (unsigned char)*s++ - (unsigned)'0';
    if (d > 9 || d > max || n > (max - d) / 10) return 0;
    n = n * 10 + d;
  }
  *value = n;
  return 1;
}

/* Each direction has one deadline, including partial reads and writes. */
typedef enum { WAIT_ERROR, EXPIRED, READY } WaitResult;

static uint64_t millis(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) || ts.tv_sec < 0) return 0;
  return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000 + 1;
}

static uint64_t deadline(unsigned interval) {
  uint64_t now = millis();
  return now && now <= UINT64_MAX - interval ? now + interval : 0;
}

static WaitResult ready(int fd, short events, uint64_t end) {
  struct pollfd p;
  p.fd = fd;
  p.events = events;
  for (;;) {
    uint64_t now = millis();
    int rc;
    if (!now || !end) return WAIT_ERROR;
    if (now >= end) return EXPIRED;
    if (end - now > 60000) return WAIT_ERROR;
    rc = poll(&p, 1, (int)(end - now));
    if (rc < 0 && errno == EINTR) continue;
    if (!rc) return EXPIRED;
    if (rc < 0 || (p.revents & POLLNVAL)) return WAIT_ERROR;
    if ((p.revents & events) || (events == POLLIN && (p.revents & POLLHUP))) return READY;
    return WAIT_ERROR;
  }
}

static int send_bytes(int fd, const char *buf, size_t length, uint64_t end) {
  while (length) {
    ssize_t n;
    if (ready(fd, POLLOUT, end) != READY) return 0;
    n = send(fd, buf, length, MSG_DONTWAIT);
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n <= 0) return 0;
    buf += (size_t)n;
    length -= (size_t)n;
  }
  return 1;
}

static int respond(Service *service, int fd, Result result) {
  char hdr[512];
  const Reply *reply = &replies[result];
  char *text = service->report;
  uint64_t end = deadline(10000);
  int n;
  size_t size;
  if (reply->error) {
    if (result == OFFER || result == INVALID) {
      n = snprintf(text, REPORT_BYTES,
        "{\"error\":\"%s\",\"offer\":{\"operation\":\"check_json\",\"method\":\"POST\","
        "\"path\":\"/v1/check\",\"currency\":\"USD\",\"amount\":\"0.01\",\"unit\":\"report\","
        "\"includes_refusals\":true,\"scheme\":\"prepaid-receipt-v1\",\"mode\":\"%s\"}}\n",
        reply->error, mode_name(service->ledger.mode));
    } else n = snprintf(text, REPORT_BYTES, "{\"error\":\"%s\"}\n", reply->error);
    if (n <= 0 || n >= REPORT_BYTES) return 0;
  }
  size = strlen(text);
  n = snprintf(hdr, sizeof hdr, "HTTP/1.1 %s\r\nContent-Type: application/json\r\n"
    "Content-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n%s\r\n",
    reply->status, size, result == METHOD ? "Allow: POST\r\n" : "");
  return n > 0 && (size_t)n < sizeof hdr && send_bytes(fd, hdr, (size_t)n, end) &&
         send_bytes(fd, text, size, end);
}

static char *line(char **next) {
  char *start = *next, *end = strstr(start, "\r\n"), *p;
  if (!end) return NULL;
  *end = 0;
  *next = end + 2;
  for (p = start; p < end; p++)
    if ((unsigned char)*p < 32 || (unsigned char)*p > 126) return NULL;
  return start;
}

static int headers(char *text, const char *host, Request *request,
                   unsigned *length, Result *failure) {
  static const char tchars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!#$%&'*+-.^_`|~";
  const char *authority = NULL, *type = NULL, *size = NULL;
  char *start = line(&text), *path, *protocol;
  *failure = BAD;
  if (!start || !(path = strchr(start, ' '))) return 0;
  *path++ = 0;
  if (!(protocol = strchr(path, ' '))) return 0;
  *protocol++ = 0;
  if (!*start || strspn(start, tchars) != strlen(start) ||
      !*path || strcmp(protocol, "HTTP/1.1")) return 0;
  while (*text) {
    char *name = line(&text), *value, *end;
    const char **field = NULL;
    if (!name || !(value = strchr(name, ':')) || value == name) return 0;
    *value++ = 0;
    if (strspn(name, tchars) != strlen(name)) return 0;
    while (*value == ' ') value++;
    end = value + strlen(value);
    while (end > value && end[-1] == ' ') *--end = 0;
    if (!strcasecmp(name, "Host")) field = &authority;
    else if (!strcasecmp(name, "Content-Type")) field = &type;
    else if (!strcasecmp(name, "Content-Length")) field = &size;
    else if (!strcasecmp(name, "Idempotency-Key")) field = &request->key;
    else if (!strcasecmp(name, "Repair-Receipt")) field = &request->receipt;
    else if (!strcasecmp(name, "Transfer-Encoding") || !strcasecmp(name, "Expect") ||
             !strcasecmp(name, "Content-Encoding") || !strcasecmp(name, "Origin") ||
             !strcasecmp(name, "Upgrade")) return 0;
    if (field) {
      if (*field) return 0;
      *field = value;
    }
  }
  if (!authority || strcmp(authority, host)) return 0;
  if (size && (!*size || strspn(size, "0123456789") != strlen(size) ||
               (size[0] == '0' && size[1]))) return 0;
  if (strcmp(path, "/v1/check")) { *failure = NOT_FOUND; return 0; }
  if (strcmp(start, "POST")) { *failure = METHOD; return 0; }
  if (!size) return 0;
  if (!type || strcasecmp(type, "application/json")) { *failure = MEDIA; return 0; }
  if (!number(size, BODY_LIMIT, length)) { *failure = TOO_LARGE; return 0; }
  return 1;
}

static int receive(int fd, char *data, size_t *n, size_t limit, uint64_t end, Result *error) {
  while (*n < limit) {
    ssize_t got;
    WaitResult state = ready(fd, POLLIN, end);
    if (state != READY) { *error = state == EXPIRED ? TIMEOUT : DOWN; return 0; }
    got = recv(fd, data + *n, limit - *n, MSG_DONTWAIT);
    if (got < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (got <= 0) { *error = BAD; return 0; }
    *n += (size_t)got;
    data[*n] = 0;
    return 1;
  }
  *error = TOO_LARGE;
  return 0;
}

static Result handle(Service *service, int fd, const char *host, JsonFrame *frame, char *data) {
  Request request = {0};
  uint64_t end = deadline(10000);
  size_t count = 0, offset;
  unsigned length;
  char *boundary;
  Result error;
  Json *root, *source;
  do {
    if (!receive(fd, data, &count, HEADER_LIMIT, end, &error)) return error;
    boundary = strstr(data, "\r\n\r\n");
    if (!boundary && memchr(data, 0, count)) return BAD;
  } while (!boundary);
  offset = (size_t)(boundary - data) + 4;
  boundary[2] = 0;
  if (!headers(data, host, &request, &length, &error)) return error;
  while (count < offset + length)
    if (!receive(fd, data, &count, offset + length, end, &error)) return error;
  root = mcp_parse(frame, data + offset, length);
  source = mcp_field(root, "source");
  if (!source || source->kind != JSON_STRING || root->first->next) return BAD;
  if (source->value.size > SOURCE_MAX_BYTES) return TOO_LARGE;
  request.source = source->value;
  return check_request(service, &request);
}

/* Early refusals can leave a body in flight. Send the FIN before closing
   the read side so a TCP reset does not discard the status at the client. */
static void finish_connection(int fd) {
  char discard[4096];
  uint64_t end = deadline(500);
  size_t left = BODY_LIMIT;
  if (shutdown(fd, SHUT_WR)) return;
  while (left && ready(fd, POLLIN, end) == READY) {
    ssize_t n = recv(fd, discard, left < sizeof discard ? left : sizeof discard, MSG_DONTWAIT);
    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
    if (n <= 0) break;
    left -= (size_t)n;
  }
}

static int serve(Service *service, int listener, unsigned port, unsigned count,
                 JsonFrame *frame, char *wire) {
  struct sockaddr_in address;
  socklen_t length = sizeof address;
  char host[32];
  int one = 1, flags, n;
  unsigned i;
  memset(&address, 0, sizeof address);
  address.sin_family = AF_INET;
  address.sin_port = htons((uint16_t)port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) ||
      bind(listener, (struct sockaddr *)&address, sizeof address) ||
      listen(listener, 8) || (flags = fcntl(listener, F_GETFL, 0)) < 0 ||
      fcntl(listener, F_SETFL, flags | O_NONBLOCK) < 0 ||
      getsockname(listener, (struct sockaddr *)&address, &length)) return 0;
  port = ntohs(address.sin_port);
  n = snprintf(host, sizeof host, "127.0.0.1:%u", port);
  if (n <= 0 || (size_t)n >= sizeof host ||
      printf("{\"port\":%u,\"mode\":\"%s\"}\n", port, mode_name(service->ledger.mode)) < 0 ||
      fflush(stdout)) return 0;
  for (i = 0; i < count; i++) {
    int client = -1;
    Result result;
    uint64_t idle = deadline(60000);
    while (client < 0) {
      WaitResult state = ready(listener, POLLIN, idle);
      if (state == EXPIRED) return 1;
      if (state != READY) return 0;
      client = accept(listener, NULL, NULL);
      if (client < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK ||
            errno == ECONNABORTED
#ifdef EPROTO
            || errno == EPROTO
#endif
            ) continue;
        return 0;
      }
    }
    result = handle(service, client, host, frame, wire);
    service->usage.totals[result]++;
    if (!respond(service, client, result)) service->usage.writes_failed++;
    else finish_connection(client);
    if (close(client) && errno != EINTR) return 0;
    if (service->ledger.broken) return 0;
  }
  return 1;
}

int main(int argc, char **argv) {
  Service *service;
  JsonFrame *frame;
  char *wire;
  unsigned port, count;
  int ok = 0, listener;
  if ((argc != 3 && argc != 4) || !number(argv[1], 65535, &port) ||
      !number(argv[2], MAX_REQUESTS, &count) || !count) {
    fputs("usage: repair-http PORT REQUEST_LIMIT [PRIVATE_LEDGER]\n", stderr);
    return 2;
  }
  if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return 2;
  service = calloc(1, sizeof *service);
  frame = malloc(sizeof *frame);
  wire = malloc(HEADER_LIMIT + BODY_LIMIT + 1);
  if (service && frame && wire && ledger_open(&service->ledger, argc == 4 ? argv[3] : NULL)) {
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener >= 0) {
      ok = serve(service, listener, port, count, frame, wire);
      if (close(listener) && errno != EINTR) ok = 0;
    }
    if (!ledger_close(&service->ledger)) ok = 0;
    if (ok && !usage_report(service, stdout)) ok = 0;
  }
  free(wire);
  free(frame);
  free(service);
  if (!ok) fputs("repair-http: service unavailable\n", stderr);
  return ok ? 0 : 2;
}
