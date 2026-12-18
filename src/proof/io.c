/* Bounded regular files. A failed publication cannot replace a prior one
   and leaves no partial file. */
#include "proof/proof.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

int file_in(char *out, size_t cap, const char *dir, const char *name) {
  int n;
  if (!out || !dir || !name || !cap) return 0;
  n = snprintf(out, cap, "%s/%s", dir, name);
  return n >= 0 && (size_t)n < cap;
}

int bound_in(const char *dir, const char *name, size_t cap, Buffer *out) {
  char path[4096];
  return file_in(path, sizeof path, dir, name) && read_bound(path, cap, out);
}

int write_new(const char *path, View data) {
  int fd;
  size_t off = 0;
  if (!path || !data.p || !data.n || data.n > 67108864u) return 0;
  fd = open(path, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600);
  if (fd < 0) return 0;
  while (off < data.n) {
    ssize_t n = write(fd, data.p+off, data.n-off);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    off += (size_t)n;
  }
  if (close(fd) == 0 && off == data.n) return 1;
  (void)unlink(path);
  return 0;
}

int write_in(const char *dir, const char *name, View data) {
  char path[4096];
  return file_in(path, sizeof path, dir, name) && write_new(path, data);
}
