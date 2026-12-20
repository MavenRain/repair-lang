/* A bounded stdin protocol. File creation, tool execution, recording and
   replay all belong to Errand. Every successful command returns data. */
#include "m6/readings.h"

static M1Status input(char **fields, size_t n) {
  static char data[M5_CAP + 1];
  size_t len = fread(data, 1, sizeof data, stdin);
  if (ferror(stdin)) return M1_TOOL;
  if (len > M5_CAP) return M1_BUDGET;
  data[len] = 0;
  return m6_packet(data, len, fields, n);
}

static M1Status tables(const char *mode, Report *out) {
  char *f[4];
  Readings expected, observed;
  int proof = !strcmp(mode, "proof"), review = !strcmp(mode, "request");
  M1Status status = input(f, proof ? 4 : review ? 3 : 2);
  if (status != M1_OK) return status;
  if (proof || review) {
    status = requirement(f[0], f[1], f[2], &expected);
    if (status != M1_OK) return status;
    if (review) return guest_request(&expected, out);
  }
  status = read_directions(f[0], f[proof ? 3 : 1], &observed);
  if (status != M1_OK) return status;
  if (proof) return lean_proof(&expected, &observed, out);
  if (!strcmp(mode, "observed")) return guest_observations(&observed, out);
  if (append_line(out, "%s--\n", f[1]) != M5_OK) return M1_BUDGET;
  return report_windows(&observed, out);
}

static M1Status source_mode(const char *mode, const char *index, Report *out) {
  char *f[10];
  SourcePair p;
  Proposal plan;
  M1Status status;
  unsigned slot = 0;
  int order = !strcmp(mode, "order"), proposal = !strcmp(mode, "plan");
  int rust = !strcmp(mode, "rust"), lean = !strcmp(mode, "lean");
  if (!(order || proposal || rust || lean || !strcmp(mode, "row"))) return M1_UNSUPPORTED;
  if (order ? index != NULL : !number(index, &slot)) return M1_MISMATCH;
  status = input(f, (order || proposal) ? 4 : (rust || lean) ? 5 : 10);
  if (status != M1_OK) return status;
  status = resolve_sources(f[0], f[1], f[2], f[3], &p);
  if (status != M1_OK) return status;
  if (order) return guest_schedule(&p, out);
  if (proposal) {
    status = propose(&p, slot, &plan);
    if (status != M1_OK) return status;
    return append_line(out, "%s", plan.text) == M5_OK ? M1_OK : M1_BUDGET;
  }
  if (rust || lean) return apply_pair(&p, f[4], slot, rust ? S14_RUST : S14_LEAN, out);
  return guest_row(&p, f[4], slot, f[5], f[6], f[7], f[8], f[9], out);
}

static int report(M1Status status, Report *out) {
  const char *why;
  int code;
  switch (status) {
    case M1_OK:
      if (!out->size || out->size > M5_CAP ||
          fwrite(out->data, 1, out->size, stdout) != out->size || fflush(stdout)) return 2;
      return 0;
    case M1_STALE: why = "stale-input"; code = 3; break;
    case M1_BUDGET: why = "budget-exhausted"; code = 6; break;
    case M1_SCOPE: why = "scope"; code = 7; break;
    case M1_OVERLAP: why = "overlap"; code = 7; break;
    case M1_SYNTAX: why = "syntax"; code = 7; break;
    case M1_UNSUPPORTED: why = "unsupported-semantics"; code = 7; break;
    case M1_EXTRACTION: why = "extraction-failed"; code = 5; break;
    case M1_MISMATCH: why = "mismatch"; code = 3; break;
    case M1_TOOL: why = "tool-refusal"; code = 2; break;
    default: return 2;
  }
  return fprintf(stderr, "m6: unresolved %s\n", why) < 0 ? 2 : code;
}

int main(int argc, char **argv) {
  static Report out;
  if (argc < 2 || argc > 3) return report(M1_TOOL, &out);
  if (argc == 2 && (!strcmp(argv[1], "request") || !strcmp(argv[1], "proof") ||
      !strcmp(argv[1], "observed") || !strcmp(argv[1], "trace")))
    return report(tables(argv[1], &out), &out);
  return report(source_mode(argv[1], argc == 3 ? argv[2] : NULL, &out), &out);
}
