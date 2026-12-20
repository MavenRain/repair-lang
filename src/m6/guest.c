/* Generate closed inputs to the frozen laws. No user text becomes a name
   or source term. All values cross the wire as checked finite numbers. */
#include "m6/readings.h"

static int end_list(Report *r, unsigned n) {
  if (append_line(r, "nil") != M5_OK) return 0;
  while (n) {
    if (append_line(r, ")") != M5_OK) return 0;
    --n;
  }
  return 1;
}

static int points(const Readings *obs, unsigned count, Report *r) {
  unsigned i;
  if (count > M6_POINTS) return 0;
  for (i = 0; i < count; ++i) {
    const Direction *p = &obs->calls[i];
    if (append_line(r, "(cons (pair %u %u) ", (unsigned)p->n, (unsigned)p->limit)
        != M5_OK) return 0;
  }
  return end_list(r, count);
}

static M1Status table(const Readings *obs, Report *r) {
  unsigned i, j;
  if (append_line(r, "pair ") != M5_OK) return M1_BUDGET;
  for (i = 0; i < M6_POINTS; ++i) {
    unsigned word = obs->calls[i].bits;
    if (word > 3) return M1_MISMATCH;
    if (append_line(r, "(cons (pair %s %s) ", (word & 1u) ? "flagYes" : "flagNo",
                    (word & 2u) ? "flagYes" : "flagNo") != M5_OK) return M1_BUDGET;
  }
  if (!end_list(r, M6_POINTS) || append_line(r, "\n    ") != M5_OK) return M1_BUDGET;
  for (i = 0; i < M6_ROOTS; ++i) {
    const Window *w = &obs->windows[i];
    if (w->count > M6_FUEL) return M1_MISMATCH;
    if (append_line(r, "(cons (pair ") != M5_OK) return M1_BUDGET;
    for (j = 0; j < w->count; ++j)
      if (append_line(r, "(cons %u ", (unsigned)w->heights[j]) != M5_OK)
        return M1_BUDGET;
    if (!end_list(r, w->count)) return M1_BUDGET;
    if (w->pending) {
      if (append_line(r, " (some %u)) ", (unsigned)w->next) != M5_OK)
        return M1_BUDGET;
    } else if (append_line(r, " none) ") != M5_OK) return M1_BUDGET;
  }
  return end_list(r, M6_ROOTS) && append_line(r, "\n") == M5_OK ? M1_OK : M1_BUDGET;
}

M1Status guest_request(const Readings *obs, Report *r) {
  M1Status status = check_readings(obs);
  if (status != M1_OK) return status;
  if (!r) return M1_MISMATCH;
  if (append_line(r, "\ndef requestCalls : List Bounds :=\n  ") != M5_OK ||
      !points(obs, M6_POINTS, r) ||
      append_line(r, "\ndef requestRoots : List Bounds :=\n  ") != M5_OK ||
      !points(obs, M6_ROOTS, r) ||
      append_line(r, "\ndef requested : Observations :=\n  ") != M5_OK) return M1_BUDGET;
  return table(obs, r);
}

M1Status guest_observations(const Readings *obs, Report *r) {
  M1Status status = check_readings(obs);
  if (status != M1_OK) return status;
  if (!r) return M1_MISMATCH;
  if (append_line(r, "\ndef extracted : Observations :=\n  ") != M5_OK) return M1_BUDGET;
  return table(obs, r);
}

static int pair_text(Report *r, Guards ops) {
  const char *a = guard_name(ops.initial), *b = guard_name(ops.further);
  return a && b && append_line(r, "(pair cmp%s cmp%s)", a, b) == M5_OK;
}

M1Status guest_schedule(const SourcePair *p, Report *r) {
  unsigned i;
  Proposal row;
  M1Status status = propose(p, 0, &row);
  if (status != M1_OK) return status;
  if (!r) return M1_MISMATCH;
  if (append_line(r, "\nlaw def compiledOrder : Path (List Guards)\n"
                     "  (guardSchedule ") != M5_OK ||
      !pair_text(r, row.guards) || append_line(r, ")\n  ") != M5_OK)
    return M1_BUDGET;
  for (i = 0; i < M6_ROWS; ++i) {
    status = propose(p, i, &row);
    if (status != M1_OK) return status;
    if (append_line(r, "(cons ") != M5_OK || !pair_text(r, row.guards) ||
        append_line(r, " ") != M5_OK) return M1_BUDGET;
  }
  return end_list(r, M6_ROWS) && append_line(r, " := refl\n") == M5_OK
      ? M1_OK : M1_BUDGET;
}

static int octets(Report *r, const unsigned char *bytes, size_t size) {
  size_t i = 0;
  unsigned blocks = 0;
  if (size > 32 || append_line(r, "(bytes ") != M5_OK) return 0;
  while (i < size) {
    unsigned j;
    unsigned width = size - i >= 8 ? 8 : 1;
    if (append_line(r, width == 8 ? "(putOctetBlock " : "(cons ") != M5_OK)
      return 0;
    for (j = 0; j < width; ++j)
      if (append_line(r, "%u ", (unsigned)bytes[i++]) != M5_OK) return 0;
    ++blocks;
  }
  return end_list(r, blocks + 1);
}

static int decode_hash(const char *hash, unsigned char out[32]) {
  size_t i;
  const char *hex = "0123456789abcdef";
  if (!hash || strlen(hash) != HASH_CHARS || !valid_hash(hash)) return 0;
  for (i = 0; i < 32; ++i) {
    const char *hi = strchr(hex, hash[7 + i * 2]);
    const char *lo = strchr(hex, hash[8 + i * 2]);
    if (!hi || !lo) return 0;
    out[i] = (unsigned char)((hi - hex) * 16 + (lo - hex));
  }
  return 1;
}

static int key_bytes(Report *r, const char *name, const unsigned char data[32]) {
  return append_line(r, "\ndef %s : Digest32 := pack ", name) == M5_OK &&
         octets(r, data, 32) && append_line(r, " refl\n") == M5_OK;
}

/* Only two fixed language identifiers can fill the template. */
static int declarations(Report *r, const char *language) {
  static const char form[] =
      "def @Spec : Specification @ := frozenSpec @ (witness requestKey) (witness runKey)\n"
      "def @A : Context @ @Before := scopeAt @ @Before (bytes (cons 0 (octets (witness planKey))))\n"
      "def @B : Context @ @Before := scopeAt @ @Before (bytes (cons 1 (octets (witness planKey))))\n"
      "def @Plan : PlanInputs @ @Before @A (first proposed) ->\n"
      "  PlanInputs @ @Before @B (second proposed) -> Coordinated @ @Before :=\n"
      "  prepareGuards @ @Before @A @B proposed\n"
      "def @Debt : (x : PlanInputs @ @Before @A (first proposed)) ->\n"
      "  (y : PlanInputs @ @Before @B (second proposed)) ->\n"
      "  BothPending @ @Before (@Plan x y) @After @Spec :=\n"
      "  fun x y => oweBoth @ @Before (@Plan x y) @After @Spec\n"
      "    (checkWith @ @Spec (witness planKey) harnessKey)\n";
  const char *part = form, *hole;
  while ((hole = strchr(part, '@')) != NULL) {
    if (append_line(r, "%.*s%s", (int)(hole - part), part, language) != M5_OK)
      return 0;
    part = hole + 1;
  }
  return append_line(r, "%s", part) == M5_OK;
}

static int programs(Report *r, S14Language language,
                    const unsigned char before_bytes[32],
                    const unsigned char after_bytes[32]) {
  const char *l = language == S14_RUST ? "rust" : "lean";
  if (append_line(r, "\ndef %sBefore : Program %s := rangeProgram %s ", l, l, l) != M5_OK ||
      !octets(r, before_bytes, 32) ||
      append_line(r, " runKey original\n"
                  "def %sAfter : Program %s := rangeProgram %s ", l, l, l) != M5_OK ||
      !octets(r, after_bytes, 32) ||
      append_line(r, " runKey proposed\n") != M5_OK) return 0;
  return declarations(r, l);
}

M1Status guest_row(const SourcePair *p, const char *plan, unsigned ordinal,
                   const char *rust, const char *lean, const char *locations,
                   const char *request, const char *harness, Report *r) {
  Proposal row;
  Guards old;
  StoreHash plan_hash, rust_after, lean_after;
  unsigned char run_b[32], req_b[32], har_b[32], plan_b[32];
  unsigned char rb_b[32], ra_b[32], lb_b[32], la_b[32];
  M1Status status = read_back(p, plan, ordinal, rust, lean, locations);
  if (status != M1_OK) return status;
  status = propose(p, ordinal, &row);
  if (status != M1_OK) return status;
  if (!r || !digest(plan, strlen(plan), &plan_hash) ||
      !digest(rust, strlen(rust), &rust_after) ||
      !digest(lean, strlen(lean), &lean_after) ||
      !decode_hash(p->revision.tag, run_b) || !decode_hash(request, req_b) ||
      !decode_hash(harness, har_b) || !decode_hash(plan_hash.tag, plan_b) ||
      !decode_hash(p->rust.digest.tag, rb_b) || !decode_hash(rust_after.tag, ra_b) ||
      !decode_hash(p->lean.digest.tag, lb_b) || !decode_hash(lean_after.tag, la_b))
    return M1_MISMATCH;
  old.initial = p->rust.sites[0].op;
  old.further = p->rust.sites[1].op;
  if (!key_bytes(r, "runKey", run_b) || !key_bytes(r, "requestKey", req_b) ||
      !key_bytes(r, "harnessKey", har_b) || !key_bytes(r, "planKey", plan_b) ||
      append_line(r, "\ndef original : Guards := ") != M5_OK || !pair_text(r, old) ||
      append_line(r, "\ndef proposed : Guards := ") != M5_OK || !pair_text(r, row.guards) ||
      append_line(r, "\n") != M5_OK || !programs(r, S14_RUST, rb_b, ra_b) ||
      !programs(r, S14_LEAN, lb_b, la_b)) return M1_BUDGET;
  return append_line(r,
    "\nlaw def connectedGuards : Path Observations\n"
    "  (runRequest proposed requestCalls requestRoots) extracted := refl\n"
    "\nlaw def againstRequest : Path Observations extracted requested := refl\n")
    == M5_OK ? M1_OK : M1_BUDGET;
}
