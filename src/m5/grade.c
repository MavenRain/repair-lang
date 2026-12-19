/* Label-only executable. Neither the intake nor the enumerator
   links to this file. No predicted location can be changed here. */
#include "m5/grade.h"

int main(int argc, char **argv) {
  static Census c;
  static Report out;
  sqlite3 *db = NULL;
  char *input[3];
  M5Status rc;
  if (argc != 2) return deliver(M5_BAD, &out);
  rc = receive(input, 3);
  if (rc == M5_OK && sqlite3_open(":memory:", &db) != SQLITE_OK) rc = M5_TOOL;
  if (rc == M5_OK) rc = census(db, input[0], &c);
  if (rc == M5_OK) {
    if (!strcmp(argv[1], "files")) rc = file_scores(db, &c, input[1], input[2], &out);
    else if (!strcmp(argv[1], "shapes")) rc = shape_scores(db, &c, input[1], input[2], &out);
    else if (!strcmp(argv[1], "cohorts")) rc = summarize_scores(&c, input[1], input[2], &out);
    else if (!strcmp(argv[1], "pairs")) rc = graded_pairs(&c, input[1], input[2], &out);
    else if (!strcmp(argv[1], "overlap")) rc = issue_overlap(db, &c, input[1], input[2], &out);
    else if (!strcmp(argv[1], "strata") || !strcmp(argv[1], "rows"))
      rc = disclosures(&c, input[1], input[2], !strcmp(argv[1], "rows"), &out);
    else rc = M5_BAD;
  }
  if (db && sqlite3_close(db) != SQLITE_OK) rc = M5_TOOL;
  return deliver(rc, &out);
}
