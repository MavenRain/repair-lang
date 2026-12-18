#include "proof/bundle.h"
#include <stdio.h>
#include <stdlib.h>

int same_data(View a, View b) {
  return a.n == b.n && (!a.n || !memcmp(a.p, b.p, a.n));
}

int matches(FileData f, const char *s) {
  return same_data(f.body, bytes_of(s));
}

/* Read once. The parser and commitment use the same immutable slice.
   This table is only accessed with local names from the closed schema. */
int file_data(Bundle *b, const char *dir, const char *name, size_t cap, FileData *out) {
  Buffer data = {0};
  const Buffer *tape = &b->rec->b.t->tape;
  Sha256 sha;
  char key[240];
  int n = snprintf(key, sizeof key, "%s%s%s", dir, *dir ? "/" : "", name);
  if (n < 0 || (size_t)n >= sizeof key || !bound_in(b->root, key, cap, &data)) return 0;
  if (!remember(b->rec, key, (View){data.p, data.n})) {
    free(data.p);
    return 0;
  }
  out->body = (View){tape->p + (tape->n - data.n), data.n};
  free(data.p);
  sha_init(&sha);
  if (!sha_update(&sha, out->body.p, out->body.n)) return 0;
  sha_finish(&sha, &out->key);
  return 1;
}

static int stream(Bundle *b, const char *dir, const char *stem, const char *suffix,
                  size_t cap, FileData *out) {
  char name[64];
  int n = snprintf(name, sizeof name, "%s.%s", stem, suffix);
  return n > 0 && (size_t)n < sizeof name && file_data(b, dir, name, cap, out);
}

int command_data(Bundle *b, const char *dir, const char *name, View input, unsigned status,
                 Invocation *cmd) {
  StoreHash key;
  char header[384];
  int n;
  Cursor body;
  if (!stream(b, dir, name, "run", 65536, &cmd->record) ||
      !stream(b, dir, name, "stdout", 1048576, &cmd->output) ||
      !stream(b, dir, name, "stderr", 262144, &cmd->error) ||
      !m1_hash((M1Bytes){input.p, input.n}, &key)) return 0;
  n = snprintf(header, sizeof header, "exit %u\nstdin %s\nstdout %s\nstderr %s\ncwd ",
               status, key.tag, cmd->output.key.tag, cmd->error.key.tag);
  body = cursor_of(cmd->record);
  return n > 0 && (size_t)n < sizeof header && skip(&body, header) && body.n > 5 &&
         !memchr(body.p, 0, body.n) && command_kind(body, name);
}

static int word32(Cursor *c, uint32_t *x) {
  uint64_t v;
  if (!decimal(c, &v) || v > UINT32_MAX) return 0;
  *x = (uint32_t)v;
  return 1;
}

/* Read the three fixed requirements from the frozen law. There is
   no answer table, operator or source offset in this decoder. */
int pair_readings(Pass *p, FileData claim) {
  Cursor c = cursor_of(p->specification), table = cursor_of(claim);
  const char *head = "def lawBounded : Path (Prod LOutcome (Prod LOutcome LOutcome)) ";
  unsigned i;
  while (c.n && !skip(&c, head)) {
    const unsigned char *end = memchr(c.p, '\n', c.n);
    if (!end) return 0;
    c.n -= (size_t)(end - c.p)+1;
    c.p = end+1;
  }
  for (i = 0; i < CHECKS; ++i) {
    LawPoint *a = p->point+i;
    if (!skip(&c, i < 2 ? "(pair (boundAt " : "(boundAt ") ||
        !word32(&c, &a->left) || !skip(&c, " ") || !word32(&c, &a->right) ||
        !skip(&c, i < 2 ? ") " : "))) ")) return 0;
  }
  for (i = 0; i < CHECKS; ++i) {
    LawPoint *a = p->point+i;
    uint32_t l, r, expected;
    if (!skip(&c, i < 2 ? "(pair (lOk (lWord " : "(lOk (lWord ") ||
        !word32(&c, &a->required) || !skip(&c, i < 2 ? ")) " : ")))) := refl\n") ||
        !word32(&table, &l) || !skip(&table, ",") || !word32(&table, &r) ||
        !skip(&table, "\t") || !word32(&table, &expected) || !skip(&table, "\n") ||
        l != a->left || r != a->right || expected != a->required) return 0;
  }
  return !table.n;
}

/* The external checker owns these diagnostics. Only the frozen driver
   format is accepted. No run failure is converted to a counterexample. */
int proof_status(const Invocation *cmd, int pass) {
  Cursor v = cursor_of(pass ? cmd->output : cmd->error);
  uint64_t parsed, typed;
  if ((pass ? cmd->error : cmd->output).body.n ||
      (!pass && !skip(&v, "prove: proof check failed\n")) ||
      !skip(&v, "{\"schema\":\"errand-check-v1\",\"ok\":") ||
      !skip(&v, pass ? "true" : "false") || !skip(&v, ",\"counts\":{\"parsed\":") ||
      !decimal(&v, &parsed) || !skip(&v, ",\"typed\":") || !decimal(&v, &typed) ||
      !typed || typed > parsed || !skip(&v, ",\"laws\":0,\"domain\":{\"defs\":91,\"laws\":0}},\"entries\":[],\"diagnostics\":[")) return 0;
  if (pass) return typed == parsed && skip(&v, "]}\n") && !v.n;
  if (typed < parsed && skip(&v, "{\"code\":\"PATH_END\",\"def\":\"lawBounded\",\"line\":")) {
    uint64_t line;
    const unsigned char *end;
    View message;
    if (!decimal(&v, &line) || !line || !skip(&v, ",\"col\":1,\"message\":\"")) return 0;
    end = memchr(v.p, '"', v.n);
    if (!end || end == v.p) return 0;
    message = (View){v.p, (size_t)(end - v.p)};
    if (memchr(message.p, '\n', message.n) || memchr(message.p, 0, message.n)) return 0;
    return consume(&v, message) &&
      skip(&v, "\",\"hint\":\"Update the path body so its endpoints at i0 and i1 normalize to the declared type.\"}]}\n\n") &&
      skip(&v, "langc: PATH_END: lawBounded: ") && consume(&v, message) &&
      skip(&v, "\n\n") && !v.n;
  }
  return 0;
}
