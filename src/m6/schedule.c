#include "m6/m6.h"

static const char *const tokens[M6_CHOICES] = {"<", "<=", ">", ">=", "==", "!="};
static const char *const names[M6_CHOICES] = {"Lt", "Le", "Gt", "Ge", "Eq", "Ne"};

const char *guard_text(Guard op) {
  return (unsigned)op < M6_CHOICES ? tokens[op] : NULL;
}

const char *guard_name(Guard op) {
  return (unsigned)op < M6_CHOICES ? names[op] : NULL;
}

int guard_at(const char *s, Guard *out) {
  unsigned i;
  if (!s || !out) return 0;
  for (i = 0; i < M6_CHOICES; ++i)
    if (!strcmp(s, tokens[i])) {
      *out = (Guard)i;
      return 1;
    }
  return 0;
}

int same_guards(Guards a, Guards b) {
  return a.initial == b.initial && a.further == b.further;
}

M1Status schedule(Guards base, unsigned ordinal, Guards *out) {
  static const Guard order[M6_CHOICES] = {NE, LT, LE, EQ, GT, GE};
  Guard first[M6_CHOICES], second[M6_CHOICES];
  unsigned i, a = 0, b = 0;
  Guards row = base;
  if (ordinal >= M6_ROWS) return M1_BUDGET;
  if (!out || !guard_name(base.initial) || !guard_name(base.further))
    return M1_UNSUPPORTED;
  for (i = 0; i < M6_CHOICES; ++i) {
    if (order[i] != base.initial) first[a++] = order[i];
    if (order[i] != base.further) second[b++] = order[i];
  }
  if (a != 5 || b != 5) return M1_TOOL;
  if (ordinal > 10) {
    row.initial = first[(ordinal - 11) / 5];
    row.further = second[(ordinal - 11) % 5];
  } else if (ordinal > 5) row.further = second[ordinal - 6];
  else if (ordinal) row.initial = first[ordinal - 1];
  *out = row;
  return M1_OK;
}
