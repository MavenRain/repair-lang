/* This is the only bridge from intake to the blinded experiment.
   It has no candidate, evaluation test or reference-patch input. */
#include "m5/walk.h"

static M5Status support(char *rules, Report *out) {
  unsigned char voted[ORDERS][96] = {{0}};
  CommitId ids[96];
  unsigned n = 0, files = 0, parsed = 0, refused = 0, shapes = 0, exact = 0;
  M5Status rc;
  if (!pinned(rules, "645d3e853cf0bf5baaa677c399df55fdb8c26cb1bffdc602d007603f1e15497e"))
    return M5_STALE;
  while (rules && *rules) {
    char *line = take(&rules, '\n'), *kind = take(&line, '\t'), *commit = take(&line, '\t');
    char *path = take(&line, '\t');
    if (!commit || !path || !line || !strcmp(path, WALK_FILE)) return M5_BAD;
    if (!strcmp(kind, "input")) ++files;
    else if (!strcmp(kind, "parsed")) ++parsed;
    else if (!strcmp(kind, "skipped")) ++refused;
    else if (!strcmp(kind, "shape")) ++shapes;
    else if (!strcmp(kind, "m3")) ++exact;
    else if (!strcmp(kind, "production")) {
      unsigned k;
      M3Op op;
      if (!take(&line, '\t') || !take(&line, '\t') || !token_op(take(&line, '\t'), &op))
        return M5_BAD;
      for (k = 0; k < n && strcmp(ids[k].oid, commit); ++k) {}
      if (k == 96) return M5_LIMIT;
      if (k == n && !object_id(&ids[n++], commit)) return M5_BAD;
      voted[op][k] = 1;
    } else return M5_BAD;
  }
  if (parsed + refused != files) return M5_BAD;
  rc = append_line(out, "votes");
  if (rc == M5_OK) {
    unsigned i, j;
    for (i = 0; i < ORDERS; ++i) {
      unsigned total = 0;
      for (j = 0; j < n; ++j) total += voted[i][j];
      rc = append_line(out, " %u", total);
      if (rc != M5_OK) return rc;
    }
    rc = append_line(out, "\nhistory pairs %u parsed %u excluded %u shapes %u exact %u\n",
                     files, parsed, refused, shapes, exact);
  }
  return rc;
}

/* A site digest commits to the order, offsets and resolved blob ids of
   the file references. No location is inferred from a withheld change. */
static M5Status locations(const char *lines, const char *id, const char *base,
                          unsigned *count, StoreHash *hash) {
  char prefix[96];
  int n = snprintf(prefix, sizeof prefix, "path\t%s\t%s\t", id, base);
  Sha256 h;
  *count = 0;
  if (n <= 0 || (size_t)n >= sizeof prefix) return M5_BAD;
  sha_init(&h);
  while (*lines) {
    const char *end = strchr(lines, '\n');
    if (!end) return M5_BAD;
    if (!strncmp(lines, prefix, (size_t)n)) {
      if (!*count && !strcmp(id, "1909")) {
        const char *lead = "2641\t1\t" WALK_BLOB "\t" WALK_FILE "\n";
        if (strcmp(base, WALK_REV) || strncmp(lines + n, lead, strlen(lead))) return M5_STALE;
      }
      ++*count;
      if (!sha_update(&h, lines, (size_t)(end - lines) + 1)) return M5_TOOL;
    }
    lines = end + 1;
  }
  sha_finish(&h, hash);
  return M5_OK;
}

static M5Status release(char *catalog, const char *paths, Report *out) {
  unsigned active = 0, reviewed = 0;
  if (!pinned(catalog, "0df33d7481ef9687c8c5eac97d8995baef50ecd3bb85d11f588f178b9bfebbae") ||
      !pinned(paths, "5421bf1a19c7a194221c0c6a8a085091f24450c15f0f0c03c9656aa5aa9c02c1"))
    return M5_STALE;
  while (catalog && *catalog) {
    char *line = take(&catalog, '\n'), *c[18];
    unsigned k, count;
    int reviewed_case;
    M5Status rc;
    StoreHash hash;
    for (k = 0; k < 18; ++k) if (!(c[k] = take(&line, '\t'))) return M5_BAD;
    if (line) return M5_BAD;
    if (!strcmp(c[2], "0") && !strcmp(c[3], "0")) continue;
    rc = locations(paths, c[0], c[6], &count, &hash);
    if (rc != M5_OK) return rc;
    reviewed_case = !strcmp(c[0], "1909");
    if (reviewed_case) {
      if (!count || strcmp(c[11], "f0cd793d305bb9087f198aa42ca430e8a8d466d0792f80e359fdf2e46825f6a0"))
        return M5_STALE;
      ++reviewed;
    }
    if (!strcmp(c[13], "review")) return M5_UNSUPPORTED;
    rc = append_line(out, "case %s %s %s %s %s %u %s %s\n", c[0], c[6], c[10], c[11],
                     c[13], count, hash.tag, reviewed_case ? "range" : "open");
    if (rc != M5_OK) return rc;
    ++active;
  }
  return active == M5_TARGETS && reviewed == 1 ? M5_OK : M5_BAD;
}

int main(int argc, char **argv) {
  static Report out;
  char *input[4];
  M5Status rc;
  (void)argv;
  if (argc != 1) return deliver(M5_BAD, &out);
  rc = receive(input, 4);
  if (rc == M5_OK) rc = support(input[2], &out);
  if (rc == M5_OK) {
    Readback r;
    M1Bytes src = {(const unsigned char *)input[3], strlen(input[3])};
    rc = discover(src, &r);
    if (rc == M5_OK && (r.site[0].op != M3_LT || r.site[1].op != M3_LT)) rc = M5_STALE;
    if (rc == M5_OK) rc = describe(&r, &out);
  }
  if (rc == M5_OK) rc = release(input[0], input[1], &out);
  return deliver(rc, &out);
}
