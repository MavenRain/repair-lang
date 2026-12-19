#include "m3/mine.h"
#include <stdio.h>

static unsigned char input[2*M3_PACKET+1], result[M3_OUTPUT];

int main(int argc, char **argv) {
  M3Status s;
  M1Bytes in;
  M3Buffer out = {result, 0, sizeof result};
  if (argc != 2) return 2;
  in.data = input;
  in.len = fread(input, 1, sizeof input, stdin);
  if (ferror(stdin)) s = M3_TOOL;
  else if (in.len == sizeof input || !feof(stdin)) s = M3_BUDGET;
  else s = m3_dispatch(argv[1], in, &out);
  if (s == M3_OK && (fwrite(out.data, 1, out.len, stdout) != out.len ||
                     fflush(stdout) || ferror(stdout))) s = M3_TOOL;
  if (s == M3_OK) return 0;
  fprintf(stderr, "unresolved %s\n", m3_status(s));
  return 1;
}
