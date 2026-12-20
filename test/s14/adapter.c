#include "m6/readings.h"
#include <stdlib.h>

static int require(int ok, const char *name) {
  if (!ok && fprintf(stderr, "failed %s\n", name) < 0) return 0;
  return ok;
}

static int schedule_cases(void) {
  unsigned a, b, i;
  for (a = 0; a < M6_CHOICES; ++a) {
    for (b = 0; b < M6_CHOICES; ++b) {
      unsigned seen[M6_CHOICES][M6_CHOICES] = {{0}};
      Guards original = {(Guard)a, (Guard)b}, next;
      for (i = 0; i < M6_ROWS; ++i) {
        unsigned cost;
        if (schedule(original, i, &next) != M1_OK ||
            (unsigned)next.initial >= M6_CHOICES ||
            (unsigned)next.further >= M6_CHOICES) return 0;
        if (seen[next.initial][next.further]++) return 0;
        cost = (unsigned)(next.initial != original.initial) +
               (unsigned)(next.further != original.further);
        if (cost != (unsigned)(i > 0) + (unsigned)(i > 10)) return 0;
        if (i && i <= 5 && next.further != original.further) return 0;
        if (i > 5 && i <= 10 && next.initial != original.initial) return 0;
      }
      if (schedule(original, 36, &next) != M1_BUDGET) return 0;
    }
  }
  return 1;
}

static int read_input(const char *path, char *data, size_t cap) {
  FILE *f = fopen(path, "rb");
  size_t n;
  int ok;
  if (!f) return 0;
  n = fread(data, 1, cap, f);
  ok = !ferror(f) && n && n < cap && !memchr(data, 0, n);
  if (fclose(f) || !ok) return 0;
  data[n] = 0;
  return 1;
}

static int format_shifted(const Scope *base, Guards ops, char *out, size_t cap) {
  const GuardSite *a = &base->sites[0], *b = &base->sites[1];
  const char *ta = guard_text(ops.initial), *tb = guard_text(ops.further);
  size_t old0 = a->token.end - a->token.start, new0 = strlen(ta);
  size_t old1 = b->token.end - b->token.start, new1 = strlen(tb);
  int n;
  if (!ta || !tb) return 0;
  n = snprintf(
      out, cap,
      "initial\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%s\t%zu\t%zu\t%zu\t%zu\t%s\t"
      "%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n"
      "further\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%s\t%zu\t%zu\t%zu\t%zu\t%s\t"
      "%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n",
      a->decl.start, a->decl.end + new0 - old0,
      a->selection.start, a->selection.end,
      a->tree.start, a->tree.end + new0 - old0,
      condition_type(S14_LEAN, ops.initial),
      a->condition.start, a->condition.end + new0 - old0,
      a->token.start, a->token.start + new0, ta,
      a->left.binding.start, a->left.binding.end,
      a->right.binding.start, a->right.binding.end,
      a->left.annotation.start, a->left.annotation.end,
      a->left.use.start, a->left.use.end,
      a->right.use.start + new0 - old0, a->right.use.end + new0 - old0,
      b->decl.start + new0 - old0, b->decl.end + new0 + new1 - old0 - old1,
      b->selection.start + new0 - old0, b->selection.end + new0 - old0,
      b->tree.start + new0 - old0, b->tree.end + new0 + new1 - old0 - old1,
      condition_type(S14_LEAN, ops.further),
      b->condition.start + new0 - old0, b->condition.end + new0 + new1 - old0 - old1,
      b->token.start + new0 - old0, b->token.start + new0 - old0 + new1, tb,
      b->left.binding.start + new0 - old0, b->left.binding.end + new0 - old0,
      b->right.binding.start + new0 - old0, b->right.binding.end + new0 - old0,
      b->left.annotation.start + new0 - old0, b->left.annotation.end + new0 - old0,
      b->left.use.start + new0 - old0, b->left.use.end + new0 - old0,
      b->right.use.start + new0 + new1 - old0 - old1,
      b->right.use.end + new0 + new1 - old0 - old1);
  return n > 0 && (size_t)n < cap;
}

static int site_cases(SourcePair *p, const char *sites) {
  Scope copy = p->lean;
  GuardSite tmp;
  char full[M6_LOCATIONS], bad_src[M1_SOURCE_CAP + 1];
  static const char *const bad[] = {
    "", "\n",
    "initial\t0\t8193\t1\t2\t3\t4\tProp\t5\t6\t7\t8\t>\t9\t10\t11\t12\t13\t14\t15\t16\t17\t18\n"
    "further\t20\t30\t21\t22\t23\t24\tProp\t25\t26\t27\t28\t>=\t29\t30\t31\t32\t33\t34\t35\t36\t37\t38\n",
    "initial\t00\t10\t1\t2\t3\t4\tProp\t5\t6\t7\t8\t>\t9\t10\t11\t12\t13\t14\t15\t16\t17\t18\n"
    "further\t20\t30\t21\t22\t23\t24\tProp\t25\t26\t27\t28\t>=\t29\t30\t31\t32\t33\t34\t35\t36\t37\t38\n",
    "initial\t4294967296\t7\t1\t2\t3\t4\tProp\t5\t6\t7\t8\t>\t9\t10\t11\t12\t13\t14\t15\t16\t17\t18\n"
    "further\t20\t30\t21\t22\t23\t24\tProp\t25\t26\t27\t28\t>=\t29\t30\t31\t32\t33\t34\t35\t36\t37\t38\n",
    "other\t151\t223\t155\t162\t190\t223\tProp\t193\t202\t195\t196\t>\t164\t165\t166\t171\t174\t180\t193\t194\t197\t202\n"
    "further\t274\t347\t278\t285\t313\t347\tProp\t316\t326\t318\t320\t>=\t287\t288\t289\t294\t297\t303\t316\t317\t321\t326\n"
  };
  size_t i;
  GuardSite fields[2];
  for (i = 0; i < sizeof bad / sizeof bad[0]; ++i)
    if (lean_sites(bad[i], fields) == M1_OK) return 0;
  if (strlen(sites) + 2 >= sizeof full) return 0;
  memcpy(full, sites, strlen(sites) + 1);
  strcat(full, "\n");
  if (lean_sites(full, fields) != M1_SCOPE) return 0;
  copy.sites[1] = copy.sites[0];
  if (check_sites(&copy) != M1_OVERLAP) return 0;
  copy = p->lean;
  copy.sites[0].left.use = copy.sites[1].left.use;
  if (check_sites(&copy) != M1_SCOPE) return 0;
  copy = p->rust;
  copy.sites[0].right.annotation = copy.sites[0].left.annotation;
  if (check_sites(&copy) != M1_SCOPE) return 0;
  copy = p->lean;
  tmp = copy.sites[0];
  copy.sites[0] = copy.sites[1];
  copy.sites[1] = tmp;
  if (check_sites(&copy) != M1_OVERLAP) return 0;
  copy = p->lean;
  ++copy.sites[0].token.end;
  if (check_sites(&copy) != M1_SCOPE) return 0;
  copy = p->lean;
  copy.sites[1].token.end = SIZE_MAX;
  if (check_sites(&copy) != M1_SCOPE) return 0;
  copy = p->rust;
  memcpy(bad_src, copy.source.data, copy.source.len);
  bad_src[0] = (char)0xff;
  copy.source.data = (const unsigned char *)bad_src;
  if (check_sites(&copy) != M1_UNSUPPORTED) return 0;
  bad_src[0] = '\0';
  return check_sites(&copy) == M1_UNSUPPORTED;
}

static int type_labels(const Proposal *p) {
  char fields[128];
  Guard op = p->guards.initial;
  const char *lean = strstr(p->text, "\"lean\":[");
  const char *type = op == EQ || op == NE ? "Bool" : "Prop";
  int n = snprintf(fields, sizeof fields,
                   "\"condition\":[193,202],\"conditionType\":\"Prop\","
                   "\"replacementConditionType\":\"%s\"", type);
  return n > 0 && (size_t)n < sizeof fields && lean &&
         strstr(lean, "\"node\":\"termIfThenElse\",\"expression\":[190,223]") &&
         strstr(lean, fields) && strstr(lean, "\"result\":\"Bool\"");
}

static int edits(SourcePair *pair) {
  static Report rust, lean;
  char shifted[M6_LOCATIONS];
  Proposal plan;
  SourcePair other;
  char *word;
  unsigned i;
  for (i = 0; i < M6_ROWS; ++i) {
    if (propose(pair, i, &plan) != M1_OK || !type_labels(&plan) ||
        apply_pair(pair, plan.text, i, S14_RUST, &rust) != M1_OK ||
        apply_pair(pair, plan.text, i, S14_LEAN, &lean) != M1_OK ||
        !strstr(rust.data, "pub fn spare(n: u32, limit: u32) -> bool { n > limit }") ||
        !strstr(lean.data, "def spare (n limit : UInt32) : Bool := if n > limit then true else false") ||
        !strstr(lean.data, "Preserve this space between the two edits.") ||
        !strstr(rust.data, "Preserve this space between the two edits.")) return 0;
    if (!format_shifted(&pair->lean, plan.guards, shifted, sizeof shifted) ||
        read_back(pair, plan.text, i, rust.data, lean.data, shifted) != M1_OK) return 0;
    if (!i || i == 35) {
      word = strstr(rust.data, "Preserve");
      if (!word) return 0;
      *word = 'p';
      if (read_back(pair, plan.text, i, rust.data, lean.data, shifted) != M1_MISMATCH) return 0;
    }
    other = *pair;
    if (!digest("stale", 5, &other.revision)) return 0;
    rust.size = 73;
    if (apply_pair(&other, plan.text, i, S14_RUST, &rust) != M1_STALE ||
        rust.size != 73 || apply_pair(pair, plan.text, (i + 1) % M6_ROWS,
                                     S14_RUST, &rust) != M1_STALE) return 0;
    other = *pair;
    other.lean.sites[1].decl = other.lean.sites[0].decl;
    if (apply_pair(&other, plan.text, i, S14_LEAN, &lean) != M1_OVERLAP) return 0;
    word = strstr(plan.text, "UInt32");
    if (!word) return 0;
    word[5] = '4';
    if (apply_pair(pair, plan.text, i, S14_RUST, &rust) != M1_STALE ||
        apply_pair(pair, plan.text, i, S14_LEAN, &lean) != M1_STALE) return 0;
  }
  return 1;
}

static int change(char *data, const char *match, size_t index, char value) {
  char *at = strstr(data, match);
  if (!at || index >= strlen(match)) return 0;
  at[index] = value;
  return 1;
}

static int stale_sources(SourcePair *pair, const char *rust, const char *lean, const char *sites) {
  static Report edit;
  char left[M1_SOURCE_CAP + 1], right[M1_SOURCE_CAP + 1];
  SourcePair other;
  Proposal plan;
  if (propose(pair, 0, &plan) != M1_OK ||
      resolve_sources("bad", rust, lean, sites, &other) != M1_STALE ||
      apply_pair(pair, plan.text, 0, (S14Language)99, &edit) != M1_UNSUPPORTED)
    return 0;
  memcpy(left, rust, strlen(rust) + 1);
  memcpy(right, lean, strlen(lean) + 1);
  if (!change(left, "Preserve", 0, 'p') || !change(right, "Preserve", 0, 'p') ||
      resolve_sources(pair->revision.tag, left, right, sites, &other) != M1_OK ||
      apply_pair(&other, plan.text, 0, S14_RUST, &edit) != M1_STALE ||
      apply_pair(&other, plan.text, 0, S14_LEAN, &edit) != M1_STALE ||
      read_back(pair, plan.text, 0, rust, right, sites) != M1_MISMATCH) return 0;
  if (!change(left, "initial(n: u32", 11, 'i') ||
      !change(right, "initial (n limit : UInt32", 24, '4') ||
      resolve_sources(pair->revision.tag, left, lean, sites, &other) != M1_SCOPE ||
      resolve_sources(pair->revision.tag, rust, right, sites, &other) != M1_SCOPE)
    return 0;
  if (strlen(sites) >= sizeof left) return 0;
  memcpy(left, sites, strlen(sites) + 1);
  if (!change(left, "Prop", 0, 'B') || !change(left, "Brop", 1, 'o') ||
      !change(left, "Boop", 3, 'l') || resolve_sources(pair->revision.tag, rust, lean, left, &other) != M1_SCOPE) return 0;
  return 1;
}

static int bad_points(char *calls, char *table) {
  Readings unused;
  char saved;
  size_t i, size = strlen(table);
  for (i = 0; i < size; ++i) {
    saved = table[i];
    table[i] = 0;
    if (read_directions(calls, table, &unused) != M1_MISMATCH) return 0;
    table[i] = saved;
  }
  if (!change(table, "0,0\t0", 4, '1') ||
      read_directions(calls, table, &unused) != M1_MISMATCH ||
      !change(table, "0,0\t1", 4, '0') || !change(table, "1,0\t1", 4, '3') ||
      read_directions(calls, table, &unused) != M1_MISMATCH ||
      !change(table, "1,0\t3", 4, '1') || !change(table, "2,2\t1", 4, '4') ||
      read_directions(calls, table, &unused) != M1_MISMATCH ||
      !change(table, "2,2\t4", 4, '1')) return 0;
  if (!change(calls, "5,0\n", 0, '9') ||
      read_directions(calls, table, &unused) != M1_MISMATCH ||
      !change(table, "5,0\t", 0, '9') ||
      read_directions(calls, table, &unused) != M1_UNSUPPORTED ||
      !change(calls, "9,0\n", 0, '3') || !change(table, "9,0\t", 0, '3') ||
      read_directions(calls, table, &unused) != M1_MISMATCH) return 0;
  return 1;
}

static int readings(char **paths) {
  static Report report;
  char calls[331], table[361], windows[1024];
  Readings r, copy;
  if (!read_input(paths[0], calls, sizeof calls) ||
      !read_input(paths[1], table, sizeof table) ||
      !read_input(paths[2], windows, sizeof windows) ||
      requirement(calls, table, windows, &r) != M1_OK ||
      r.windows[6].count != M6_FUEL || !r.windows[6].pending || r.windows[6].next != 2 ||
      report_windows(&r, &report) != M1_OK || strcmp(report.data, windows) ||
      !change(windows, "6,5,4,3\t2", 8, '1') ||
      requirement(calls, table, windows, &copy) != M1_MISMATCH ||
      !require(bad_points(calls, table), "missing, partial, invalid and duplicate calls"))
    return 0;
  copy = r;
  copy.windows[6].next = 1;
  report.size = 0;
  if (!require(lean_proof(&r, &copy, &report) == M1_MISMATCH && !report.size,
               "do not certify an incorrect next height") ||
      guest_observations(&copy, &report) != M1_MISMATCH ||
      report_windows(&copy, &report) != M1_MISMATCH) return 0;
  copy = r;
  copy.calls[8].bits = 4;
  if (guest_request(&copy, &report) != M1_MISMATCH) return 0;
  copy = r;
  copy.windows[0].pending = 1;
  if (report_windows(&copy, &report) != M1_MISMATCH) return 0;
  return 1;
}

static int wire_cases(void) {
  static Report rep;
  char buf[64], *fields[3];
  const char *framed = "0:8:a\nM5\nb\n!3:end";
  rep.size = M5_CAP - 2;
  rep.data[rep.size] = '\0';
  if (append_line(&rep, "12345") != M5_LIMIT || rep.size != M5_CAP - 2 ||
      rep.data[rep.size] != '\0') return 0;
  memcpy(buf, framed, strlen(framed) + 1);
  if (m6_packet(buf, strlen(framed), fields, 3) != M1_OK ||
      strcmp(fields[0], "") || strcmp(fields[1], "a\nM5\nb\n!") ||
      strcmp(fields[2], "end")) return 0;
  memcpy(buf, "00:", 4);
  if (m6_packet(buf, 3, fields, 1) != M1_MISMATCH) return 0;
  memcpy(buf, "1:a1:b", 7);
  if (m6_packet(buf, 6, fields, 1) != M1_MISMATCH) return 0;
  memcpy(buf, "2:a", 4);
  if (m6_packet(buf, 3, fields, 1) != M1_MISMATCH) return 0;
  memcpy(buf, "3:a\0b", 6);
  if (m6_packet(buf, 5, fields, 1) != M1_MISMATCH) return 0;
  return m6_packet(buf, (size_t)M5_CAP + 1, fields, 1) == M1_BUDGET;
}

static int emission_cases(const SourcePair *pair, const char *rust, const char *lean,
                          const char *sites, char **paths) {
  static Report report, rust_out, lean_out;
  char calls[331], table[361], windows[1024], shifted[M6_LOCATIONS];
  char big_rust[M1_SOURCE_CAP + 1], big_lean[M1_SOURCE_CAP + 1];
  Readings r, other;
  Proposal plan;
  StoreHash req_hash, har_hash;
  SourcePair big_pair;
  size_t rlen = strlen(rust), llen = strlen(lean);
  if (!read_input(paths[0], calls, sizeof calls) ||
      !read_input(paths[1], table, sizeof table) ||
      !read_input(paths[2], windows, sizeof windows) ||
      requirement(calls, table, windows, &r) != M1_OK ||
      !digest("request", 7, &req_hash) || !digest("harness", 7, &har_hash))
    return 0;
  other = r;
  other.calls[1].n = 99;
  report.size = 0;
  if (lean_proof(&r, &other, &report) != M1_MISMATCH || report.size != 0) return 0;
  if (lean_proof(&r, &r, &report) != M1_OK ||
      !strstr(report.data, "theorem connected : readings =") ||
      !strstr(report.data, "theorem verdict : readings = required := by rfl\n")) return 0;
  other = r;
  if (!change(table, "1,1\t1", 4, '0') || read_directions(calls, table, &other) != M1_OK)
    return 0;
  report.size = 0;
  if (lean_proof(&r, &other, &report) != M1_OK ||
      !strstr(report.data, "theorem verdict : Not (readings = required) := by decide +kernel\n"))
    return 0;
  if (guest_schedule(pair, NULL) != M1_MISMATCH) return 0;
  report.size = 0;
  if (guest_schedule(pair, &report) != M1_OK ||
      !strstr(report.data, "law def compiledOrder : Path (List Guards)")) return 0;
  report.size = 0;
  if (guest_request(&r, &report) != M1_OK ||
      !strstr(report.data, "def requestCalls : List Bounds :=") ||
      !strstr(report.data, "def requested : Observations :=")) return 0;
  report.size = 0;
  if (guest_observations(&r, &report) != M1_OK ||
      !strstr(report.data, "def extracted : Observations :=")) return 0;
  if (propose(pair, 35, &plan) != M1_OK ||
      apply_pair(pair, plan.text, 35, S14_RUST, &rust_out) != M1_OK ||
      apply_pair(pair, plan.text, 35, S14_LEAN, &lean_out) != M1_OK ||
      !format_shifted(&pair->lean, plan.guards, shifted, sizeof shifted)) return 0;
  report.size = 0;
  if (guest_row(pair, plan.text, 35, rust_out.data, lean_out.data, shifted,
                "bad-hash", har_hash.tag, &report) != M1_MISMATCH || report.size != 0)
    return 0;
  report.size = M5_CAP - 16;
  if (guest_row(pair, plan.text, 35, rust_out.data, lean_out.data, shifted,
                req_hash.tag, har_hash.tag, &report) != M1_BUDGET) return 0;
  report.size = 0;
  if (guest_row(pair, plan.text, 35, rust_out.data, lean_out.data, shifted,
                req_hash.tag, har_hash.tag, &report) != M1_OK ||
      !strstr(report.data, "def rustBefore : Program rust :=") ||
      !strstr(report.data, "def leanAfter : Program lean :=") ||
      !strstr(report.data, "law def againstRequest : Path Observations extracted requested := refl"))
    return 0;
  if (rlen + 2050 > M1_SOURCE_CAP || llen + 2050 > M1_SOURCE_CAP) return 0;
  memcpy(big_rust, rust, rlen);
  memcpy(big_rust + rlen, "\n// ", 4);
  memset(big_rust + rlen + 4, 'x', 2000);
  big_rust[rlen + 2004] = '\n';
  big_rust[rlen + 2005] = '\0';
  memcpy(big_lean, lean, llen);
  memcpy(big_lean + llen, "\n-- ", 4);
  memset(big_lean + llen + 4, 'x', 2000);
  big_lean[llen + 2004] = '\n';
  big_lean[llen + 2005] = '\0';
  if (resolve_sources(pair->revision.tag, big_rust, big_lean, sites, &big_pair) != M1_OK ||
      propose(&big_pair, 35, &plan) != M1_OK ||
      apply_pair(&big_pair, plan.text, 35, S14_RUST, &rust_out) != M1_OK ||
      apply_pair(&big_pair, plan.text, 35, S14_LEAN, &lean_out) != M1_OK) return 0;
  report.size = 0;
  if (guest_row(&big_pair, plan.text, 35, rust_out.data, lean_out.data, shifted,
                req_hash.tag, har_hash.tag, &report) != M1_OK ||
      report.size > 4096) return 0;
  return 1;
}

int main(int argc, char **argv) {
  char rust[M1_SOURCE_CAP + 1], lean[M1_SOURCE_CAP + 1], sites[M6_LOCATIONS];
  StoreHash revision;
  SourcePair pair;
  if (!require(schedule_cases(), "all 36 product schedules")) return EXIT_FAILURE;
  if (!require(wire_cases(), "length-prefixed framing and append_line NUL")) return EXIT_FAILURE;
  if (argc != 7 || !read_input(argv[1], rust, sizeof rust) ||
      !read_input(argv[2], lean, sizeof lean) || !read_input(argv[3], sites, sizeof sites) ||
      !digest("fixture", 7, &revision)) return EXIT_FAILURE;
  if (!require(resolve_sources(revision.tag, rust, lean, sites, &pair) == M1_OK,
               "bound both sources") ||
      !require(site_cases(&pair, sites), "scope, type, overlap and token") ||
      !require(stale_sources(&pair, rust, lean, sites), "source, token and operand type") ||
      !require(readings(argv + 4), "observations and emitted claims") ||
      !require(edits(&pair), "identity, stale plans and protected bytes") ||
      !require(emission_cases(&pair, rust, lean, sites, argv + 4),
               "positive guest/kernel emission and bounds"))
    return EXIT_FAILURE;
  return puts("m6 schedules, sites, plans and observations passed") < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
