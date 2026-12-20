/* A progress report is about the submitted declarations alone. The
   embedded library and obligations of an external run are never counted. */
#include <string.h>
#include "guest.h"

typedef struct {
  size_t parsed, typed, proofs;
} Progress;

/* Run the store's proof classifier after the normal checker. It evaluates
   dependent codomains, so isolate its arena, fuel, cache and diagnostic. */
static int progress(const Guest *g, Progress *p, Diag *diag) {
  Machine view = g->machine;
  Arena scratch;
  size_t i, bytes;
  for (i = 0; i < g->decls.count; i++)
    if (g->decls.items[i].origin == ORIGIN_PROGRAM) p->parsed++;
  for (i = 0; i < view.def_count; i++)
    if (view.defs[i].origin == ORIGIN_PROGRAM) p->typed++;
  if (!p->typed) return 1;
  arena_init(&scratch, view.arena->limit_bytes);
  view.arena = &scratch;
  view.diag = diag;
  view.depth = 0;
  view.converted = NULL;
  view.wall_env = NULL;
  view.has_probe = 0;
  view.in_const_check = 0;
  view.quote_expand = 0;
  view.fuel = EVAL_FUEL_STEPS;
  bytes = view.def_count * sizeof *view.defs;
  view.defs = arena_alloc(&scratch, bytes);
  if (!view.defs) {
    arena_release(&scratch);
    return diag_fail(diag, "OOM", NULL, "no space to count checked proofs");
  }
  memcpy(view.defs, g->machine.defs, bytes);
  for (i = 0; i < view.def_count; i++) {
    const DefInfo *d = &view.defs[i];
    if (d->origin != ORIGIN_PROGRAM) continue;
    view.def = d->name;
    if (d->law_only || report_checked_path(&view, d->type)) p->proofs++;
    if (diag->set) {
      if (!diag->line) {
        diag->line = d->line;
        diag->col = d->col;
      }
      break;
    }
  }
  arena_release(&scratch);
  return !diag->set;
}

static const char *hint(const char *code) {
  if (!strcmp(code, "USAGE")) return "Supply one file with langc check --json PROG.";
  if (!strcmp(code, "IO")) return "Check the path and file permissions.";
  if (!strcmp(code, "IO_SIZE")) return "Split the input at declaration boundaries below 1 MiB.";
  if (!strcmp(code, "LEX_NAT_RANGE")) return "Use a decimal word at most 18446744073709551615.";
  if (!strcmp(code, "LEX_CHAR")) return "Check the byte at this position and separate names from numbers.";
  if (!strcmp(code, "PARSE_EXPECT")) return "Supply the expected token. Use def NAME : TYPE := TERM.";
  if (!strcmp(code, "NAME_UNKNOWN")) return "Check the spelling and define the name before its first use.";
  if (!strcmp(code, "REFUSE_NAME")) return "Choose a fresh identifier outside the reserved domain.";
  if (!strcmp(code, "REFUSE_DATA")) return "Use the closed domain or a combination of its existing types.";
  if (!strcmp(code, "REFUSE_REC")) return "Use a structural fold or a checked finite iteration.";
  if (!strcmp(code, "REFUSE_AXIOM")) return "Provide a checked definition with a body.";
  if (!strcmp(code, "REFUSE_AUTHORITY")) return "Use an authorized adapter input or pass the witness as a parameter.";
  if (!strcmp(code, "LAW_TYPE")) return "Conclude the law with Path or PathP after its parameters.";
  if (!strcmp(code, "PATH_END")) return "Compare the endpoints and correct the implementation or proof. Keep the claim fixed.";
  if (!strcmp(code, "DIM_KIND")) return "Use I for equality, D for directed steps and filling for path inversion.";
  if (!strcmp(code, "FIN_RANGE")) return "Use a label strictly below the Fin bound.";
  if (!strcmp(code, "REFUSE_TRAP")) return "Check the operand bounds. Use addFits or mulFits for dynamic arithmetic.";
  if (!strcmp(code, "REFUSE_PARTIAL")) return "Use nonZero and handle the missing divisor explicitly.";
  if (!strcmp(code, "REFUSE_TARGET") || !strcmp(code, "REFUSE_WASM"))
    return "Reduce scalar exports to bounded word operations and branches.";
  if (!strcmp(code, "TYPE_INFER")) return "Give the term an explicit type in a definition or binder.";
  if (!strncmp(code, "TYPE_", 5)) return "Check the expected type, arguments and dependent indices at this definition.";
  if (strstr(code, "LIMIT") || strstr(code, "BUDGET") || strstr(code, "DEPTH") ||
      strstr(code, "FUEL") || !strcmp(code, "OOM"))
    return "Reduce nesting or work per definition and check the published resource bounds.";
  return "Check the named rule in the kernel guide and isolate the failing term.";
}

/* Compiler text is ASCII. Even a path containing arbitrary bytes must
   produce one valid JSON line. */
int json_quote(FILE *out, const char *text) {
  const unsigned char *s = (const unsigned char *)text;
  if (fputc('"', out) == EOF) return 0;
  for (; *s; s++) {
    if (*s < 32 || *s >= 127) {
      if (fprintf(out, "\\u%04x", (unsigned)*s) < 0) return 0;
    } else {
      if ((*s == '"' || *s == '\\') && fputc('\\', out) == EOF) return 0;
      if (fputc(*s, out) == EOF) return 0;
    }
  }
  return fputc('"', out) != EOF;
}

static int diagnostic(FILE *out, const Diag *d) {
  return fputs("{\"code\":", out) >= 0 && json_quote(out, d->code) &&
         fputs(",\"def\":", out) >= 0 && json_quote(out, d->def) &&
         fprintf(out, ",\"line\":%d,\"col\":%d,\"message\":", d->line, d->col) > 0 &&
         json_quote(out, d->msg) && fputs(",\"hint\":", out) >= 0 &&
         json_quote(out, hint(d->code)) && fputc('}', out) != EOF;
}

int guest_report(const Guest *g, Diag *diag, int status, FILE *out) {
  Progress p = {0};
  Diag count_error;
  int complete, prior = status;
  diag_init(&count_error);
  complete = progress(g, &p, &count_error);
  if (!complete && !status) {
    *diag = count_error;
    status = 2;
  }
  if (fprintf(out, "{\"schema\":\"repair-check-v1\",\"ok\":%s,"
              "\"counts\":{\"parsed\":%zu,\"typed\":%zu,\"laws_discharged\":%zu},"
              "%s\"diagnostics\":[", status ? "false" : "true", p.parsed, p.typed, p.proofs,
              complete ? "" : "\"counts_complete\":false,") < 0 ||
      (status && !diagnostic(out, diag)) ||
      (!complete && prior && (fputc(',', out) == EOF || !diagnostic(out, &count_error))) ||
      fputs("]}\n", out) < 0) return 2;
  return status;
}
