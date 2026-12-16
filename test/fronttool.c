/* Domain declaration regressions use the same parser and checker as langc. */
#include <stdio.h>
#include <string.h>

#include "front/check.h"
#include "front/lexer.h"
#include "front/parser.h"

static int domain(const char *text, const char *want) {
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine machine;
  arena_init(&arena, (size_t)1 << 24);
  diag_init(&diag);
  int ok = lex_source(&arena, "test-domain", text, strlen(text), &tokens, &diag)
    && parse_source(&arena, "test-domain", ORIGIN_DOMAIN, &tokens, &decls, &diag)
    && check_program(&arena, &decls, &machine, &diag);
  int passed = want == NULL ? ok : !ok && diag.code != NULL && strcmp(diag.code, want) == 0;
  if (!passed) {
    fprintf(stderr, "FAIL domain: wanted %s, got %s: %s\n", want == NULL ? "ok" : want,
            ok ? "ok" : diag.code == NULL ? "no diagnostic" : diag.code, text);
  }
  arena_release(&arena);
  return passed;
}

static int ival_face_contract(void) {
  Arena arena;
  Diag diag;
  Machine m;
  const Value *i1;
  const Value *d0;
  const Value *lo;
  const Value *hi;
  const Value *d_after;
  int ok;
  memset(&m, 0, sizeof m);
  arena_init(&arena, (size_t)1 << 20);
  diag_init(&diag);
  m.arena = &arena;
  m.diag = &diag;
  m.fuel = EVAL_FUEL_STEPS;
  i1 = val_ivar(&m, 1u);
  d0 = val_dvar(&m, 0u);
  lo = ival_face(&m, i1, 1u, 0);
  hi = ival_face(&m, i1, 1u, 1);
  d_after = ival_face(&m, d0->args[0], 1u, 0);
  ok = !diag.set && lo != NULL && hi != NULL && d_after != NULL &&
       ival_is_end(lo, 0) && ival_is_end(hi, 1) &&
       conv_values(&m, 2u, d_after, d0->args[0]) &&
       conv_values(&m, 2u, ival_face(&m, d0->args[1], 1u, 1), d0->args[1]);
  if (!ok)
    fprintf(stderr, "FAIL ival_face_contract\n");
  arena_release(&arena);
  return ok;
}

int main(void) {
  int ok = 1;
  ok &= domain("family F := makeF (field : Nat) (field : Flag)", "REFUSE_NAME");
  ok &= domain("family F := makeF (makeF : Nat)", "REFUSE_NAME");
  ok &= domain("family F := makeF (firstField : Nat) (secondField : Flag)", NULL);
  ok &= domain("family F := a (field : Nat) | b (field : Nat)", "REFUSE_NAME");
  ok &= domain("def s : Sum Nat Nat := inl 7\ndef bad : Sum Flag Nat := bind s (fun x => inr x)", "TYPE_MISMATCH");
  ok &= domain("family Lot (n : Nat) := makeLot (amount : Nat)\n"
               "def s : Sum Nat Nat := inl 0\n"
               "def f : (n : Nat) -> Nat -> Lot n := fun n x => makeLot n x\n"
               "def bad : (n : Nat) -> Lot n := first (pair (either f f s) 0)", "TYPE_MISMATCH");
  ok &= domain("def bad : Type 1 := Nat", "TYPE_MISMATCH");
  ok &= domain("def bad : Type 2 := Type 1", "TYPE_UNIVERSE");
  ok &= domain("family U := makeU (decode : Type 0)\ndef bad : Type 0 := U", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\nfamily W := makeW (wrapped : U)\ndef bad : Type 0 := W", "TYPE_MISMATCH");
  ok &= domain("family Box (A : Type 1) := box (unbox : A)\ndef bad : Type 0 := Box (Type 0)", "TYPE_MISMATCH");
  ok &= domain("family U := makeU (decode : Type 0)\ndef good : Type 1 := U", NULL);
  ok &= domain("def eta : (p : Prod Nat Nat) -> Path (Prod Nat Nat) (pair (first p) (second p)) p := fun p => refl", NULL);
  ok &= domain("def eta : (p : Sigma (n : Nat) (Path Nat n n)) -> Path (Sigma (n : Nat) (Path Nat n n)) (pack (witness p) (payload p)) p := fun p => refl", NULL);
  /* S2-1: grouped binders in family parameters and constructor fields must not self-capture. */
  ok &= domain("def Small : Type 1 := Type 0\n"
               "family Both (Small x : Small) := mkSmall (a : Small) | mkX (b : x)\n"
               "def useBoth : Both Nat Flag := mkX Nat Flag flagYes", NULL);
  ok &= domain("family FinPair (n : Nat) := mkFinPair (n secondVal : Fin n)\n"
               "def getSecond : (n : Nat) -> FinPair n -> Fin n := fun n p => fold (fun a b => b) p", NULL);
  /* F4: grouped function fields on domain families work in both fold and elim. */
  ok &= domain("family Tree := leaf | node (f : (a b : Nat) -> Tree)\n"
               "def count : Tree -> Nat := fun t => fold 0 (fun g => g 0 0) t\n"
               "def countElim : Tree -> Nat := fun t => elim (fun (_ : Tree) => Nat) 0 (fun f ih => ih 0 0) t", NULL);
  ok &= ival_face_contract();
  if (ok) puts("domain regressions: passed");
  return ok ? 0 : 1;
}
