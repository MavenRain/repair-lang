/* Check the application reader against the public file contract.
   Compile the production reader and verifier here with local counters.
   Library and OS activity is outside this measurement. */
#include "proof/proof.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum Input { EXPECTED_PIN, CLAIM_FILE, PROOF_FILE, FILE_COUNT };
typedef struct {
  const char *name;
  size_t expected, bytes;
  int saw_eof, closed;
} Observed;
static Observed inputs[FILE_COUNT];
static unsigned next_input;
static int invalid;
static int current = -1;

static int checked_open(const char *path, int flags) {
  if (next_input >= FILE_COUNT || current != -1 ||
      flags != (O_RDONLY | O_NOFOLLOW | O_NONBLOCK) ||
      strcmp(path, inputs[next_input].name)) {
    invalid = 1;
    return -1;
  }
  current = open(path, flags);
  return current;
}
static ssize_t counted_read(int fd, void *buf, size_t n) {
  Observed *o;
  ssize_t got;
  if (next_input >= FILE_COUNT || current < 0 || fd != current || !n) {
    invalid = 1;
    return -1;
  }
  o = inputs + next_input;
  if (o->saw_eof || o->bytes > o->expected ||
      (o->expected == o->bytes ? n != 1 : n > o->expected - o->bytes)) {
    invalid = 1;
    return -1;
  }
  got = read(fd, buf, n);
  if (got == 0) o->saw_eof = 1;
  if (got > 0) o->bytes += (size_t)got;
  return got;
}
static int counted_close(int fd) {
  int status;
  if (next_input >= FILE_COUNT || current < 0 || fd != current) {
    invalid = 1;
    return -1;
  }
  status = close(fd);
  inputs[next_input++].closed = status == 0;
  current = -1;
  return status;
}
#define open checked_open
#define read counted_read
#define close counted_close
#include "proof/read.c"
#define main public_main
#ifdef S9_LIGERO
#include "ligero/verifier.c"
#else
#include "proof/verifier.c"
#endif
#undef main
#undef open
#undef read
#undef close

int main(int argc, char **argv) {
#ifdef S9_LIGERO
  static const size_t expected[FILE_COUNT] = {64, 513, 3975424};
#else
  static const size_t expected[FILE_COUNT] = {64, 513, 14869952};
#endif
  unsigned i;
  if (argc != 4) return 1;
  for (i = 0; i < FILE_COUNT; ++i) {
    inputs[i].name = argv[i+1];
    inputs[i].expected = expected[i];
  }
  if (public_main(argc, argv) != 0 || invalid || current != -1 ||
      next_input != FILE_COUNT) return 1;
  for (i = 0; i < FILE_COUNT; ++i)
    if (inputs[i].bytes != expected[i] || !inputs[i].saw_eof || !inputs[i].closed)
      return 1;
  return printf("Application bytes %zu %zu %zu. EOF and close on each. " BOUNDARY "\n",
                inputs[EXPECTED_PIN].bytes, inputs[CLAIM_FILE].bytes,
                inputs[PROOF_FILE].bytes) < 0 || fflush(stdout) != 0;
}
