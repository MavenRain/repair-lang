/* Compare the real evaluator, a checked C calculation and the exported
   Wasm calls on exactly the same input lines. One machine per module. */
#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"

#include <stdio.h>
#include <string.h>

typedef struct {
  Machine *m;
  FILE *calls;
  FILE *eval;
  FILE *want;
  size_t count;
} Grid;

static int sample(Grid *g, const char *name, unsigned arity, uint64_t x, uint64_t y, uint64_t z, uint64_t want) {
  uint64_t words[3];
  char text[3][32];
  char *args[3];
  unsigned i;
  words[0] = x;
  words[1] = y;
  words[2] = z;
  if (arity > 3u || fputs(name, g->calls) == EOF)
    return 0;
  for (i = 0; i < arity; i++) {
    int n = snprintf(text[i], sizeof text[i], "%llu", (unsigned long long)words[i]);
    if (n < 0 || (size_t)n >= sizeof text[i] || fprintf(g->calls, " %s", text[i]) < 0)
      return 0;
    args[i] = text[i];
  }
  if (fputc('\n', g->calls) == EOF || fprintf(g->want, "%llu\n", (unsigned long long)want) < 0)
    return 0;
  if (eval_command(g->m, name, args, (int)arity, g->eval, stderr) != 0)
    return 0;
  g->count++;
  return 1;
}

static int unary(Grid *g, uint64_t x) {
  return sample(g, "keep", 1, x, 0, 0, x) &&
         sample(g, "predecessor", 1, x, 0, 0, x == 0 ? 0 : x - 1u) &&
         sample(g, "halve", 1, x, 0, 0, x / 2u) &&
         sample(g, "parity", 1, x, 0, 0, x % 2u) &&
         sample(g, "eight", 1, x, 0, 0, x < 8u ? 0 : x - 8u) &&
         sample(g, "bounded", 1, x, 0, 0, x == UINT64_MAX ? x : x + 1u) &&
         sample(g, "doubled", 1, x, 0, 0, x > UINT64_MAX / 2u ? x : x * 2u);
}

static int pairs(Grid *g, uint64_t x, uint64_t y) {
  return sample(g, "subtract", 2, x, y, 0, x < y ? 0 : x - y) &&
         sample(g, "cheaper", 2, x, y, 0, x <= y) &&
         sample(g, "same", 2, x, y, 0, x == y) &&
         sample(g, "choose", 3, 0, x, y, y) &&
         sample(g, "choose", 3, 1, x, y, x) &&
         sample(g, "quotientOr", 3, x, y, 37, y == 0 ? 37 : x / y) &&
         sample(g, "remainderOr", 3, x, y, 43, y == 0 ? 43 : x % y);
}

static uint64_t sum_or(uint64_t x, uint64_t y, uint64_t fallback) {
  return x <= UINT64_MAX - y ? x + y : fallback;
}

static uint64_t product_or(uint64_t x, uint64_t y, uint64_t fallback) {
  return y == 0 || x <= UINT64_MAX / y ? x * y : fallback;
}

static int arithmetic(Grid *g, uint64_t x, uint64_t y) {
  uint64_t both = y == 0 ? 42 : sum_or(x / y, x % y, 7);
  return sample(g, "addOr", 3, x, y, 73, sum_or(x, y, 73)) &&
         sample(g, "mulOr", 3, x, y, 97, product_or(x, y, 97)) &&
         sample(g, "mixed", 2, x, y, 0, both) &&
         sample(g, "chooseSafe", 3, 0, x, y, product_or(x, y, 1)) &&
         sample(g, "chooseSafe", 3, 1, x, y, sum_or(x, y, 0));
}

typedef enum { WORDS, CHECKED, CELLS } Suite;

static int cell_samples(Grid *g, const uint64_t *words, size_t count) {
  size_t i, j;
  if (!sample(g, "treeByte", 0, 0, 0, 0, 255))
    return 0;
  for (i = 0; i < count; i++) {
    uint64_t x = words[i];
    if (!sample(g, "readCell", 2, 0, x, 0, x) ||
        !sample(g, "readCell", 2, 1, x, 0, x))
      return 0;
    for (j = 0; j < count; j++) {
      uint64_t y = words[j];
      if (!sample(g, "addCell", 3, x, y, 73, sum_or(x, y, 73)) ||
          !sample(g, "divCell", 3, x, y, 41, y == 0 ? 41 : x / y))
        return 0;
    }
  }
  return 1;
}

static int samples(Grid *g, Suite suite) {
  static const uint64_t words[] = {
    0, 1, 2, 3, 4, 7, 8, 9, 23, 42, 100, 127, 128, 255, 256, 65535, 65536,
    2147483647u, 2147483648u, 4294967295u, 4294967296ull, 4294967297ull,
    9223372036854775807ull, 9223372036854775808ull, 9223372036854775809ull,
    UINT64_MAX - 2u, UINT64_MAX - 1u, UINT64_MAX
  };
  size_t i, j;
  int checked = suite == CHECKED;
  if (suite == CELLS)
    return cell_samples(g, words, sizeof words / sizeof words[0]);
  if (!sample(g, checked ? "last" : "largest", 0, 0, 0, 0, UINT64_MAX) ||
      !sample(g, checked ? "highBit" : "product", 0, 0, 0, 0, checked ? 9223372036854775808ull : UINT64_MAX))
    return 0;
  for (i = 0; i < sizeof words / sizeof words[0]; i++) {
    if (!(checked ? sample(g, "zeroBy", 1, words[i], 0, 0, 0) : unary(g, words[i])))
      return 0;
    for (j = 0; j < sizeof words / sizeof words[0]; j++) {
      if (!(checked ? arithmetic(g, words[i], words[j]) : pairs(g, words[i], words[j])))
        return 0;
    }
  }
  return 1;
}

static FILE *open_output(const char *base, const char *suffix) {
  char path[128];
  int n = snprintf(path, sizeof path, "build/%s.%s", base, suffix);
  if (n < 0 || (size_t)n >= sizeof path)
    return NULL;
  return fopen(path, "wb");
}

static int gather(const char *file, const char *base, Suite suite) {
  Arena arena;
  Machine m;
  DeclList decls = {0};
  Diag diag;
  IrProgram prog;
  WasmModule image;
  Grid g = {0};
  FILE *src = fopen(file, "rb");
  char *text;
  size_t len;
  int ok = 0;
  if (src == NULL)
    return 0;
  arena_init(&arena, (size_t)1 << 30);
  diag_init(&diag);
  text = arena_alloc(&arena, SOURCE_MAX_BYTES + 1u);
  len = text == NULL ? 0 : fread(text, 1, SOURCE_MAX_BYTES + 1u, src);
  if (text != NULL && !ferror(src) && len <= SOURCE_MAX_BYTES &&
      front_load(&arena, file, text, len, &decls, &diag) &&
      check_program(&arena, &decls, &m, &diag) && lower_program(&m, &prog) &&
      target_encode(&prog, &image)) {
    g.m = &m;
    g.calls = open_output(base, "calls");
    g.eval = open_output(base, "eval");
    g.want = open_output(base, "want");
    ok = g.calls != NULL && g.eval != NULL && g.want != NULL && samples(&g, suite);
    if (g.calls != NULL && fclose(g.calls) != 0) ok = 0;
    if (g.eval != NULL && fclose(g.eval) != 0) ok = 0;
    if (g.want != NULL && fclose(g.want) != 0) ok = 0;
    if (ok) {
      printf("%s checked %zu calls, %u exports, %zu bytes, max %u locals, %u operands, %u controls, %u instructions\n",
             base, g.count, image.bounds.functions, image.size, image.bounds.max_locals,
             image.bounds.max_stack, image.bounds.max_control, image.bounds.max_steps);
    }
    target_release(&image);
  }
  if (diag.set) diag_print(&diag, stderr);
  arena_release(&arena);
  return fclose(src) == 0 && ok && !diag.set;
}

int main(void) {
  return gather("test/s2/word.lang", "word", WORDS) &&
         gather("test/s2/checked-ops.lang", "ops", CHECKED) &&
         gather("test/s3/scalar.lang", "cells", CELLS) ? 0 : 1;
}
