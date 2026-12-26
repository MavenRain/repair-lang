/* Tests of fix-locate. Run as: fix-locate-test PROGRAM WORKDIR
   WORKDIR is a relative path. The tests run the real program. */
#ifndef __APPLE__
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

enum { OUT_CAP = 1 << 20, LIST_CAP = 1 << 16, NAME = 1024, OVER = (1 << 20) + 1 };
static const char *program, *work;
static char base[512], list[LIST_CAP], err[4096], large[OVER + 1];
static char out[OUT_CAP], again[OUT_CAP], want[OUT_CAP];
static size_t listed, wanted;
static unsigned checks, failures;

static const char CITED[] = "pub struct Gate;\n\nimpl Gate {\n    pub fn close(&self) {}\n}\n";
static const char NAMED[] = "/// Adds.\n#[inline]\nfn merge_rows() {}\n";
static const char SPARE[] = "fn unrelated() {}\n";

static void die(const char *what) {
  perror(what);
  exit(3);
}

static void check(int ok, const char *what) {
  ++checks;
  if (ok) return;
  ++failures;
  fprintf(stderr, "FAIL %s\n--- output\n%.2000s--- messages\n%s", what, out, err);
}

static void join(char *to, const char *name) {
  int n = snprintf(to, NAME, "%s/%s", base, name);
  if (n < 0 || n >= NAME) die("path");
}

static void parents(char *path) {
  char *p;
  for (p = path + 1; *p; ++p) {
    if (*p != '/') continue;
    *p = 0;
    if (mkdir(path, 0777) && errno != EEXIST) die("mkdir");
    *p = '/';
  }
}

static void put(const char *name, const char *text) {
  char path[NAME];
  size_t len = strlen(text);
  FILE *f;
  join(path, name);
  parents(path);
  f = fopen(path, "wb");
  if (!f || fwrite(text, 1, len, f) != len || fclose(f)) die("write");
}

static void take(const char *path, char *to, size_t cap) {
  FILE *f = fopen(path, "rb");
  size_t len;
  if (!f) die("read");
  len = fread(to, 1, cap - 1, f);
  if (ferror(f) || fclose(f)) die("read");
  to[len] = 0;
}

/* Start a new tree with no files. */
static void begin(const char *name) {
  int n = snprintf(base, sizeof base, "%s/%s", work, name);
  if (n < 0 || (size_t)n >= sizeof base) die("path");
  listed = 0;
  list[0] = 0;
}

static void track(const char *path) {
  int n = snprintf(list + listed, sizeof list - listed, "%s\n", path);
  if (n < 0 || (size_t)n >= sizeof list - listed) die("list");
  listed += (size_t)n;
}

static void add(const char *path, const char *text) {
  char name[NAME];
  int n = snprintf(name, sizeof name, "tree/%s", path);
  if (n < 0 || (size_t)n >= sizeof name) die("path");
  put(name, text);
  track(path);
}

static void plant(const char *name) {
  begin(name);
  add("src/spare.rs", SPARE);
  add("src/named.rs", NAMED);
  add("src/cited.rs", CITED);
}

static int run(char *const *argv) {
  char to[NAME], messages[NAME];
  int status;
  pid_t pid;
  join(to, "out");
  join(messages, "err");
  parents(to);
  fflush(NULL);
  pid = fork();
  if (pid < 0) die("fork");
  if (!pid) {
    int o = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int e = open(messages, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (o < 0 || e < 0 || dup2(o, 1) < 0 || dup2(e, 2) < 0) _exit(126);
    execv(program, argv);
    _exit(127);
  }
  if (waitpid(pid, &status, 0) != pid) die("wait");
  take(to, out, sizeof out);
  take(messages, err, sizeof err);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}

static int locate(const char *issue) {
  char name[] = "fix-locate", tree[NAME], paths[NAME], text[NAME];
  char *argv[5];
  put("paths", list);
  put("issue", issue);
  join(tree, "tree");
  join(paths, "paths");
  join(text, "issue");
  argv[0] = name;
  argv[1] = tree;
  argv[2] = paths;
  argv[3] = text;
  argv[4] = NULL;
  return run(argv);
}

static size_t at(const char *text, const char *part) {
  const char *p = strstr(text, part);
  if (!p) die("test text");
  return (size_t)(p - text);
}

static int begins(const char *text, const char *head) {
  return !strncmp(text, head, strlen(head));
}

static size_t rows(const char *head) {
  size_t n = 0;
  const char *p = out;
  while (p && *p) {
    n += (size_t)begins(p, head);
    p = strchr(p, '\n');
    if (p) ++p;
  }
  return n;
}

/* The BM25 part of one word, from numbers that are counted by hand. */
static double part(double count, double with, double defs, double words, double mean) {
  return log(1.0 + (defs - with + 0.5) / (with + 0.5)) * count * 2.2 /
         (count + 1.2 * (0.25 + 0.75 * words / mean));
}

static void expect(unsigned rank, const char *head, size_t start, size_t end,
                   double value, const char *why) {
  int n = snprintf(want + wanted, sizeof want - wanted, "def\t%u\t%s\t%lu\t%lu\t%lld\t%s\n",
                   rank, head, (unsigned long)start, (unsigned long)end,
                   (long long)(value * 1000.0 + 0.5), why);
  if (n < 0 || (size_t)n >= sizeof want - wanted) die("want");
  wanted += (size_t)n;
}

/* The words of each definition, with the name and the path 3 times more:
   struct Gate 7, impl Gate 8, Gate::close 10, merge_rows 17, unrelated 7. */
static void exact_rows(void) {
  const double mean = 49.0 / 5.0;
  int code;
  plant("exact");
  code = locate("merge_rows loses data, see `src/cited.rs:4`.\n");
  wanted = (size_t)snprintf(want, sizeof want, "cite\tsrc/cited.rs\t4\n");
  expect(1, "src/cited.rs\timpl_item\tGate\t3\t5", at(CITED, "impl"), strlen(CITED) - 1,
         40.0 + part(3, 3, 5, 8, mean), "cited");
  expect(2, "src/cited.rs\tfunction_item\tGate::close\t4\t4", at(CITED, "pub fn"),
         at(CITED, "\n}"), 40.0 + part(3, 3, 5, 10, mean), "cited");
  expect(3, "src/cited.rs\tstruct_item\tGate\t1\t1", 0, 16,
         20.0 + part(3, 3, 5, 7, mean), "cited");
  expect(4, "src/named.rs\tfunction_item\tmerge_rows\t1\t3", 0, strlen(NAMED) - 1,
         12.0 + 3.0 * part(4, 1, 5, 17, mean), "named");
  check(code == 0 && !strcmp(out, want), "exact rows");
  check(!err[0], "no message for a clean tree");
  memcpy(again, out, sizeof again);
  code = locate("merge_rows loses data, see `src/cited.rs:4`.\n");
  check(code == 0 && !strcmp(out, again), "equal output for two runs");
}

static void citations(void) {
  static const struct { const char *issue, *row, *what; } CASE[] = {
    {"At https://github.com/o/r/blob/0123abc/src/cited.rs#L3-L5 it fails\n", "3", "blob URL"},
    {"[x](https://github.com/o/r/blob/main/src/cited.rs?plain=1#L4)\n", "4", "plain URL"},
    {"<https://github.com/o/r/blob/v1/src/cited.rs#L4C2-L5C1>\n", "4", "URL with columns"},
    {"--> src/cited.rs:3:9\n", "3", "compiler message"},
    {"See (src/cited.rs:2-4).\n", "2", "range"},
    {"Only cited.rs.\n", "0", "bare name with one owner"},
    {"+++ b/src/cited.rs\n", "0", "diff name"},
    {"\342\200\234./src/cited.rs#L5\342\200\235\n", "5", "round quotes"},
    {"src/cited.rs and later src/cited.rs:4\n", "4", "line in a later mention"},
  };
  size_t i;
  plant("citations");
  for (i = 0; i < sizeof CASE / sizeof CASE[0]; ++i) {
    char row[64];
    snprintf(row, sizeof row, "cite\tsrc/cited.rs\t%s\n", CASE[i].row);
    check(!locate(CASE[i].issue) && begins(out, row) && rows("cite\t") == 1, CASE[i].what);
  }
  check(!locate("https://example.com/src/cited.rs\n") && !rows("cite\t"), "other host");
  check(!locate("https://github.com/o/r/pull/7/src/cited.rs\n") && !rows("cite\t"), "not a blob");
  check(!locate("xsrc/cited.rs and ited.rs\n") && !rows("cite\t"), "no slash boundary");
  check(!locate("src/named.rs:2 then src/cited.rs then src/named.rs:9\n") &&
        begins(out, "cite\tsrc/named.rs\t2\ncite\tsrc/cited.rs\t0\ndef\t"), "order of mention");
}

static void ambiguous(void) {
  begin("ambiguous");
  add("one/lib.rs", SPARE);
  add("two/lib.rs", SPARE);
  check(!locate("lib.rs:1 fails\n") && !rows("cite\t"), "ambiguous name");
  check(!locate("two/lib.rs:1 fails\n") && begins(out, "cite\ttwo/lib.rs\t1\n"), "full path");
  check(!locate("a/one/lib.rs fails\n") && begins(out, "cite\tone/lib.rs\t0\n"), "diff path");
  begin("ambiguous-root");
  add("lib.rs", SPARE);
  add("one/lib.rs", SPARE);
  check(!locate("lib.rs fails\n") && !rows("cite\t"), "ambiguous name at the root");
  check(!locate("https://github.com/o/r/blob/main/lib.rs\n") && begins(out, "cite\tlib.rs\t0\n"),
        "URL of a root file");
}

static void names(void) {
  static const char LEAD[] = "fn first_item() {}\n\n// plain note\n/// Doc line.\n// between\n"
                             "#[inline]\nfn padded_sum() {}\n";
  static const char ACCENT[] = "// h\303\251llo \342\206\222\nfn na\303\257ve_sum() {}\n";
  static const char TRAIT[] = "mod inner {\n    pub trait Shape {\n        fn area(&self) {}\n"
                              "    }\n    impl<T> Shape for crate::Grid<T> {\n"
                              "        fn area(&self) {}\n    }\n}\nmod outside;\n";
  char row[256];
  plant("names");
  check(!locate("Gate::close hangs\n") && begins(out,
        "def\t1\tsrc/cited.rs\tfunction_item\tGate::close\t4\t4\t") &&
        strstr(out, "\tnamed\n"), "method name");
  check(!locate("The gate fails\n") && rows("def\t") == 3 && !strstr(out, "\tnamed\n"),
        "text only");
  begin("lead");
  add("src/lead.rs", LEAD);
  snprintf(row, sizeof row, "def\t1\tsrc/lead.rs\tfunction_item\tpadded_sum\t4\t7\t%lu\t%lu\t",
           (unsigned long)at(LEAD, "/// Doc"), (unsigned long)strlen(LEAD) - 1);
  check(!locate("padded_sum\n") && begins(out, row), "attribute and doc comment");
  begin("accent");
  add("src/accent.rs", ACCENT);
  snprintf(row, sizeof row,
           "def\t1\tsrc/accent.rs\tfunction_item\tna\303\257ve_sum\t2\t2\t%lu\t%lu\t",
           (unsigned long)at(ACCENT, "fn"), (unsigned long)strlen(ACCENT) - 1);
  check(!locate("\342\200\234na\303\257ve_sum\342\200\235 fails\n") && begins(out, row) &&
        strstr(out, "\tnamed\n"), "UTF-8 text");
  begin("trait");
  add("src/shape.rs", TRAIT);
  check(!locate("Shape::area, Grid::area, outside\n"), "trait tree");
  check(strstr(out, "\tfunction_item\tShape::area\t3\t3\t") &&
        strstr(out, "\tfunction_item\tGrid::area\t6\t6\t") &&
        strstr(out, "\ttrait_item\tShape\t2\t4\t") && strstr(out, "\timpl_item\tGrid\t5\t7\t") &&
        strstr(out, "\tmod_item\toutside\t9\t9\t") && !strstr(out, "\tmod_item\tinner\t"),
        "trait, generic impl and modules");
}

/* A name gets the boost only where the issue writes it as code. */
static void written(void) {
  static const char PLAIN[] = "fn main() {}\nfn step() {}\nfn read_all() {}\nfn parseSource() {}\n";
  static const struct { const char *issue; int named; const char *what; } CASE[] = {
    {"The main branch fails at this step\n", 0, "prose words"},
    {"The `main` branch\n", 1, "code span"},
    {"The ``x ` main`` branch\n", 1, "span of two backticks"},
    {"`x` main `y`\n", 0, "prose between two spans"},
    {"a ` b\n\nmain ` c\n", 0, "span over a blank line"},
    {"a `` main ` b\n", 0, "runs of different length"},
    {"```rust\nmain\n```\n", 1, "fence"},
    {"1. ~~~\n   x\n\n   main\n   ~~~\n", 1, "tilde fence in a list"},
    {"````\n```\nmain\n````\n", 1, "short run in a fence"},
    {"```main\nx\n```\n", 0, "info string"},
    {"```\nx\n```\nmain\n", 0, "prose after a fence"},
    {"```\nx\n\nmain\n", 1, "fence with no end"},
    {"~~main~~\n", 0, "struck text"},
    {"Call main() first\n", 1, "call"},
    {"See main::x\n", 1, "path"},
    {"See main!\n", 1, "macro"},
    {"See main (the first)\n", 0, "space before the parenthesis"},
    {"Then read_all stops\n", 1, "underscore"},
    {"Then parseSource stops\n", 1, "inner capital"},
    {"`https://h.example/main` and https://h.example/main()\n", 0, "name in a URL"},
  };
  size_t i;
  begin("written");
  add("src/plain.rs", PLAIN);
  for (i = 0; i < sizeof CASE / sizeof CASE[0]; ++i)
    check(!locate(CASE[i].issue) && !strstr(out, "\tnamed\n") == !CASE[i].named, CASE[i].what);
  check(!locate("https://h.example/main/step?q=read_all#parseSource\n") && !rows("def\t"),
        "URL words have no score");
  check(!locate("[text](http://h.example/step) main\n") && rows("def\t") == 1 &&
        strstr(out, "\tmain\t1\t1\t0\t12\t"), "words after a URL");
  check(!locate("https://github.com/o/r/blob/main/src/plain.rs\n") &&
        begins(out, "cite\tsrc/plain.rs\t0\n") && rows("def\t") == 4 &&
        strstr(out, "\tmain\t1\t1\t0\t12\t20000\tcited\n"), "only the cited path of a URL");
}

static void wide_impl(unsigned fill) {
  static char text[8192];
  size_t len = (size_t)snprintf(text, sizeof text, "impl Wide {\n    fn only(&self) {}\n");
  unsigned i;
  for (i = 0; i < fill; ++i) len += (size_t)snprintf(text + len, sizeof text - len, "    // row\n");
  snprintf(text + len, sizeof text - len, "}\n");
  begin("wide");
  add("src/wide.rs", text);
}

static void limits(void) {
  static char text[1 << 15], issue[1 << 13];
  char path[NAME];
  size_t len = 0, used = 0;
  unsigned i;
  wide_impl(197);
  check(!locate("Wide\n") && strstr(out, "\timpl_item\tWide\t1\t200\t") && rows("def\t") == 2,
        "impl of 200 lines");
  wide_impl(198);
  check(!locate("Wide\n") && !strstr(out, "\timpl_item\t") &&
        strstr(out, "\tfunction_item\tWide::only\t2\t2\t") && rows("def\t") == 1,
        "impl of 201 lines");
  begin("caps");
  for (i = 0; i < 450; ++i)
    len += (size_t)snprintf(text + len, sizeof text - len, "fn shared_word_%03u() {}\n", i);
  add("src/many.rs", text);
  for (i = 0; i < 60; ++i) {
    snprintf(path, sizeof path, "src/p%02u.rs", i);
    add(path, SPARE);
    used += (size_t)snprintf(issue + used, sizeof issue - used, "%s\n", path);
  }
  check(!locate("shared_word fails\n") && rows("def\t") == 400 &&
        strstr(out, "def\t1\tsrc/many.rs\tfunction_item\tshared_word_000\t") &&
        strstr(out, "def\t400\tsrc/many.rs\tfunction_item\tshared_word_399\t"), "400 rows, ties");
  check(!locate(issue) && rows("cite\t") == 50, "50 cited paths");
}

/* A file just under the size cap, full of functions, must not be skipped.
   The word row is in all of them, so it gives no other function a score. */
static void dense(void) {
  size_t len = 0;
  unsigned i;
  for (i = 0; len + 64 < OVER; ++i)
    len += (size_t)snprintf(large + len, sizeof large - len,
                            "fn row_%05u(x: u32) -> u32 { x + %u }\n", i, i);
  begin("dense");
  add("src/dense.rs", large);
  check(!locate("row_00000 and row_20000 fail\n") && !err[0] && rows("def\t") == 2 &&
        strstr(out, "\trow_00000\t1\t1\t0\t") && strstr(out, "\trow_20000\t20001\t20001\t"),
        "dense file under the cap");
}

static void refusals(void) {
  char name[] = "fix-locate", tree[NAME], paths[NAME], gone[NAME], link[NAME];
  char *argv[5];
  plant("skips");
  memset(large, '\n', OVER);
  add("src/large.rs", large);
  large[OVER - 1] = 0;
  add("src/full.rs", large);
  track("src/gone.rs");
  join(link, "tree/src/link.rs");
  if (unlink(link) && errno != ENOENT) die("unlink");
  if (symlink("cited.rs", link)) die("symlink");
  track("src/link.rs");
  check(!locate("Gate::close\n") && strstr(err, " 1 large") && strstr(err, " 1 symlink") &&
        strstr(err, " 1 missing") && !strstr(out, "link.rs"), "skipped files");
  begin("broken");
  add("src/broken.rs", "fn broken( {\nstruct Later;\nimpl Later { fn half(&self\n");
  check(!locate("Later half broken\n"), "broken syntax");
  begin("none");
  add("README.md", "text\n");
  check(!locate("nothing here\n") && !out[0], "no Rust file");
  add("../outside.rs", SPARE);
  check(locate("nothing here\n") == 2 && !out[0], "path that leaves the tree");
  begin("absolute");
  track("/etc/hosts");
  put("tree/x", "");
  check(locate("nothing here\n") == 2, "absolute path");
  join(tree, "tree");
  join(paths, "paths");
  join(gone, "no-such-file");
  argv[0] = name;
  argv[1] = tree;
  argv[2] = paths;
  argv[3] = NULL;
  argv[4] = NULL;
  check(run(argv) == 2, "two arguments");
  argv[3] = gone;
  check(run(argv) == 2, "missing issue file");
}

/* A zero byte is strange text. The file is skipped and the run goes on. */
static void zero_byte(void) {
  static const char text[] = "fn merge_rows() {}\n\0fn other() {}\n";
  char path[NAME];
  FILE *f;
  plant("zero");
  join(path, "tree/src/zero.rs");
  parents(path);
  f = fopen(path, "wb");
  if (!f || fwrite(text, 1, sizeof text - 1, f) != sizeof text - 1 || fclose(f)) die("write");
  track("src/zero.rs");
  check(!locate("merge_rows fails\n") && strstr(err, " 1 not UTF-8 text") &&
        strstr(out, "src/named.rs") && !strstr(out, "src/zero.rs"), "file with a zero byte");
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: fix-locate-test PROGRAM WORKDIR\n");
    return 2;
  }
  program = argv[1];
  work = argv[2];
  exact_rows();
  citations();
  ambiguous();
  names();
  written();
  limits();
  dense();
  refusals();
  zero_byte();
  printf("fix-locate: %u checks, %u failures\n", checks, failures);
  return failures ? 1 : 0;
}
