#include "m4/spec.h"
#include <stdio.h>

int main(int argc, char **argv) {
  static unsigned char input[M4_WIRE + 1];
  static char output[M4_OUTPUT];
  M2Buffer out = {output, 0, sizeof output};
  M1Bytes in;
  M4Status status;
  if (argc != 2) return 2;
  in.data = input;
  in.len = fread(input, 1, sizeof input, stdin);
  if (ferror(stdin)) return 2;
  status = m4_request(argv[1], in, &out);
  if (status != M4_OK) {
    if (fprintf(stderr, "m4 %s\n", m4_status(status)) < 0 || fflush(stderr)) return 2;
    return status == M4_TOOL ? 2 : 1;
  }
  if (fwrite(out.data, 1, out.len, stdout) != out.len || fflush(stdout)) return 2;
  return 0;
}
