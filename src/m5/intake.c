#include "m5/audit.h"

int main(int argc, char **argv) {
  static Census c;
  static Report out;
  sqlite3 *db = NULL;
  char *input[4];
  M5Status status;
  int cross = argc == 3 && !strcmp(argv[1], "cross");
  if (!cross && argc != 2) return deliver(M5_BAD, &out);
  status = receive(input, cross ? 2 : 4);
  if (status == M5_OK && sqlite3_open(":memory:", &db) != SQLITE_OK) status = M5_TOOL;
  if (status == M5_OK) status = census(db, input[0], &c);
  if (status == M5_OK)
    status = cross ? crosscheck(db, &c, argv[2], input[1], &out) :
      audit(db, &c, input[1], input[2], input[3], argv[1], &out);
  if (db && sqlite3_close(db) != SQLITE_OK) status = M5_TOOL;
  return deliver(status, &out);
}
