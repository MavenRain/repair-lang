#include "m2/locate.h"
#include <stdio.h>

static unsigned char input[M2_WIRE + 1];
static char output[M2_REPORT];

int main(int argc, char **argv) {
  M2Buffer out = {output, 0, sizeof output};
  M1Bytes in = {input, 0};
  M2Status status;
  if (argc != 2) return 2;
  in.len = fread(input, 1, sizeof input, stdin);
  if (ferror(stdin)) status = M2_TOOL;
  else if (!feof(stdin)) status = M2_LIMIT;
  else status = m2_request(argv[1], in, &out);
  if (status == M2_OK)
    return (fwrite(out.data, 1, out.len, stdout) != out.len || fflush(stdout)) ? 2 : 0;
  if (fprintf(stderr, "m2: %s, obligation open\n", m2_status(status)) < 0) return 2;
  return status == M2_TOOL ? 2 : 1;
}
