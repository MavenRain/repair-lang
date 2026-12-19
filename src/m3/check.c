/* Use the ordinary guest front end. No privileged constructor, extension
   to the domain, target code execution or proof issuance is available. */
#include "m3/internal.h"
#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"
#include <string.h>

#define domain_source mining_source
#define domain_source_len mining_source_len
#include "mine.inc"
#undef domain_source_len
#undef domain_source

static M3Status check(Arena *arena, Diag *diag, M1Bytes rules, M1Bytes selected) {
  Machine machine;
  DeclList declarations = {0};
  IrProgram program;
  WasmModule image;
  char *src;
  size_t length;
  if (mining_source_len > SOURCE_MAX_BYTES ||
      rules.len > SOURCE_MAX_BYTES - mining_source_len ||
      selected.len > SOURCE_MAX_BYTES - mining_source_len - rules.len) return M3_BUDGET;
  length = mining_source_len + rules.len + selected.len;
  src = arena_alloc(arena, length + 1);
  if (!src) return M3_BUDGET;
  memcpy(src, mining_source, mining_source_len);
  memcpy(src + mining_source_len, rules.data, rules.len);
  if (selected.len) memcpy(src + mining_source_len + rules.len, selected.data, selected.len);
  src[length] = 0;
  if (!front_load(arena, "mined", src, length, &declarations, diag) ||
      !check_program(arena, &declarations, &machine, diag) ||
      !lower_program(&machine, &program) || !target_encode(&program, &image))
    return M3_BINDING;
  target_release(&image);
  return M3_OK;
}

M3Status m3_check(M1Bytes rules, M1Bytes selected) {
  Arena arena;
  Diag diag;
  M3Status status;
  arena_init(&arena, (size_t)1u << 29);
  diag_init(&diag);
  status = check(&arena, &diag, rules, selected);
  if (diag.set) {
    diag_print(&diag, stderr);
    if (strstr(diag.code, "DEPTH") || strstr(diag.code, "FUEL") ||
        strstr(diag.code, "OOM") || strstr(diag.code, "LIMIT")) status = M3_BUDGET;
    else status = M3_BINDING;
  }
  arena_release(&arena);
  return status;
}
