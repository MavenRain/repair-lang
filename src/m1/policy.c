/* The adapter serializes only bounded byte strings and closed tags. The
   ordinary compiler never accepts a domain fragment from a file or command. */
#include "m1/policy.h"
#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define domain_source policy_source
#define domain_source_len policy_source_len
#include "search.inc"
#undef domain_source_len
#undef domain_source

enum { TERMS_CAP = 65536 };

typedef struct {
  char *text;
  size_t used;
  M1Status status;
} Terms;

static void put(Terms *t, const char *fmt, ...) {
  va_list ap;
  int n;
  if (t->status != M1_OK) return;
  va_start(ap, fmt);
  n = vsnprintf(t->text + t->used, TERMS_CAP - t->used, fmt, ap);
  va_end(ap);
  if (n < 0) t->status = M1_TOOL;
  else if ((size_t)n >= TERMS_CAP - t->used) t->status = M1_BUDGET;
  else t->used += (size_t)n;
}

static void literal(Terms *t, const unsigned char *p, size_t n) {
  size_t i;
  if (n > M1_IDENT_CAP) {
    t->status = M1_BUDGET;
    return;
  }
  put(t, "(bytes ");
  for (i = 0; i < n; ++i) put(t, "(cons %u ", (unsigned)p[i]);
  put(t, "nil");
  for (i = 0; i < n; ++i) put(t, ")");
  put(t, ")");
}

static void label(Terms *t, const char *key, const char *s, size_t cap) {
  const char *end = memchr(s, 0, cap);
  if (!end) {
    t->status = M1_MISMATCH;
    return;
  }
  put(t, "def %s : Bytes := ", key);
  literal(t, (const unsigned char *)s, (size_t)(end - s));
  put(t, "\n");
}

static unsigned digit(char c) {
  return (unsigned)(c >= 'a' ? c - 'a' + 10 : c - '0');
}

static void digest(Terms *t, const char *tag) {
  unsigned char raw[32];
  size_t i;
  if (!valid_hash(tag)) {
    t->status = M1_MISMATCH;
    return;
  }
  for (i = 0; i < sizeof raw; ++i)
    raw[i] = (unsigned char)(16u * digit(tag[7 + i * 2]) + digit(tag[8 + i * 2]));
  put(t, "(pack ");
  literal(t, raw, sizeof raw);
  put(t, " refl)");
}

static void key(Terms *t, const char *name, const StoreHash *hash) {
  put(t, "def %s : Digest32 := ", name);
  if (!memchr(hash->tag, 0, sizeof hash->tag)) {
    t->status = M1_MISMATCH;
    return;
  }
  digest(t, hash->tag);
  put(t, "\n");
}

static void material(Terms *t, const char *prefix, const M1Site *s) {
  char name[32];
  const char *const suffix[] = {"File", "Blocks", "Fn", "Left", "Right", "Op", "LType", "RType"};
  const char *const values[] = {NULL, NULL, s->function, s->left.name, s->right.name,
                                s->op, s->left.ty, s->right.ty};
  const size_t limits[] = {0, 0, sizeof s->function, sizeof s->left.name,
                           sizeof s->right.name, sizeof s->op, sizeof s->left.ty, sizeof s->right.ty};
  size_t i;
  for (i = 0; i < sizeof suffix / sizeof suffix[0]; ++i) {
    int n = snprintf(name, sizeof name, "%s%s", prefix, suffix[i]);
    if (n < 0 || (size_t)n >= sizeof name) {
      t->status = M1_BUDGET;
      return;
    }
    if (i < 2) key(t, name, i ? &s->blocks : &s->source);
    else label(t, name, values[i], limits[i]);
  }
  put(t, "def %sArgs : Syntax rust := fork rust "
         "(fork rust (leaf rust %sLeft) (leaf rust %sLType)) "
         "(fork rust (leaf rust %sRight) (leaf rust %sRType))\n",
      prefix, prefix, prefix, prefix, prefix);
  put(t, "def %sProgram : Program rust := programAt rust "
         "(revisionAt rust (witness %sFile) (witness jobProfile)) "
         "(fork rust (leaf rust %sOp) %sArgs)\n"
         "def %sScope : Context rust %sProgram := scopeAt rust %sProgram %sFn\n",
      prefix, prefix, prefix, prefix, prefix, prefix, prefix, prefix);
}

/* Only these two closed declarations need the location and expression
   constructors. No proposed operator controls a parsed operand or range. */
static void parsed_inputs(Terms *t, const M1Policy *p) {
  key(t, "jobProfile", &p->profile);
  key(t, "jobAnchor", &p->anchor);
  material(t, "src", p->input);
  put(t,
    "def inputWord : Ty rust := targetTy rust (bytes (cons 117 (cons 51 (cons 50 nil))))\n"
    "def inputBool : Ty rust := targetTy rust (bytes (cons 98 (cons 111 (cons 111 (cons 108 nil)))))\n"
    "def m1ParsedHole : Location rust srcProgram srcScope inputBool := "
      "writable rust srcProgram srcScope inputBool (witness jobAnchor)\n"
    "def m1ParsedTerm : Prod (Prod (Expression rust srcProgram srcScope inputWord) "
      "(Expression rust srcProgram srcScope inputWord)) "
      "(CmpOp -> Expression rust srcProgram srcScope inputBool) := "
      "pair (pair (scoped rust srcProgram srcScope inputWord "
        "(fork rust (leaf rust srcLeft) (leaf rust srcLType))) "
        "(scoped rust srcProgram srcScope inputWord "
        "(fork rust (leaf rust srcRight) (leaf rust srcRType)))) "
        "(fun op => scoped rust srcProgram srcScope inputBool "
        "(fork rust (leaf rust (cmpToken op)) srcArgs))\n");
}

static void queue(Terms *t, unsigned budget) {
  put(t,
    "def parsedInputs : Inputs srcProgram srcScope := pair m1ParsedHole (first m1ParsedTerm)\n"
    "def parsedBuilder : Builder srcProgram srcScope parsedInputs := "
      "fun op => pack (second m1ParsedTerm op) refl\n"
    "def agenda : Outcome (List (Proposal srcProgram srcScope parsedInputs parsedBuilder)) := "
      "proposeAll srcProgram srcScope parsedInputs parsedBuilder %u\n", budget);
}

static const char *comparison_tag(const char *rule) {
  if (!strcmp(rule, "rust.u32.cmp.lt")) return "cmpLt";
  if (!strcmp(rule, "rust.u32.cmp.le")) return "cmpLe";
  if (!strcmp(rule, "rust.u32.cmp.gt")) return "cmpGt";
  if (!strcmp(rule, "rust.u32.cmp.ge")) return "cmpGe";
  if (!strcmp(rule, "rust.u32.cmp.eq")) return "cmpEq";
  if (!strcmp(rule, "rust.u32.cmp.ne")) return "cmpNe";
  return NULL;
}

static void event(Terms *t, char code, const char *hash) {
  if (!valid_hash(hash)) {
    t->status = M1_MISMATCH;
    return;
  }
  switch (code) {
    case 'Y':
    case 'N':
      put(t, "(succeeded Observation (%s ", code == 'Y' ? "inr" : "inl");
      digest(t, hash);
      put(t, "))");
      return;
    case 'S': put(t, "(staleRevision Observation)"); return;
    case 'X': put(t, "(extractionFailed Observation)"); return;
    case 'T': put(t, "(toolRefusal Observation)"); return;
    case 'U': put(t, "(unsupportedSemantics Observation)"); return;
    case 'B': put(t, "(budgetExhausted Observation)"); return;
    default: t->status = M1_MISMATCH; return;
  }
}

static void readback(Terms *t, const M1Readback *r) {
  const char *op = comparison_tag(r->rule);
  if (!op) {
    t->status = M1_MISMATCH;
    return;
  }
  material(t, "dst", r->parsed);
  key(t, "jobLaw", &r->law);
  key(t, "jobDriver", &r->harness);
  key(t, "jobEvidence", &r->evidence);
  put(t,
    "def checkedEdit : Edit rust srcProgram := witness (payload "
      "(issue srcProgram srcScope parsedInputs parsedBuilder %s))\n"
    "def inferredType : Ty rust := targetTy rust "
      "(bytes (cons 98 (cons 111 (cons 111 (cons 108 nil)))))\n"
    "law def readDestination : Application srcProgram checkedEdit srcBlocks "
      "dstProgram dstScope inferredType dstBlocks := refl\n"
    "def jobSpec : Specification rust := frozenSpec rust (witness jobLaw) (witness jobProfile)\n"
    "def jobClaim : Obligation rust jobSpec := checkWith rust jobSpec "
      "(bytes (cons 108 (cons 97 (cons 119 (cons 66 (cons 111 (cons 117 (cons 110 "
      "(cons 100 (cons 101 (cons 100 nil))))))))))) jobDriver\n"
    "def jobEvent : External := ", op);
  event(t, r->verdict, r->evidence.tag);
  put(t,
    "\ndef boundReceipt : Receipt srcProgram checkedEdit dstProgram jobSpec jobClaim := "
      "pack (pair checkedEdit (pair dstProgram jobClaim)) (pair refl (pair jobEvidence jobEvent))\n"
    "def recordedResult : Report srcProgram checkedEdit dstProgram jobSpec := "
      "report srcProgram checkedEdit dstProgram jobSpec jobClaim boundReceipt\n");
}

static void ballot(Terms *t, const char *const *events) {
  size_t i;
  put(t, "def tagged : CmpOp -> External := fun op => fold ");
  for (i = 0; i < M1_ROWS; ++i) {
    const char *v = events[i];
    if (!v || !v[0] || !valid_hash(v + 1)) {
      t->status = M1_MISMATCH;
      return;
    }
    event(t, v[0], v + 1);
    put(t, " ");
  }
  put(t, "op\ndef choices : Choices := collect (map (fun op => pair op (tagged op)) searchGrammar)\n");
}

static int parse_terms(Arena *a, DeclList *d, Diag *diag, Origin origin, const char *label_text,
                       const char *src, size_t len) {
  TokenList toks;
  return len <= SOURCE_MAX_BYTES && lex_source(a, label_text, src, len, &toks, diag) &&
         parse_source(a, label_text, origin, &toks, d, diag);
}

static const Value *named(Machine *m, const char *name) {
  uint32_t i;
  for (i = 0; i < m->def_count; ++i)
    if (!strcmp(m->defs[i].name, name)) return def_value(m, i);
  return NULL;
}

static int point(const Machine *m, const Value *v, const char *name, uint32_t argc) {
  return v && val_is(v, OP_CTOR) && v->inst < m->ctor_count && v->argc == argc &&
         !strcmp(m->ctors[v->inst].name, name);
}

static int op_is(const Value *v, Op op, uint32_t n) {
  return v && val_is(v, op) && v->argc == n;
}

/* Read the bytes of the scoped replacement from the normalized Edit. */
static int proposed(const Machine *m, const Value *v, char token[3]) {
  const Value *op, *term, *tree, *b, *xs;
  M1Edit probe;
  M1Site unused = {0};
  size_t n = 0;
  if (!op_is(v, OP_PACK, 2) || !op_is(v->args[1], OP_PACK, 2)) return 0;
  op = v->args[0];
  term = v->args[1]->args[0];
  if (!point(m, term, "replace", 6) || !point(m, term->args[4], "writable", 5) ||
      !point(m, term->args[5], "scoped", 5)) return 0;
  tree = term->args[5]->args[4];
  if (!point(m, tree, "fork", 3) || !point(m, tree->args[1], "leaf", 2)) return 0;
  b = tree->args[1]->args[1];
  if (!point(m, b, "bytes", 1)) return 0;
  xs = b->args[0];
  while (op_is(xs, OP_CONS, 2)) {
    const Value *x = xs->args[0];
    if (n == 2 || !x || x->kind != VAL_NAT || !x->nat || x->nat > 127) return 0;
    token[n++] = (char)x->nat;
    xs = xs->args[1];
  }
  token[n] = 0;
  if (!op_is(xs, OP_NIL, 0) || m1_bind(&unused, token, &probe) != M1_OK) return 0;
  return comparison_tag(probe.rule) && point(m, op, comparison_tag(probe.rule), 0);
}

static M1Status outcome(const Machine *m, const Value *v) {
  if (point(m, v, "succeeded", 2)) return M1_OK;
  if (point(m, v, "budgetExhausted", 1)) return M1_BUDGET;
  if (point(m, v, "staleRevision", 1)) return M1_STALE;
  if (point(m, v, "extractionFailed", 1)) return M1_EXTRACTION;
  if (point(m, v, "unsupportedSemantics", 1)) return M1_UNSUPPORTED;
  return M1_TOOL;
}

static M1Status decisions(Machine *m, const M1Policy *p, const M1Readback *r,
                          int choose, M1Output *out) {
  const Value *v = named(m, "agenda"), *xs;
  M1Status status = outcome(m, v);
  size_t i, j, baseline = 0;
  if (status != M1_OK) return status;
  xs = v->args[1];
  for (i = 0; i < M1_ROWS; ++i) {
    if (!op_is(xs, OP_CONS, 2) || !proposed(m, xs->args[0], out->token[i]))
      return M1_TOOL;
    for (j = 0; j < i; ++j)
      if (!strcmp(out->token[j], out->token[i])) return M1_MISMATCH;
    if (!strcmp(out->token[i], p->input->op)) ++baseline;
    xs = xs->args[1];
  }
  if (!op_is(xs, OP_NIL, 0) || baseline != 1) return M1_MISMATCH;
  if (r) {
    v = named(m, "recordedResult");
    if (!op_is(v, OP_PAIR, 2) || !op_is(v->args[1], OP_PAIR, 2)) return M1_TOOL;
    v = v->args[1]->args[1];
    if (op_is(v, OP_SOME, 1) && point(m, v->args[0], "stillOwes", 6)) out->pending = 1;
    else if (!op_is(v, OP_NONE, 0)) return M1_TOOL;
    if ((r->verdict == 'Y') != (out->pending == 0)) return M1_MISMATCH;
  }
  if (!choose) return M1_OK;
  v = named(m, "choices");
  status = outcome(m, v);
  if (status != M1_OK) return status;
  xs = v->args[1];
  if (!op_is(xs, OP_CONS, 2) || !op_is(xs->args[1], OP_NIL, 0)) return M1_MISMATCH;
  for (i = 0; i < M1_ROWS; ++i) {
    M1Edit edit;
    if (m1_bind(p->input, out->token[i], &edit) != M1_OK) return M1_TOOL;
    if (comparison_tag(edit.rule) && point(m, xs->args[0], comparison_tag(edit.rule), 0)) {
      memcpy(out->selected, out->token[i], sizeof out->selected);
      return M1_OK;
    }
  }
  return M1_TOOL;
}

static M1Status evaluate(Arena *arena, Diag *diag, const M1Policy *p, const M1Readback *r,
                         const char *const *votes, M1Output *out) {
  Machine m;
  DeclList d = {0};
  IrProgram prog;
  WasmModule image;
  Terms t;
  M1Status result;
  t.text = arena_alloc(arena, TERMS_CAP);
  if (!t.text) return M1_BUDGET;
  t.used = 0;
  t.status = M1_OK;
  parsed_inputs(&t, p);
  if (t.status != M1_OK) return t.status;
  if (!parse_terms(arena, &d, diag, ORIGIN_DOMAIN, "shared", (const char *)domain_source,
                   domain_source_len) ||
      !parse_terms(arena, &d, diag, ORIGIN_DOMAIN, "rust-input", t.text, t.used) ||
      !parse_terms(arena, &d, diag, ORIGIN_PROGRAM, "search.lang",
                   (const char *)policy_source, policy_source_len)) return M1_TOOL;
  /* Retain the first text in the arena for all diagnostics. */
  t.text = arena_alloc(arena, TERMS_CAP);
  if (!t.text) return M1_BUDGET;
  t.used = 0;
  queue(&t, p->budget);
  if (r) readback(&t, r);
  if (votes) ballot(&t, votes);
  if (t.status != M1_OK) return t.status;
  if (!parse_terms(arena, &d, diag, ORIGIN_PROGRAM, "material", t.text, t.used) ||
      !check_program(arena, &d, &m, diag) || !lower_program(&m, &prog) ||
      !target_encode(&prog, &image)) return M1_TOOL;
  target_release(&image);
  result = decisions(&m, p, r, votes != NULL, out);
  return diag->set ? M1_TOOL : result;
}

M1Status m1_policy(const M1Policy *p, const M1Readback *r, const char *const *votes,
                   M1Output *out) {
  Arena arena;
  Diag diag;
  M1Status status;
  if (!out || !p || !p->input || (r && (!r->parsed || !r->rule || votes))) return M1_TOOL;
  if (p->budget > M1_ROWS) return M1_BUDGET;
  arena_init(&arena, (size_t)1u << 29);
  diag_init(&diag);
  memset(out, 0, sizeof *out);
  status = evaluate(&arena, &diag, p, r, votes, out);
  if (diag.set) {
    diag_print(&diag, stderr);
    if (strstr(diag.code, "DEPTH") || strstr(diag.code, "FUEL") ||
        strstr(diag.code, "OOM") || strstr(diag.code, "LIMIT")) status = M1_BUDGET;
    else if (!strcmp(diag.code, "PATH_END") && !strcmp(diag.def, "readDestination"))
      status = M1_MISMATCH;
  }
  arena_release(&arena);
  return status;
}
