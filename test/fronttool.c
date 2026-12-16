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

/* A raw type operation must not bypass the checked presentation, even
   when the surface parser is out of the loop. */
static int invalid_core(const Core *raw) {
  Arena arena;
  Diag diag;
  Machine m = {0};
  int ok;
  arena_init(&arena, (size_t)1 << 20);
  diag_init(&diag);
  m.arena = &arena;
  m.diag = &diag;
  m.fuel = EVAL_FUEL_STEPS;
  ok = eval_core(&m, NULL, raw) == NULL && diag.code != NULL &&
       strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
  arena_release(&arena);
  return ok;
}

static int raw_refused(Op op) {
  Core raw = {0};
  raw.kind = CORE_OP;
  raw.op = op;
  if (invalid_core(&raw))
    return 1;
  fprintf(stderr, "FAIL raw operation %d\n", (int)op);
  return 0;
}

static int malformed_cells(void) {
  Core index = {.kind = CORE_CELL, .op = OP_WORD, .nat = 0};
  Core large = {.kind = CORE_CELL, .op = OP_WORD, .nat = UINT64_MAX};
  Core two = {.kind = CORE_CELL, .op = OP_WORD, .nat = 2};
  Core fits = {.kind = CORE_CELL, .op = OP_FITS};
  Core unit = {.kind = CORE_CELL, .op = OP_UNIT_VAL};
  const Core *bounds[] = {&large, &two};
  const Core *fields[] = {&unit, &index};
  Core type = {.kind = CORE_QUOT, .op = OP_NAT};
  Core pair = {.kind = CORE_CELL, .op = OP_PAIR, .args = fields, .argc = 2};
  const Core *args[] = {&type, &pair};
  Core use = {.kind = CORE_OP, .op = OP_REALIZE, .args = args, .argc = 2};
  int ok = invalid_core(&use);
  fields[0] = &two;
  ok &= invalid_core(&use);
  fields[0] = &index;
  fields[1] = &unit;
  ok &= invalid_core(&use);
  fields[1] = &fits;
  type.op = OP_ADD_FITS;
  type.args = bounds;
  type.argc = 2;
  ok &= invalid_core(&use);
  type.op = OP_MUL_FITS;
  ok &= invalid_core(&use);
  type.op = OP_FIN;
  ok &= invalid_core(&type);
  pair.argc = 1;
  ok &= invalid_core(&pair);
  if (!ok)
    fprintf(stderr, "FAIL invalid mark, label, evidence or arity\n");
  return ok;
}

static int missing_observation(void) {
  Core word = {.kind = CORE_CELL, .op = OP_WORD, .nat = 1};
  Core zero = {.kind = CORE_CELL, .op = OP_WORD, .nat = 0};
  Core five = {.kind = CORE_CELL, .op = OP_WORD, .nat = 5};
  Core fits = {.kind = CORE_CELL, .op = OP_FITS};
  Core flag = {.kind = CORE_QUOT, .op = OP_FLAG};
  Core unit = {.kind = CORE_QUOT, .op = OP_UNIT};
  Core var0 = {.kind = CORE_VAR, .index = 0};
  Core var1 = {.kind = CORE_VAR, .index = 1};
  const Core *fields[] = {&word, NULL};
  const Core *param[] = {&flag};
  const Core *bad_pair[] = {&flag, &unit};
  const Core *var_arg[] = {&var0};
  const Core *var_pair[] = {&var1, &var0};
  Core type = {.kind = CORE_QUOT, .op = OP_NONZERO, .args = param, .argc = 1};
  Core pair = {.kind = CORE_CELL, .op = OP_PAIR, .args = fields, .argc = 2};
  const Core *args[] = {&type, &pair};
  Core use = {.kind = CORE_OP, .op = OP_REALIZE, .args = args, .argc = 2};
  int complete = invalid_core(&pair);
  int base, shape, indices, neutral = 1;
  fields[1] = &word;
  base = invalid_core(&use);
  type.op = OP_FIN;
  type.args = param;
  type.argc = 1;
  fields[0] = &zero;
  fields[1] = &five;
  indices = invalid_core(&use);
  type.op = OP_ADD_FITS;
  type.args = bad_pair;
  type.argc = 2;
  fields[1] = &fits;
  indices &= invalid_core(&use);
  type.op = OP_MUL_FITS;
  indices &= invalid_core(&use);
  {
    Arena arena;
    Diag diag;
    Machine m = {0};
    const Env *env;
    arena_init(&arena, (size_t)1 << 20);
    diag_init(&diag);
    m.arena = &arena;
    m.diag = &diag;
    m.fuel = EVAL_FUEL_STEPS;
    env = env_push(&m, env_push(&m, NULL, val_var(&m, 0)), val_var(&m, 1));
    type.op = OP_FIN;
    type.args = var_arg;
    type.argc = 1;
    fields[1] = &five;
    neutral &= quotient_type(&m, eval_core(&m, env, &type)) && !diag.set &&
               eval_core(&m, env, &use) == NULL && diag.code != NULL &&
               strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
    diag_init(&diag);
    type.op = OP_ADD_FITS;
    type.args = var_pair;
    type.argc = 2;
    fields[1] = &fits;
    neutral &= quotient_type(&m, eval_core(&m, env, &type)) && !diag.set &&
               eval_core(&m, env, &use) == NULL && diag.code != NULL &&
               strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
    diag_init(&diag);
    type.op = OP_MUL_FITS;
    neutral &= quotient_type(&m, eval_core(&m, env, &type)) && !diag.set &&
               eval_core(&m, env, &use) == NULL && diag.code != NULL &&
               strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
    arena_release(&arena);
  }
  type = flag;
  fields[0] = &word;
  fields[1] = &word;
  use.argc = 1;
  shape = invalid_core(&use);
  if (!complete || !base || !indices || !neutral || !shape)
    fprintf(stderr, "FAIL missing field %d, wrong base %d, bad index %d, neutral %d, short %d\n",
            complete, base, indices, neutral, shape);
  return complete && base && indices && neutral && shape;
}

static int trunc_hcomp_realize(void) {
  static const char source[] =
    "family Trunc1 (A : Type 0) :=\n"
    "  trunc1 (truncOf : A)\n"
    "  | squash1 (squashFrom : Trunc1 A) (squashTo : Trunc1 A) (i : I)\n"
    "      [ is0 i -> squashFrom, is1 i -> squashTo ]\n";
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine m;
  const Env *env;
  Core nat = {.kind = CORE_QUOT, .op = OP_NAT};
  Core zero = {.kind = CORE_CELL, .op = OP_WORD, .nat = 0};
  Core one = {.kind = CORE_CELL, .op = OP_WORD, .nat = 1};
  Core var0 = {.kind = CORE_VAR, .index = 0};
  const Core *t_args[] = {&nat};
  Core trunc1_nat = {.kind = CORE_QUOT, .op = OP_FAMILY, .inst = 0, .args = t_args, .argc = 1};
  const Core *t0_args[] = {&nat, &zero};
  const Core *t1_args[] = {&nat, &one};
  Core t0 = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 0, .args = t0_args, .argc = 2};
  Core t1 = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 0, .args = t1_args, .argc = 2};
  const Core *phi_args[] = {&var0};
  Core phi = {.kind = CORE_OP, .op = OP_IS_END, .inst = 0, .args = phi_args, .argc = 1};
  const Core *wall_args[] = {&nat, &t0, &t1, &var0};
  Core wall_body = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 1, .args = wall_args, .argc = 4};
  Core wall = {.kind = CORE_PLAM, .name = "j", .b = &wall_body};
  const Core *sys_args[] = {&phi, &wall};
  Core sys = {.kind = CORE_OP, .op = OP_SYSTEM, .args = sys_args, .argc = 2};
  const Core *hc_args[] = {&trunc1_nat, &phi, &sys, &t0};
  Core hc = {.kind = CORE_OP, .op = OP_HCOMP, .args = hc_args, .argc = 4};
  const Core *rep_args[] = {&zero, &hc};
  Core rep = {.kind = CORE_CELL, .op = OP_PAIR, .args = rep_args, .argc = 2};
  const Core *use_args[] = {&nat, &rep};
  Core use = {.kind = CORE_OP, .op = OP_REALIZE, .args = use_args, .argc = 2};
  int ok;
  arena_init(&arena, (size_t)1 << 22);
  diag_init(&diag);
  ok = lex_source(&arena, "trunc", source, sizeof source - 1u, &tokens, &diag) &&
       parse_source(&arena, "trunc", ORIGIN_DOMAIN, &tokens, &decls, &diag) &&
       check_program(&arena, &decls, &m, &diag);
  if (ok) {
    const Value *hv;
    env = env_push(&m, NULL, val_ivar(&m, 0));
    hv = eval_core(&m, env, &hc);
    ok = hv != NULL && val_is(hv, OP_HCOMP) && !diag.set &&
         eval_core(&m, env, &use) == NULL && diag.code != NULL &&
         strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
  }
  if (!ok)
    fprintf(stderr, "FAIL trunc_hcomp_realize\n");
  arena_release(&arena);
  return ok;
}

static int family_param_index_realize(void) {
  static const char source[] =
    "family Tag (k : Flag) := mkTag\n"
    "family Vec (A : Type 0) := vnil | vcons (head : A)\n";
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine m;
  Core yes = {.kind = CORE_CELL, .op = OP_FLAG_YES};
  Core no = {.kind = CORE_CELL, .op = OP_FLAG_NO};
  Core nat = {.kind = CORE_QUOT, .op = OP_NAT};
  Core zero = {.kind = CORE_CELL, .op = OP_WORD, .nat = 0};
  Core one = {.kind = CORE_CELL, .op = OP_WORD, .nat = 1};
  const Core *tag_yes_args[] = {&yes};
  const Core *tag_no_args[] = {&no};
  Core tag_yes = {.kind = CORE_QUOT, .op = OP_FAMILY, .inst = 0, .args = tag_yes_args, .argc = 1};
  Core mk_yes = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 0, .args = tag_yes_args, .argc = 1};
  Core mk_no = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 0, .args = tag_no_args, .argc = 1};
  const Core *vec0_args[] = {&nat, &zero};
  const Core *vec1_args[] = {&nat, &one};
  const Core *vnil_args[] = {&nat};
  const Core *vnil_res[] = {&zero};
  Core vec0 = {.kind = CORE_QUOT, .op = OP_FAMILY, .inst = 1, .args = vec0_args, .argc = 2};
  Core vec1 = {.kind = CORE_QUOT, .op = OP_FAMILY, .inst = 1, .args = vec1_args, .argc = 2};
  Core vnil = {.kind = CORE_CELL, .op = OP_CTOR, .inst = 1, .args = vnil_args, .argc = 1};
  const Core *rep_args[2] = {&zero, NULL};
  Core rep = {.kind = CORE_CELL, .op = OP_PAIR, .args = rep_args, .argc = 2};
  const Core *use_args[2] = {NULL, &rep};
  Core use = {.kind = CORE_OP, .op = OP_REALIZE, .args = use_args, .argc = 2};
  int ok, p1 = 0, p2 = 0, p3 = 0, p4 = 0;
  arena_init(&arena, (size_t)1 << 22);
  diag_init(&diag);
  ok = lex_source(&arena, "fam", source, sizeof source - 1u, &tokens, &diag) &&
       parse_source(&arena, "fam", ORIGIN_DOMAIN, &tokens, &decls, &diag) &&
       check_program(&arena, &decls, &m, &diag);
  if (ok) {
    m.families[1].index_count = 1u;
    m.ctors[1].result = vnil_res;
    use_args[0] = &tag_yes;
    rep_args[1] = &mk_yes;
    p1 = eval_core(&m, NULL, &use) != NULL && !diag.set;
    diag_init(&diag);
    rep_args[1] = &mk_no;
    p2 = eval_core(&m, NULL, &use) == NULL && diag.code != NULL &&
         strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
    diag_init(&diag);
    use_args[0] = &vec0;
    rep_args[1] = &vnil;
    p3 = eval_core(&m, NULL, &use) != NULL && !diag.set;
    diag_init(&diag);
    use_args[0] = &vec1;
    p4 = eval_core(&m, NULL, &use) == NULL && diag.code != NULL &&
         strcmp(diag.code, "REFUSE_QUOTIENT") == 0;
    ok = p1 && p2 && p3 && p4;
  }
  if (!ok) {
    fprintf(stderr, "FAIL family_param_index_realize p1=%d p2=%d p3=%d p4=%d\n", p1, p2, p3, p4);
    if (diag.set)
      diag_print(&diag, stderr);
  }
  arena_release(&arena);
  return ok;
}

static int sys_branch_face_env(void) {
  Arena arena;
  Diag diag;
  Machine m = {0};
  const Value *i, *key, *br, *out;
  const Env *env;
  Core body = {.kind = CORE_VAR, .index = 1};
  Core plam = {.kind = CORE_PLAM, .name = "j", .b = &body};
  int ok;
  arena_init(&arena, (size_t)1 << 20);
  diag_init(&diag);
  m.arena = &arena;
  m.diag = &diag;
  m.fuel = EVAL_FUEL_STEPS;
  i = val_ivar(&m, 0);
  key = end_face(&m, i, 0);
  env = env_push(&m, NULL, key);
  br = eval_core(&m, env, &plam);
  out = val_sys_branch_at(&m, br, key, val_iend(&m, 1));
  ok = out != NULL && out->kind == VAL_FACE && ival_is_end(out, 1) && !diag.set;
  if (!ok)
    fprintf(stderr, "FAIL sys_branch_face_env\n");
  arena_release(&arena);
  return ok;
}

/* Data at either universe must reach the same rule after quotation.
   The body check also catches a separate surface route for Sigma. */
static int presentations(void) {
  static const char source[] =
    "def Word : Type 0 := Nat\n"
    "def Bit : Type 0 := Flag\n"
    "def Singleton : Type 0 := Unit\n"
    "def Index : Type 0 := Fin 9\n"
    "def Divisor : Type 0 := NonZero Nat\n"
    "def SumProof : Type 0 := AddFits 2 3\n"
    "def ProductProof : Type 0 := MulFits 2 3\n"
    "def Maybe : Type 0 := Option Flag\n"
    "def Series : Type 0 := List Word\n"
    "def Pair : Type 0 := Prod Flag Index\n"
    "def Choice : Type 0 := Sum Flag Index\n"
    "def Packet : Type 0 := Sigma (n : Nat) (Fin n)\n"
    "def Large : Type 1 := Sigma (A : Type 0) A\n"
    "family Local (n : Nat) := record (index : Fin n)\n"
    "def LocalData : Type 0 := Local 4\n"
    "def count : Nat := 2\n"
    "def flag : Flag := flagYes\n"
    "def singleton : Unit := unit\n"
    "def number : Fin 9 := 8\n"
    "def nz : NonZero Nat := 1\n"
    "def proof : AddFits 2 3 := fits\n"
    "def otherProof : MulFits 2 3 := fits\n"
    "def absent : Option Flag := none\n"
    "def present : Option Flag := some flagNo\n"
    "def empty : List Nat := nil\n"
    "def chain : List Nat := cons 1 nil\n"
    "def product : Pair := pair flagNo 0\n"
    "def left : Choice := inl flagYes\n"
    "def right : Choice := inr 1\n"
    "def packet : Packet := pack 2 1\n"
    "def large : Large := pack Unit unit\n"
    "def local : LocalData := record 4 3\n";
  Arena arena;
  Diag diag;
  TokenList tokens = {0};
  DeclList decls = {0};
  Machine m;
  uint32_t i;
  int ok;
  arena_init(&arena, (size_t)1 << 22);
  diag_init(&diag);
  ok = lex_source(&arena, "forms", source, sizeof source - 1u, &tokens, &diag) &&
       parse_source(&arena, "forms", ORIGIN_DOMAIN, &tokens, &decls, &diag) &&
       check_program(&arena, &decls, &m, &diag) && m.def_count == 31u;
  for (i = 0; ok && i < m.def_count; i++) {
    CoreKind expected = i < 14u ? CORE_QUOT : CORE_CELL;
    const Value *value = def_value(&m, i);
    const Core *quoted = value == NULL ? NULL : quote_value(&m, 0, value);
    ok = m.defs[i].body->kind == expected &&
         quotient_type(&m, i < 14u ? value : m.defs[i].type) &&
         quoted != NULL && quoted->kind == expected &&
         conv_values(&m, 0, value, eval_core(&m, NULL, quoted)) && !diag.set;
    if (!ok)
      fprintf(stderr, "FAIL quotient round trip for %s\n", m.defs[i].name);
  }
  if (!ok && diag.set)
    diag_print(&diag, stderr);
  arena_release(&arena);
  return ok;
}

int main(void) {
  int ok = 1;
  ok &= raw_refused(OP_NAT);
  ok &= raw_refused(OP_UNIT_VAL);
  ok &= raw_refused(OP_FLAG_NO);
  ok &= raw_refused(OP_FITS);
  ok &= raw_refused(OP_NONE);
  ok &= raw_refused(OP_NIL);
  ok &= raw_refused(OP_SIGMA);
  ok &= raw_refused(OP_FAMILY);
  ok &= raw_refused(OP_WORD);
  ok &= raw_refused(OP_CTOR);
  ok &= malformed_cells();
  ok &= missing_observation();
  ok &= trunc_hcomp_realize();
  ok &= family_param_index_realize();
  ok &= sys_branch_face_env();
  ok &= presentations();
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
