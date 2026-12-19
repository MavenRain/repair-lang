#include "m5/experiment.h"

int main(int argc, char **argv) {
  static Report out;
  char *input[3];
  M5Status rc;
  if (argc != 2 && argc != 3) return deliver(M5_BAD, &out);
  rc = receive(input, !strcmp(argv[1], "read") ? 3 : 2);
  if (rc == M5_OK) rc = experiment(argv[1], argc == 3 ? argv[2] : NULL, input, &out);
  return deliver(rc, &out);
}
