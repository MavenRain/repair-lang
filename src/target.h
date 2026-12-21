/* The first-order target interface and the checked Wasm image. */
#ifndef LANG_TARGET_H
#define LANG_TARGET_H

#include <stdio.h>

#include "ir.h"
#include "notrap.h"

extern const char target_name[];

/* Writes one `langc abi` line for FN: the name. Returns 1 on success,
   or 0 on a write error. */
int target_abi_line(const IrFunc *fn, FILE *out);

typedef struct {
  unsigned char *bytes;
  size_t size;
  WasmBounds bounds;
} WasmModule;

/* Construct and certify the bytes before opening an output file. */
int target_encode(const IrProgram *prog, WasmModule *out);
int target_encode_checked(const IrProgram *prog, WasmModule *out, int *oom);
void target_release(WasmModule *module);

/* Write a certified Wasm module. Return 0 after a message on ERR. */
int target_write(const IrProgram *prog, FILE *out, FILE *err);

#endif
