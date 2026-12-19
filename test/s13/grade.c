#include "m5/grade.h"

static int exact_fields(void) {
  char ok[] = "a\tb\n", short_row[] = "a\n", extra[] = "a\tb\tc\n";
  char empty[] = "\tb\n", partial[] = "a\tb";
  char *rows = ok, *f[2];
  if (!m5_columns(&rows, f, 2) || !rows || *rows || strcmp(f[0], "a") || strcmp(f[1], "b"))
    return 0;
  rows = short_row;
  if (m5_columns(&rows, f, 2)) return 0;
  rows = extra;
  if (m5_columns(&rows, f, 2)) return 0;
  rows = empty;
  if (m5_columns(&rows, f, 2)) return 0;
  rows = partial;
  return !m5_columns(&rows, f, 2);
}

static int exact_citations(void) {
  static const char body[] =
    "~~~~rust\n~~~\ncrates/short.rs\n~~~~ info\ncrates/text.rs\n"
    "    ~~~~\ncrates/indented.rs\n\x60\x60\x60\x60\ncrates/other.rs\n"
    "   ~~~~~ \t\n> crates/quote.rs\n"
    "See vendor/crates/v.rs and mycrates/m.rs\n"
    "Example: crates/site.rs\n"
    "Proposed code:\ncrates/answer.rs\n";
  static Report result;
  Case r = {0};
  const char *at = strstr(body, "crates/site.rs");
  char expected[128];
  int length;
  r.issue = 1;
  r.distinct = 1;
  if (!at || !object_id(&r.base, "1111111111111111111111111111111111111111")) return 0;
  length = snprintf(expected, sizeof expected, "1\t%s\t%zu\tcrates/site.rs\n",
                    r.base.oid, (size_t)(at - body));
  return length > 0 && (size_t)length < sizeof expected &&
         project_issue(&r, body, "references", &result) == M5_OK &&
         result.size == (size_t)length && !memcmp(result.data, expected, result.size);
}

static int capped_citations(void) {
  static char body[65538];
  static Report result;
  Case r = {0};
  r.issue = 1;
  r.distinct = 1;
  if (!object_id(&r.base, "1111111111111111111111111111111111111111")) return 0;
  memset(body, 'a', 65536);
  if (project_issue(&r, body, "references", &result) != M5_OK || result.size) return 0;
  body[65536] = 'a';
  if (project_issue(&r, body, "references", &result) != M5_LIMIT || result.size) return 0;
  r.distinct = 0;
  return project_issue(&r, body, "references", &result) == M5_OK && !result.size;
}

static int quoted_lines(void) {
  const char *body = " sample long line \r\n  123456789012345\n+  0123456789012345\n"
                     "\tbefore the change  \nold text only in a sentence\n";
  char diff[] = "diff --git a/x b/x\n--- a/a-long-name-here\n+++ b/a-long-name-here\n"
                "@@ -1,2 +1,4 @@\n-before the change\n-sample long line\n"
                "+123456789012345\n+0123456789012345\n+old text only in\n"
                "+++ text in a hunk\n";
  char short_diff[] = "diff --git a/x b/x\n@@ -0,0 +1 @@\n+bad";
  char no_header[] = "@@ -0,0 +1 @@\n+bad\n", empty[] = "";
  LineMatches m;
  return quoted_change(body, diff, &m) == M5_OK &&
    m.minus.total == 2 && m.minus.shared == 2 && m.minus.first == 4 &&
    m.plus.total == 3 && m.plus.shared == 1 && m.plus.first == 3 &&
    quoted_change(body, short_diff, &m) == M5_BAD &&
    quoted_change(body, no_header, &m) == M5_BAD &&
    quoted_change(body, empty, &m) == M5_OK &&
    m.minus.total == 0 && m.plus.total == 0;
}

int main(void) {
  static Census cases;
  static Report output;
  char foreign[] = "1\tabc\t1\n", blank[] = "";
  unsigned counts[HISTORY_COLUMNS] = {0};
  if (!exact_fields()) return 1;
  if (file_scores(NULL, &cases, foreign, blank, &output) != M5_STALE ||
      shape_scores(NULL, &cases, foreign, blank, &output) != M5_STALE) return 2;
  if (summarize_scores(&cases, foreign, blank, &output) != M5_STALE ||
      summarize_scores(&cases, blank, foreign, &output) != M5_STALE) return 3;
  if (!count_history("01248f00", 2, counts) ||
      counts[ROWS_HELD] != 2 || counts[NOT_REACHABLE] != 2 ||
      counts[COMMITTED_LATE] != 2 || counts[CLOSED_LATE] != 2 ||
      counts[ROWS_KEPT] != 3 || counts[UNIQUE_CHANGES] != 2 ||
      count_history("g", 0, counts) || count_history("1", 1, counts) ||
      count_history("0", 0, counts)) return 4;
  if (disclosures(&cases, foreign, blank, 0, &output) != M5_STALE ||
      disclosures(&cases, blank, foreign, 1, &output) != M5_STALE) return 5;
  if (!exact_citations()) return 6;
  if (!quoted_lines()) return 7;
  if (graded_pairs(&cases, foreign, blank, &output) != M5_STALE ||
      issue_overlap(NULL, &cases, foreign, blank, &output) != M5_STALE) return 8;
  if (!capped_citations()) return 9;
  return output.size ? 10 : 0;
}
