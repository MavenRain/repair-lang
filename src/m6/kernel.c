#include "m6/readings.h"

/* Emit only checked unsigned values and fixed names. The expected property
   and all examples are in the reviewed harness, independent of the edit. */
static M1Status observation(const Readings *r, Report *out) {
  unsigned i, j;
  if (append_line(out, "([") != M5_OK) return M1_BUDGET;
  for (i = 0; i < M6_POINTS; ++i)
    if (append_line(out, "%s%u", i ? ", " : "", r->calls[i].bits) != M5_OK)
      return M1_BUDGET;
  if (append_line(out, "],\n   [") != M5_OK) return M1_BUDGET;
  for (i = 0; i < M6_ROOTS; ++i) {
    const Window *w = &r->windows[i];
    if (w->count > M6_FUEL) return M1_MISMATCH;
    if (append_line(out, "%s([", i ? ", " : "") != M5_OK) return M1_BUDGET;
    for (j = 0; j < w->count; ++j)
      if (append_line(out, "%s%u", j ? ", " : "", (unsigned)w->heights[j]) != M5_OK)
        return M1_BUDGET;
    if (w->pending) {
      if (append_line(out, "], some %u)", (unsigned)w->next) != M5_OK) return M1_BUDGET;
    } else if (append_line(out, "], none)") != M5_OK) return M1_BUDGET;
  }
  return append_line(out, "])") == M5_OK ? M1_OK : M1_BUDGET;
}

M1Status lean_proof(const Readings *required, const Readings *observed, Report *out) {
  unsigned i;
  int equal = 1;
  M1Status status;
  if (!out) return M1_MISMATCH;
  status = check_readings(required);
  if (status != M1_OK) return status;
  status = check_readings(observed);
  if (status != M1_OK) return status;
  for (i = 0; i < M6_POINTS; ++i) {
    const Direction *a = &required->calls[i], *b = &observed->calls[i];
    if (a->n != b->n || a->limit != b->limit) return M1_MISMATCH;
    if (a->bits != b->bits) equal = 0;
  }
  if (append_line(out, "\nnamespace Review\n\nexample : calls = [") != M5_OK)
    return M1_BUDGET;
  for (i = 0; i < M6_POINTS; ++i) {
    const Direction *a = &required->calls[i];
    if (append_line(out, "%s(%u, %u)", i ? ", " : "",
                    (unsigned)a->n, (unsigned)a->limit) != M5_OK) return M1_BUDGET;
  }
  if (append_line(out, "] := by rfl\nexample : required =\n  ") != M5_OK)
    return M1_BUDGET;
  status = observation(required, out);
  if (status != M1_OK) return status;
  if (append_line(out, " := by rfl\n\ntheorem connected : readings =\n  ") != M5_OK)
    return M1_BUDGET;
  status = observation(observed, out);
  if (status != M1_OK) return status;
  if (append_line(out, " := by rfl\n\ntheorem verdict : %s\n"
      "#print axioms connected\n#print axioms verdict\n\nend Review\n",
      equal ? "readings = required := by rfl" :
              "Not (readings = required) := by decide +kernel") != M5_OK) return M1_BUDGET;
  return M1_OK;
}
