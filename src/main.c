#include "driver.h"
#include "roles/compiler.h"
#include <string.h>

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "targets"))
    return roles_command(argc - 2, argv + 2, stdout, stderr);
  return langc_run(argc, argv, stdout, stderr);
}
