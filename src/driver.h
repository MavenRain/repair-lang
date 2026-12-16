#ifndef REPAIR_DRIVER_H
#define REPAIR_DRIVER_H

#include <stdio.h>

/* A fresh arena, checker and certified target for each command. */
int langc_run(int argc, char **argv, FILE *out, FILE *err);

#endif
