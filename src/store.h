/* Compiler storage boundary. The guest has no SQLite operations. */
#ifndef REPAIR_STORE_H
#define REPAIR_STORE_H

#include "front/base.h"

int read_source(Arena *arena, const char *path, char **out, size_t *len, Diag *diag);
int store_command(int argc, char **argv, FILE *out, FILE *err);

#endif
