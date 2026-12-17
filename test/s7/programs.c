/* Compile real guest variants. A successful scalar check alone must not
   grant an entry point, a budget, or authority to skip a host guard. */
#include "roles/compiler.h"
#include "front/front.h"
#include <stdio.h>
#include <string.h>

static char source[SOURCE_MAX_BYTES + 1], variant[SOURCE_MAX_BYTES + 1];

static int check(const char *label, const char *want) {
  Arena a;
  Diag diag;
  RoleBuild build;
  int ok, matched;
  arena_init(&a, (size_t)1 << 30);
  diag_init(&diag);
  ok = role_compile(&a, variant, strlen(variant), &build, &diag);
  matched = want ? !ok && diag.set && !strcmp(diag.code, want) : ok && !diag.set;
  if (!matched) {
    fprintf(stderr, "S7 %s: expected %s, got %s\n", label,
            want ? want : "success", diag.set ? diag.code : ok ? "success" : "failure");
    if (diag.set) diag_print(&diag, stderr);
  }
  arena_release(&a);
  return matched;
}

static int change(const char *from, const char *to, const char *extra) {
  const char *s = source, *p;
  size_t n = 0, old = strlen(from), len = strlen(to);
  if (!old || !strstr(s, from)) return 0;
  while ((p = strstr(s, from)) != NULL) {
    size_t part = (size_t)(p - s);
    if (part > SOURCE_MAX_BYTES - n || len > SOURCE_MAX_BYTES - n - part) return 0;
    memcpy(variant + n, s, part);
    n += part;
    memcpy(variant + n, to, len);
    n += len;
    s = p + old;
  }
  len = strlen(s);
  if (len > SOURCE_MAX_BYTES - n || strlen(extra) > SOURCE_MAX_BYTES - n - len) return 0;
  memcpy(variant + n, s, len);
  memcpy(variant + n + len, extra, strlen(extra) + 1);
  return 1;
}

static int cases(void) {
  int ok = 1;
  ok &= change("def searchBudget", "def searchBudget", "\n-- Equivalent source.\n") &&
        check("checked source", NULL);
  ok &= change("law def wholeSearch", "law def otherSearch", "") &&
        check("no replay law", "REFUSE_ROLE");
  ok &= change("law def wholeSearch", "law def otherSearch",
               "\nlaw def wholeSearch : Path CmpOp cmpGt cmpGt := refl\n") &&
        check("disconnected law", "REFUSE_ROLE");
  ok &= change("searchBudget", "localBudget", "\ndef searchBudget : Fin 7 := 5\n") &&
        check("incorrect quota", "REFUSE_BUDGET");
  ok &= change("searchBudget", "localBudget", "\ndef searchBudget : Nat := 6\n") &&
        check("unproved quota", "REFUSE_BUDGET");
  ok &= change("searchGrammar", "localOrder", "\ndef searchGrammar : List CmpOp := nil\n") &&
        check("omitted grammar", "REFUSE_ROLE");
  ok &= change("roleSearch", "otherSearch", "") &&
        check("missing entry", "REFUSE_ROLE");
  ok &= change("roleSearch", "otherSearch", "\ndef roleSearch : Nat -> Nat := fun x => x\n") &&
        check("wrong signature", "REFUSE_ROLE");
  ok &= change("roleSearch", "otherSearch",
      "\ndef roleSearch : Flag -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat -> Nat :=\n"
      " fun i j k l m n a b c d e f => otherSearch (flagIf i 1 0) j k l m n a b c d e f\n") &&
      check("flag in word slot", "REFUSE_ROLE");
  ok &= change("(flagIf (natEq slot 6) (replyWord exhausted) (orderAt slot))",
               "(flagIf (natEq slot 6) (replyWord exhausted) (flagIf (natEq slot 7) slot (orderAt slot)))", "") &&
        check("raw answer", "REFUSE_TARGET");
  ok &= change("(flagIf (natEq slot 6) (replyWord exhausted) (orderAt slot))",
               "(flagIf (natEq slot 6) (replyWord exhausted) (flagIf (natEq slot 7) 17 (orderAt slot)))", "") &&
        check("bad label", "REFUSE_TARGET");
  ok &= change("(flagIf (natEq slot 6) (replyWord exhausted) (orderAt slot))",
               "(flagIf (natEq slot 6) (replyWord exhausted) (flagIf (natEq slot 7) (natAdd slot 1) (orderAt slot)))", "") &&
        check("unproved addition", "REFUSE_TRAP");
  ok &= change("(flagIf (natEq slot 6) (replyWord exhausted) (orderAt slot))",
               "(flagIf (natEq slot 6) (replyWord exhausted) (flagIf (natEq slot 7) (natSub slot 1) (orderAt slot)))", "") &&
        check("unsupported residual", "REFUSE_TARGET");
  ok &= change("flagIf (natEq fuel (finValue 7 searchBudget))",
               "flagIf (flagIf (natEq fuel 0) flagYes (natEq fuel (finValue 7 searchBudget)))", "") &&
        check("hidden budget bypass", "PATH_END");
  ok &= change("flagIf (natEq bound 1)", "flagIf (natEq bound 0)", "") &&
        check("stale binding", "PATH_END");
  ok &= change("flagIf (natEq preflight (replyWord refuted))",
               "flagIf (natEq preflight (replyWord witnessed))", "") &&
        check("passing preflight", "PATH_END");
  return ok;
}

int main(int argc, char **argv) {
  FILE *f;
  size_t n;
  int valid;
  if (argc != 2 || !(f = fopen(argv[1], "rb"))) return 2;
  n = fread(source, 1, sizeof source, f);
  valid = feof(f) && !ferror(f) && n && n <= SOURCE_MAX_BYTES && !memchr(source, 0, n);
  if (fclose(f) || !valid) return 2;
  source[n] = 0;
  if (!cases()) return 1;
  return puts("S7: guest laws, entry signatures, budget, guards and residual controls passed") < 0 ? 2 : 0;
}
