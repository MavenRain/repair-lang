/* Emit closed tags and decimal octets. No source text becomes code.
   The compiler sees these declarations only as an ordinary guest. */
#include "m3/internal.h"
#include <stdio.h>
#include <string.h>

static unsigned nibble(char c) {
  return (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
}

static int literal(M3Buffer *out, const char *s, size_t n, int hex) {
  size_t i;
  if (n > M1_IDENT_CAP || !m3_write(out, "(bytes ")) return 0;
  for (i = 0; i < n; ++i) {
    unsigned b = hex ? nibble(s[2*i])*16 + nibble(s[2*i+1]) : (unsigned char)s[i];
    if (!m3_write(out, "(cons %u ", b)) return 0;
  }
  if (!m3_write(out, "nil")) return 0;
  for (i = 0; i < n; ++i)
    if (!m3_write(out, ")")) return 0;
  return m3_write(out, ")");
}

static int digest(M3Buffer *out, const StoreHash *d) {
  return m3_write(out, "(pack ") && literal(out, d->tag + 7, 32, 1) && m3_write(out, " refl)");
}

static const char *operator_name(M3Op op) {
  switch (op) {
    case M3_LT: return "cmpLt";
    case M3_LE: return "cmpLe";
    case M3_GT: return "cmpGt";
    case M3_GE: return "cmpGe";
    case M3_EQ: return "cmpEq";
    case M3_NE: return "cmpNe";
    case M3_AND: return "conjunction";
    case M3_OR: return "disjunction";
    case M3_CALL: return "selectedCallee";
  }
  return "?";
}

static const char *form(M3Form f) {
  return f == M3_NAME ? "namedHole" : f == M3_DEFAULT ? "defaultHole" : "literalHole";
}

static int pattern(M3Buffer *out, const M3Pattern *p) {
  int predicate = p->from == M3_AND || p->from == M3_OR;
  if (p->from == M3_CALL)
    return m3_write(out, "(arguments %s %s %s)", form(p->first), form(p->second),
                    p->move == M3_SWAP ? "exchange" :
                    p->move == M3_LEFT ? "(duplicateArg 0)" : "(duplicateArg 1)");
  if (!m3_write(out, "(%s ", predicate ? "flipJunction" : "changeOrder")) return 0;
  if (p->repeated) {
    if (!m3_write(out, "(repeated %s)", form(p->first))) return 0;
  } else if (!m3_write(out, "(separate %s %s)", form(p->first), form(p->second))) return 0;
  if (predicate) return m3_write(out, " %s)", operator_name(p->from));
  return m3_write(out, " %s %s)", operator_name(p->from), operator_name(p->to));
}

static int close_list(M3Buffer *out, size_t n) {
  size_t i;
  if (!m3_write(out, "nil")) return 0;
  for (i = 0; i < n; ++i)
    if (!m3_write(out, ")")) return 0;
  return 1;
}

int m3_terms(const M3Grammar *g, M3Buffer *out) {
  size_t i, j;
  if (!m3_write(out, "\ndef historyRoot : Digest32 := ") || !digest(out, &g->packet) ||
      !m3_write(out, "\n")) return 0;
  for (i = 0; i < g->nrules; ++i) {
    const M3Rule *r = &g->rules[i];
    if (!r->count || !m3_write(out, "def minedRule%zu : Rule := pack ", i) ||
        !pattern(out, &r->pattern) || !m3_write(out, "\n  (pair (pair ")) return 0;
    for (j = 0; j < r->count; ++j) {
      const M3Example *e = &g->examples[r->support[j]];
      const M3File *f = &g->history.file[e->file];
      if ((j && !m3_write(out, "(cons ")) || !m3_write(out, "(pair (inl (pack ") ||
          !literal(out, f->commit.hex, 20, 1) || !m3_write(out, " refl)) ") ||
          !digest(out, &e->evidence) || !m3_write(out, ")\n    ")) return 0;
    }
    if (!close_list(out, r->count-1) || !m3_write(out, ") (pack %u refl))\n", r->cost))
      return 0;
  }
  if (!m3_write(out, "def minedRules : Grammar := ")) return 0;
  for (i = 0; i < g->nrules; ++i)
    if (!m3_write(out, "(cons minedRule%zu ", i)) return 0;
  return close_list(out, g->nrules) && m3_write(out, "\n");
}

static int key(M3Buffer *out, const char *name, const StoreHash *hash) {
  return m3_write(out, "def %s : Digest32 := ", name) && digest(out, hash) &&
         m3_write(out, "\n");
}

static const char *parameter(const M3Site *site, unsigned slot) {
  if (site->arity <= slot) return "none";
  return site->params[slot].sort == M3_WORD ? "(some wordSort)" : "(some truthSort)";
}

static int operand(M3Buffer *out, const M3Site *site, unsigned index) {
  const M3Atom *a = &site->node.atom[index];
  if (a->form == M3_NAME) return m3_write(out, "(byName %u)", site->slot[index]);
  if (a->form == M3_DEFAULT) return m3_write(out, "(byDefault %u)", (unsigned)a->value);
  if (a->sort == M3_WORD) return m3_write(out, "(byNumber %u)", (unsigned)a->value);
  return m3_write(out, "(byTruth %s)", a->value ? "flagYes" : "flagNo");
}

static int syntax(M3Buffer *out, const M3Atom *a) {
  const char *spelling = a->name;
  char n[16];
  if (a->form != M3_NAME) {
    if (a->sort != M3_TRUTH) {
      int len = snprintf(n, sizeof n, "%u", (unsigned)a->value);
      if (len < 0 || (size_t)len >= sizeof n) return 0;
      spelling = n;
    } else spelling = a->value ? "true" : "false";
  }
  return m3_write(out, "(operandTree ") &&
         literal(out, spelling, strlen(spelling), 0) &&
         m3_write(out, " %s)", a->sort == M3_WORD ? "minedWord" :
                  a->sort == M3_I32 ? "minedDefault" : "minedBool");
}

static int term(M3Buffer *out, const M3Site *site, M3Op op, M3Move move) {
  const char *builder = op == M3_CALL ? "invoke" :
                        op == M3_AND || op == M3_OR ? "predicate" : "ordered";
  return m3_write(out, "(%s %s (pair ", builder, operator_name(op)) &&
         operand(out, site, move == M3_RIGHT || move == M3_SWAP) &&
         m3_write(out, " ") && operand(out, site, move == M3_KEEP || move == M3_RIGHT) &&
         m3_write(out, "))");
}

/* The first answer comes from reparsing the changed file. The remaining
   predictions, in order, must also agree with guest normalization. */
int m3_selected(const M3Grammar *g, const M3Edit *e, M3Buffer *out) {
  const M3Site *a = &e->site, *b = &e->readback;
  const char *name = a->node.function;
  size_t i;
  if (!e->count || !key(out, "frozenFile", &a->source) ||
      !key(out, "frozenSite", &e->anchor) || !key(out, "frozenTree", &a->subtree) ||
      !key(out, "frozenProfile", &e->profile) || !key(out, "candidateFile", &b->source) ||
      !key(out, "candidateTree", &b->subtree)) return 0;
  if (a->node.op == M3_CALL && !key(out, "selectedCallee", &a->callee)) return 0;
  if (!m3_write(out, "def liveEnv : Parameters := pair %s %s\n",
                parameter(a, 0), parameter(a, 1)) ||
      !m3_write(out, "def liveBefore : Node := ") || !term(out, a, a->node.op, M3_KEEP) ||
      !m3_write(out, "\ndef liveAfter : Node := ") || !term(out, b, b->node.op, M3_KEEP) ||
      !m3_write(out, "\ndef readLive : Atom -> Syntax rust := fun atom => flagIf (sameAtom atom ") ||
      !operand(out, a, 0) || !m3_write(out, ") ") || !syntax(out, &a->node.atom[0]) ||
      !m3_write(out, " ") || !syntax(out, &a->node.atom[1]) ||
      !m3_write(out, "\ndef liveReading : Syntax rust := fork rust (leaf rust "
                "(operatorKey (first liveAfter))) (fork rust ") ||
      !syntax(out, &b->node.atom[0]) || !m3_write(out, " ") ||
      !syntax(out, &b->node.atom[1]) ||
      !m3_write(out, ")\ndef liveProgram : Program rust := programAt rust "
                "(revisionAt rust (witness frozenFile) (witness frozenProfile)) "
                "(treeOfNode readLive liveBefore)\n"
                "def liveScope : Context rust liveProgram := scopeAt rust liveProgram ") ||
      !literal(out, name, strlen(name), 0) ||
      !m3_write(out, "\ndef remainingMatches : Matches := ")) return 0;
  for (i = 1; i < e->count; ++i) {
    size_t r = e->matches[i];
    const M3Pattern *p = &g->rules[r].pattern;
    if (!m3_write(out, "(cons (pair minedRule%zu ", r) || !term(out, a, p->to, p->move) ||
        !m3_write(out, ") ")) return 0;
  }
  if (!close_list(out, e->count-1)) return 0;
  return m3_write(out,
      "\ndef loadedPick : Picked liveEnv liveBefore minedRules :=\n"
      "  pack minedRule%zu (pack (pack liveAfter (pair refl refl)) (pack remainingMatches refl))\n"
      "def LiveHole : Type 0 := Sigma (loc : Location rust liveProgram liveScope (resultType liveBefore))\n"
      "  (Path Bytes (siteKey loc) (witness frozenSite))\n"
      "def liveAnchor : LiveHole -> AnchorAt liveProgram liveScope liveBefore := fun loc =>\n"
      "  pair (witness loc) (pair (revision liveProgram) (pair frozenSite frozenTree))\n"
      "law def replayMined : (s : Specification rust) -> (debt : Obligation rust s) ->\n"
      "  (loc : LiveHole) -> (term : ReplacementAt liveProgram liveScope readLive liveBefore liveAfter) ->\n"
      "  Path (Prod (Syntax rust) (Offers liveProgram s))\n"
      "    (pair (treeOfNode readLive liveAfter)\n"
      "      (fromGrammar liveProgram liveScope s debt liveEnv liveBefore (liveAnchor loc)\n"
      "        (some (pack (liveAnchor loc) (pair refl refl))) minedRules loadedPick readLive term))\n"
      "    (pair liveReading (pair debt (succeeded (Prod Rule (Edit rust liveProgram))\n"
      "      (pair minedRule%zu (replace rust liveProgram liveScope (resultType liveBefore)\n"
      "        (witness loc) (witness term)))))) := fun s debt loc term => refl\n",
      e->matches[0], e->matches[0]);
}
