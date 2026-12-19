/* Select a bounded set of modified, ordinary Rust sources. A raw tree
   comparison contains modes and object ids but no source contents. */
#include "m5/wire.h"

enum { PATH_BYTES = 160, FILE_LIMIT = 3 };

static int allowed(const char *p) {
  const char *ok = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/";
  size_t n = strlen(p);
  return n > 10 && n < PATH_BYTES && !strncmp(p, "crates/", 7) && strstr(p, "/src/") &&
         strspn(p, ok) == n - 3 && !strcmp(p + n - 3, ".rs") && !strstr(p, "//") &&
         !strstr(p, "/test") && !strstr(p, "test-") && !strstr(p, "/bench") &&
         strcmp(p, "crates/state-sync/src/consensus.rs");
}

static M5Status select_files(char *list, Report *out) {
  unsigned kept = 0;
  while (list && *list) {
    char *row = take(&list, '\n');
    char *old = take(&row, ' '), *now = take(&row, ' ');
    char *a = take(&row, ' '), *b = take(&row, ' '), *kind = take(&row, '\t');
    CommitId before, after;
    if (!list || !row || !*row || !kind || !now || strcmp(kind, "M") ||
        !object_id(&before, a) || !object_id(&after, b)) return M5_BAD;
    if (!strcmp(old, ":100644") && !strcmp(now, "100644") && allowed(row) &&
        kept < FILE_LIMIT) {
      M5Status rc = append_line(out, "%u %s %s %s\n", ++kept, row, before.oid, after.oid);
      if (rc != M5_OK) return rc;
    }
  }
  return M5_OK;
}

int main(int argc, char **argv) {
  static Report out;
  char *data[1];
  M5Status rc;
  (void)argv;
  if (argc != 1) return deliver(M5_BAD, &out);
  rc = receive(data, 1);
  if (rc == M5_OK) rc = select_files(data[0], &out);
  return deliver(rc, &out);
}
