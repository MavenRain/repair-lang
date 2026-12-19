#include "m5/audit.h"

/* No line in these records may create a duty without review. In
   particular a quotation, proposal or example is never an approval. */
static const char *literal(const char *body) {
  size_t i, n = strlen(body), lines = 0;
  if (!n) return "empty";
  if (n > 8192) return "bytes";
  for (i = 0; i < n; ++i) {
    unsigned ch = (unsigned char)body[i];
    if (!i || body[i - 1] == '\n') ++lines;
    if (ch > 126 || (ch < 32 && ch != '\n' && ch != '\t')) return "encoding";
  }
  if (lines > 64) return "lines";
  /* Necessary spellings for the four M4 demand forms. A hit would
     require full M4 intake and a new review before synthesis. */
  return strstr(body, "Example: bounded(") || strstr(body, "Test: assert_eq!(bounded(") ||
         strstr(body, "Invariant: bounded(") || strstr(body, "Preserve: bounded(") ?
         "review" : "no-demand";
}

static int any(const char *s, const char *const *terms) {
  for (; *terms; ++terms) if (strstr(s, *terms)) return 1;
  return 0;
}

static const char *const patches[] = {
  "diff --git ", "--- a/", "+++ b/", "@@ -", "~~~diff", "\x60\x60\x60" "diff",
  "\x60\x60\x60" "patch", "\x60\x60\x60" "suggestion", NULL
};
static const char *const proposals[] = {
  "# Fix", "# Proposed", "# Suggest", "# Solution", "Proposed fix", "Suggested fix",
  "Proposed code", "Solution:", "Fix:", "## What could be done", "## Recommendation",
  "## Proposed change", "## Remediation", "correct formula", "## Implementation", NULL
};
static const char *const quotations[] = {
  "\x60\x60\x60", "~~~", "\n> ", "\n    ", NULL
};
static const char *const examples[] = {
  "Example:", "## Example", "## Repro", "## Evidence", "## How to reproduce",
  "## Steps to reproduce", "Test:", "assert_eq!", NULL
};

/* The path-only diagnostic retains no code, surrounding text or line
   recommendation. Truncate at any proposal or patch marker and skip
   quotations. Ranking uses the first occurrence of each tracked path. */
static int path_byte(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
    (c >= '0' && c <= '9') || c == '-' || c == '/' || c == '_';
}

static M5Status citations(const Case *r, const char *body, Report *out) {
  const char *p = body;
  size_t fence = 0;
  char marker = 0;
  size_t n = strlen(body);
  char line[65537];
  if (!r->distinct && !r->recent) return M5_OK;
  if (n >= sizeof line) return M5_LIMIT;
  while (*p) {
    size_t width = strcspn(p, "\n"), i = 0, run = 0;
    const char *s;
    memcpy(line, p, width);
    line[width] = 0;
    if (width && p[width] && line[width - 1] == '\r') line[width - 1] = 0;
    while (line[i] == ' ') ++i;
    s = line + i;
    if (any(s, proposals) || any(s, patches)) break;
    if (i < 4 && (*s == 96 || *s == '~')) while (s[run] == *s) ++run;
    if (fence) {
      if (marker == *s && run >= fence && !s[run + strspn(s + run, " \t")]) fence = 0;
    } else if (run >= 3) {
      fence = run;
      marker = *s;
    } else if (i < 4 && *s != '>' && *s != '\t') {
      while ((s = strstr(s, "crates/")) != NULL) {
        size_t length = 7;
        M5Status status;
        while (path_byte((unsigned char)s[length])) ++length;
        if (length < 157 && length > 7 && !strncmp(s + length, ".rs", 3) &&
            (s == line || (!path_byte((unsigned char)s[-1]) && s[-1] != '.')) &&
            !path_byte((unsigned char)s[length + 3]) && s[length - 1] != '/') {
          status = append_line(out, "%u\t%s\t%zu\t%.*s\n", r->issue, r->base.oid,
            (size_t)(p - body) + (size_t)(s - line), (int)length + 3, s);
          if (status != M5_OK) return status;
        }
        s += length;
      }
    }
    p += width;
    if (*p) ++p;
  }
  return M5_OK;
}

M5Status project_issue(const Case *r, const char *body, const char *mode, Report *out) {
  StoreHash hash;
  if (!strcmp(mode, "ledger") || !strcmp(mode, "bases") || !strcmp(mode, "pool"))
    return M5_OK;
  if (!strcmp(mode, "references")) return citations(r, body, out);
  if (!digest(body, strlen(body), &hash)) return M5_TOOL;
  if (!strcmp(mode, "catalog")) {
    const char *label = r->link == OPENING ? "opening" : r->link == GROUP ? "group" : "single";
    return append_line(out,
      "%u\t%u\t%d\t%d\t%d\t%s\t%s\t%u\t%u\t%u\t%s\t%s\t%zu\t%s\t%d\t%d\t%d\t%d\n",
      r->issue, r->rank, r->distinct, r->recent, r->linked, label, r->base.oid,
      r->opened, r->edited, r->closed, r->title.tag + 7, hash.tag + 7, strlen(body),
      literal(body), any(body, patches), any(body, proposals), any(body, quotations),
      any(body, examples));
  }
  return M5_BAD;
}
