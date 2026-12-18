/* The public verifier links this bounded reader without any writer. */
#include "proof/proof.h"
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

int read_bound(const char *path, size_t cap, Buffer *out) {
  struct stat st;
  unsigned char *p = NULL, extra;
  size_t n = 0, off = 0;
  int fd, ok = 0;
  if (!path || !out || cap > 67108864u) return 0;
  fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) return 0;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
      (uint64_t)st.st_size <= cap) {
    n = (size_t)st.st_size;
    p = malloc(n+1);
    if (p) {
      while (off < n) {
        ssize_t got = read(fd, p+off, n-off);
        if (got <= 0) break;
        off += (size_t)got;
      }
      ok = off == n && read(fd, &extra, 1) == 0;
      p[n] = 0;
    }
  }
  if (close(fd) != 0 || !ok) {
    free(p);
    return 0;
  }
  out->p = p;
  out->n = n;
  return 1;
}
