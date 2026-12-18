#include "proof/record.h"
#ifdef S9_LIGERO
#include "ligero/private.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int main(int argc, char **argv) {
  Trace *t = calloc(1, sizeof *t);
  int replay = argc >= 2 && !strcmp(argv[1], "--replay");
  int ok;
  if (replay) {
    argv[1] = argv[0];
    ++argv;
    --argc;
  }
  ok = t && record_trace(t, argc, argv);
  if (ok)
    ok = replay ? replay_record(t, SHA2_512, argv[2]) :
         mkdir(argv[2], 0700) == 0 && issue(t, SHA2_512, argv[2]);
#ifdef S9_LIGERO
  if (ok) ok = ligero_record(t, argv[2], replay);
#endif
  discard_trace(t);
  if (!ok) {
    fprintf(stderr, "Recording refused. " BOUNDARY "\n");
    return 1;
  }
  if (puts(replay ? "Private replay matched, unverified. " BOUNDARY :
                    "Private recording ready, unverified. " BOUNDARY) < 0 ||
      fflush(stdout) != 0) return 2;
  return 0;
}
