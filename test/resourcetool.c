/* Vary the arena limit through the real domain load and a guest law.
   Only one arena is live. An exhausted arena must report a diagnostic. */
#include "front/check.h"
#include "front/front.h"
#include "front/lexer.h"
#include "front/lower.h"

#include <stdio.h>
#include <string.h>

#define BLOCK ((size_t)1u << 16)
#define MAX_BLOCKS 1024u

static const char example[] =
  "def move : (A B : Type 0) -> (e : Equiv A B) -> A -> B := "
  "fun A B e x => transport A B (ua A B e) x\n"
  "law def moveLaw : (A B : Type 0) -> (e : Equiv A B) -> (x : A) -> "
  "Path B (move A B e x) (witness e x) := fun A B e x => refl\n"
  "def addOr : Nat -> Nat -> Nat := fun a b => "
  "option 0 (fun (w : AddFits a b) => natAdd a b w) (addFits a b)\n";

typedef enum { FAILED, EXHAUSTED, ACCEPTED } Decision;

static Decision trial(size_t limit, unsigned padding, uint64_t *fuel) {
  Arena arena;
  DeclList decls = {0};
  Diag diag;
  Machine m;
  IrProgram prog;
  int ok;
  Decision decision;
  diag_init(&diag);
  arena_init(&arena, limit);
  if (padding && arena_alloc(&arena, padding) == NULL) {
    arena_release(&arena);
    return FAILED;
  }
  ok = front_load(&arena, "cost", example, sizeof example - 1u, &decls, &diag)
    && check_program(&arena, &decls, &m, &diag)
    && lower_program(&m, &prog);
  if (ok && !diag.set && prog.func_count == 1u && arena.used_bytes <= limit) {
    decision = ACCEPTED;
    *fuel = m.fuel;
  } else if (!ok && diag.set && diag.code != NULL && strcmp(diag.code, "OOM") == 0) {
    decision = EXHAUSTED;
  } else {
    fprintf(stderr, "unexpected decision at %zu bytes\n", limit);
    if (diag.set)
      diag_print(&diag, stderr);
    decision = FAILED;
  }
  arena_release(&arena);
  return decision;
}

static int metering(void) {
  unsigned blocks, i;
  uint64_t fuel = 0, next = 0;
  for (blocks = 0; blocks <= MAX_BLOCKS; blocks++) {
    Decision d = trial(blocks * BLOCK, 0, &fuel);
    if (d == FAILED)
      return 0;
    if (d == ACCEPTED)
      break;
  }
  if (blocks == 0 || blocks > MAX_BLOCKS)
    return 0;
  printf("arena refused %u budgets before accepting at %zu bytes\n", blocks, blocks * BLOCK);
  for (i = 1; i <= 8u; i++) {
    if (trial(MAX_BLOCKS * BLOCK, i * 16u, &next) != ACCEPTED)
      return 0;
    if (next != fuel) {
      fprintf(stderr, "different remaining fuel, %llu and %llu\n",
              (unsigned long long)fuel, (unsigned long long)next);
      return 0;
    }
  }
  puts("stable checker cost over eight arena offsets");
  return 1;
}

static int sizes(void) {
  Arena arena;
  int ok;
  arena_init(&arena, BLOCK);
  ok = !arena_alloc(&arena, SIZE_MAX) && !arena_alloc(&arena, SIZE_MAX - 15u)
    && !arena_strndup(&arena, "x", SIZE_MAX) && !arena_strndup(&arena, NULL, 1u)
    && arena.used_bytes == 0 && arena_alloc(&arena, BLOCK) != NULL
    && !arena_alloc(&arena, 1u) && arena.used_bytes == BLOCK;
  arena_release(&arena);
  return ok;
}

static int lexer_guards(void) {
  Arena arena;
  Diag diag;
  TokenList toks = {0};
  const char sample[] = "0";
  int ok = 1;
  arena_init(&arena, BLOCK);
  diag_init(&diag);
  ok &= !lex_source(&arena, "overflow1", sample, SIZE_MAX, &toks, &diag) &&
        diag.set && diag.code != NULL && strcmp(diag.code, "OOM") == 0;
  diag_init(&diag);
  ok &= !lex_source(&arena, "overflow2", sample, SIZE_MAX / sizeof(Token), &toks, &diag) &&
        diag.set && diag.code != NULL && strcmp(diag.code, "OOM") == 0;
  diag_init(&diag);
  ok &= !lex_source(&arena, "null-nonempty", NULL, 1u, &toks, &diag) &&
        diag.set && diag.code != NULL && strcmp(diag.code, "IO") == 0;
  diag_init(&diag);
  ok &= lex_source(&arena, "null-empty", NULL, 0u, &toks, &diag) &&
        !diag.set && toks.count == 1u && toks.items[0].kind == TOK_EOF &&
        toks.items[0].text == NULL;
  arena_release(&arena);
  if (!ok)
    fprintf(stderr, "lexer boundary guards failed\n");
  return ok;
}

/* S5-9: quoting a shared binary DAG must hit EVAL_FUEL rather than OOM. */
static int quote_fuel(void) {
  char src[2048];
  size_t n = 0;
  unsigned i;
  Arena arena;
  DeclList decls = {0};
  Diag diag;
  Machine m;
  int ok;
  n += (size_t)snprintf(src + n, sizeof src - n, "def T0 : Type 0 := Nat\ndef t0 : T0 := 0\n");
  for (i = 1u; i <= 24u; i++) {
    n += (size_t)snprintf(src + n, sizeof src - n,
      "def T%u : Type 0 := Prod T%u T%u\ndef t%u : T%u := pair t%u t%u\n",
      i, i - 1u, i - 1u, i, i, i - 1u, i - 1u);
  }
  n += (size_t)snprintf(src + n, sizeof src - n, "def p : Path T24 t24 t24 := refl\n");
  arena_init(&arena, (size_t)1 << 30);
  diag_init(&diag);
  ok = !front_load(&arena, "dag", src, n, &decls, &diag) ||
       !check_program(&arena, &decls, &m, &diag);
  ok = ok && diag.set && diag.code != NULL && strcmp(diag.code, "EVAL_FUEL") == 0;
  if (!ok)
    fprintf(stderr, "quote fuel guard expected EVAL_FUEL, got %s\n",
            diag.set && diag.code != NULL ? diag.code : "ok");
  arena_release(&arena);
  return ok;
}

int main(void) {
  return sizes() && lexer_guards() && quote_fuel() && metering() ? 0 : 1;
}
