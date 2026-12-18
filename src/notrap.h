/* The complete scalar Wasm profile accepted for S2. */
#ifndef REPAIR_NOTRAP_H
#define REPAIR_NOTRAP_H

#include <stddef.h>
#include <stdint.h>

#define WASM_FUNCTIONS_MAX 512u
#define WASM_PARAMS_MAX 16u
#define WASM_LOCALS_MAX 4096u
#define WASM_STACK_MAX 16u
#define WASM_CONTROL_MAX 64u
#define WASM_STEPS_MAX 262144u
#define WASM_BYTES_MAX (8u * 1024u * 1024u)
#define WASM_NAME_MAX 255u

typedef struct {
  uint32_t functions;
  uint32_t max_locals;
  uint32_t max_stack;
  uint32_t max_control;
  uint32_t max_steps;
} WasmBounds;

/* Decode the whole module independently of the emitter or IR. On success
   every call has one frame, no memory, a bounded stack and a finite
   instruction bound. Only unsigned division with a nonzero divisor passes. */
int wasm_certify(const unsigned char *bytes, size_t size, WasmBounds *bounds);

/* Match a private call against the exports of a fully checked module. */
typedef struct {
  const unsigned char *name;
  size_t length;
  uint32_t arity;
} WasmCall;
int wasm_certify_call(const unsigned char *bytes, size_t size, WasmCall call);

#endif
