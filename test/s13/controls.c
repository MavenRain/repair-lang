#include "m5/history.h"
#include "m5/experiment.h"
#include "m5/coverage.h"
#include "m5/forecast.h"

#define CHECK(test) do { if (!(test)) return __LINE__; } while (0)
#define A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#define C "cccccccccccccccccccccccccccccccccccccccc"
#define D "dddddddddddddddddddddddddddddddddddddddd"
#define ARGUMENTS "fn get_consensus_header_range(number:u64,end_number:"
#define BODY ") {\n  if number < end_number {return;}\n" \
  "  let mut number = number;\n  let next_number = 1;\n" \
  "  loop {\n    number = next_number;\n" \
  "    if number < end_number {break;}\n  }\n}\n"
#define EXAMPLE ARGUMENTS "u64" BODY

static int check_history(void) {
  static Graph g;
  char merge[] = A "\t11\t" B " " C "\n" B "\t9\t\n" C "\t7\t\n" D "\t6\t\n";
  char missing[] = A "\t8\t" B "\n";
  char cycle[] = A "\t8\t" B "\n" B "\t7\t" A "\n";
  char duplicate[] = A "\t9\t\n" A "\t8\t\n";
  Reachable reach;
  Example e = {5, 2, 8, 0};
  unsigned base = 4;
  CHECK(parse_graph(&g, merge) == M5_OK);
  CHECK(at_open(&g, 0, 10, &base) && base == 1);
  CHECK(!at_open(&g, 0, 8, &base));
  CHECK(pre_change(&g, 0, 1, 8, 10, 11));
  CHECK(!pre_change(&g, 0, 2, 8, 10, 11));
  CHECK(!pre_change(&g, 0, 1, 8, 11, 11));
  CHECK(!pre_change(&g, 0, 1, 11, 0, 12));
  CHECK(!pre_change(&g, 0, 1, 8, 0, 10));
  CHECK(ancestors(&g, 0, &reach));
  CHECK(!exclusions(&g, &reach, &e, 10));
  CHECK(exclusions(&g, &reach, &e, 8) == LATE_CLOSE);
  CHECK(exclusions(&g, &reach, &e, 7) == (LATE_CLOSE | LATE_COMMIT));
  e.withheld = 1;
  CHECK(exclusions(&g, &reach, &e, 10) == HELD);
  CHECK(ancestors(&g, 1, &reach));
  CHECK(exclusions(&g, &reach, &e, 10) == (HELD | OUTSIDE));
  e.fix = 4;
  CHECK(exclusions(&g, &reach, &e, 8) == (HELD | OUTSIDE | LATE_CLOSE));
  CHECK(!ancestors(&g, 4, &reach));
  CHECK(parse_graph(&g, missing) == M5_STALE);
  CHECK(parse_graph(&g, cycle) == M5_STALE);
  CHECK(parse_graph(&g, duplicate) == M5_BAD);
  return 0;
}

static M1Bytes source(const char *s) {
  M1Bytes b = {(const unsigned char *)s, strlen(s)};
  return b;
}

static int check_reader(void) {
  static Report diff;
  Readback base, bad;
  Application app;
  Proposal edit = {CONTINUE_GUARD, M3_GE};
  Rules rules = {{0, 1, 0, 0, 2, 0}};
  Choices choices;
  M1Bytes a = source(EXAMPLE);
  unsigned i;
  CHECK(discover(a, &base) == M5_OK);
  CHECK(discover(source(ARGUMENTS "i64" BODY), &bad) == M5_UNSUPPORTED);
  CHECK(discover(source(EXAMPLE EXAMPLE), &bad) == M5_UNSUPPORTED);
  CHECK(discover(source("fn other() {}\n"), &bad) == M5_UNSUPPORTED);
  CHECK(rewrite(a, &base, edit, &app) == M5_OK);
  CHECK(strstr((const char *)app.data, "if number >= end_number {break;}"));
  CHECK(app.size == a.len + 1 && app.read.site[0].op == M3_LT);
  CHECK(!memcmp(a.data, app.data, base.site[1].token.start));
  CHECK(patch_for(a, &base, edit, &diff) == M5_OK);
  CHECK(strstr(diff.data, "-    if number < end_number {break;}\n"
                          "+    if number >= end_number {break;}\n"));
  bad = base;
  bad.site[1].token = base.site[0].token;
  CHECK(rewrite(a, &bad, edit, &app) == M5_STALE);
  bad = base;
  ++bad.site[0].right.start;
  CHECK(rewrite(a, &bad, edit, &app) == M5_STALE);
  CHECK(rewrite(source("\n" EXAMPLE), &base, edit, &app) == M5_STALE);
  edit.replacement = M3_LT;
  CHECK(rewrite(a, &base, edit, &app) == M5_BAD);
  edit.replacement = M3_AND;
  CHECK(rewrite(a, &base, edit, &app) == M5_BAD);
  CHECK(enumerate(SEED, &rules, &base, &choices) == M5_OK && choices.count == 10);
  CHECK(enumerate(MINED, &rules, &base, &choices) == M5_OK && choices.count == 4);
  CHECK(enumerate(COMBINED, &rules, &base, &choices) == M5_OK && choices.count == 10);
  CHECK(choices.ranked[0].edit.where == ENTRY_GUARD && choices.ranked[0].votes == 2);
  CHECK(choices.ranked[1].edit.where == CONTINUE_GUARD && choices.ranked[1].votes == 2);
  for (i = 0; i < choices.count; ++i) {
    unsigned j;
    const Choice *p = &choices.ranked[i];
    CHECK(rewrite(a, &base, p->edit, &app) == M5_OK);
    for (j = 0; j < i; ++j)
      CHECK(p->edit.where != choices.ranked[j].edit.where ||
            p->edit.replacement != choices.ranked[j].edit.replacement);
  }
  return 0;
}

static int check_wire(void) {
  char good[] = "one\nM5\ntwo", nul[] = "one\0x", bad[] = "wrong", *f[2];
  unsigned n;
  CommitId oid;
  CHECK(packet(good, sizeof good - 1, f, 2) == M5_OK && !strcmp(f[1], "two"));
  CHECK(packet(bad, sizeof bad - 1, f, 2) == M5_BAD);
  CHECK(packet(nul, sizeof nul - 1, f, 1) == M5_BAD);
  CHECK(packet(bad, M5_CAP + 1, f, 1) == M5_LIMIT);
  CHECK(!number("-1", &n) && !number("01", &n) && !number("4294967296", &n));
  CHECK(!object_id(&oid, "123") && !object_id(&oid, "0000000000000000000000000000000000000000"));
  return 0;
}

static int check_sites(void) {
  static const char text[] = "fn first(x:u32,y:u32)->bool{if x < y {true}else{false}}\n";
  static const char outside[] = "fn first(x:u64,y:u64)->bool{if x < y {true}else{false}}\n";
  M1Bytes in = {(const unsigned char *)text, sizeof text - 1};
  SiteCounts c;
  CHECK(count_sites(in, "src/lib.rs", &c) == M5_OK && c.parse == M3_OK);
  CHECK(c.functions == 1 && c.comparisons == 1 && c.admitted == 1);
  in.data = (const unsigned char *)outside;
  in.len = sizeof outside - 1;
  CHECK(count_sites(in, "src/lib.rs", &c) == M5_OK && c.parse == M3_OK);
  CHECK(c.functions == 1 && c.comparisons == 1 && !c.admitted && c.outside == 1);
  return 0;
}

static int check_votes(void) {
  static Patterns p;
  unsigned char allow[DONORS] = {1, 0, 1};
  Ranked top[TOP];
  CHECK(offer_shape(&p, 0, "c") == M5_OK && offer_shape(&p, 0, "c") == M5_OK);
  CHECK(offer_shape(&p, 1, "a") == M5_OK && offer_shape(&p, 2, "b") == M5_OK);
  CHECK(offer_shape(&p, 2, "d") == M5_OK && offer_shape(&p, 0, "d") == M5_OK);
  CHECK(top_shapes(&p, allow, top) == M5_OK);
  CHECK(top[0].support == 2 && !strcmp(top[0].name, "d"));
  CHECK(top[1].support == 1 && !strcmp(top[1].name, "b"));
  CHECK(top[2].support == 1 && !strcmp(top[2].name, "c") && !top[3].support);
  CHECK(offer_shape(&p, DONORS, "a") == M5_BAD);
  memset(allow, 0, sizeof allow);
  CHECK(top_shapes(&p, allow, top) == M5_OK && !top[0].support);
  return 0;
}

int main(void) {
  int rc = check_wire();
  if (!rc) rc = check_votes();
  if (!rc) rc = check_sites();
  if (!rc) rc = check_history();
  if (!rc) rc = check_reader();
  if (rc) {
    if (fprintf(stderr, "s13 refusal control failed at line %d\n", rc) < 0) return 2;
    return 1;
  }
  return puts("s13 wire, history, bindings, ranking and edits ok") < 0 ? 2 : 0;
}
