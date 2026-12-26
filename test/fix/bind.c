/* Tests of fix-bind. Each case runs the tool as a process on a new tree.
   Usage: fix-bind-test TOOL WORKDIR. WORKDIR must exist and be empty.
   Exit: 0 all cases passed, 1 at least one failed, 3 the test cannot run. */
#include "store/hash.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define SEARCH "<<<<<<< SEARCH\n"
#define MIDDLE "=======\n"
#define REPLACE ">>>>>>> REPLACE\n"
#define CONTENT "<<<<<<< CONTENT\n"
#define END ">>>>>>> END\n"
#define EMPTY_HASH "sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
#define ABC_HASH "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"

enum { TEXT = 1 << 17, BIG = 1 << 20, NAME = 4096 };

typedef struct { unsigned long entries; unsigned long long mark; } Census;

static const char *tool, *work, *title;
static char root[NAME], want[TEXT], one[TEXT], two[TEXT];
static size_t wanted;
static int cases, failed, good;

static void broken(const char *what) {
  fprintf(stderr, "fix-bind-test: %s: %s\n", what, strerror(errno));
  exit(3);
}

static void miss(const char *format, ...) {
  va_list args;
  if (good) printf("FAIL %s\n", title);
  good = 0;
  va_start(args, format);
  vprintf(format, args);
  va_end(args);
  putchar('\n');
}

/* A path in the directory of the present case. */
static const char *in(const char *path) {
  static char ring[8][NAME];
  static unsigned turn;
  char *out = ring[turn++ % 8];
  int n = snprintf(out, NAME, "%s/%s", root, path);
  if (n < 0 || n >= NAME) { errno = ENAMETOOLONG; broken(path); }
  return out;
}

static void save(const char *path, const char *data, size_t len, mode_t mode) {
  char full[NAME];
  size_t i, base = strlen(root) + 1;
  FILE *f;
  strcpy(full, in(path));
  for (i = base; full[i]; ++i) {
    if (full[i] != '/') continue;
    full[i] = 0;
    if (mkdir(full, 0755) && errno != EEXIST) broken(full);
    full[i] = '/';
  }
  f = fopen(full, "wb");
  if (!f) broken(full);
  if (len && fwrite(data, 1, len, f) != len) broken(full);
  if (fclose(f) || chmod(full, mode)) broken(full);
}

static void text(const char *path, const char *data) {
  save(path, data, strlen(data), 0644);
}

static size_t load(const char *path, char *out, size_t cap) {
  FILE *f = fopen(path, "rb");
  size_t n;
  if (!f) return (size_t)-1;
  n = fread(out, 1, cap - 1, f);
  out[n] = 0;
  fclose(f);
  return n;
}

static const char *sum(const void *data, size_t len) {
  static StoreHash ring[8];
  static unsigned turn;
  StoreHash *out = &ring[turn++ % 8];
  Sha256 h;
  sha_init(&h);
  sha_update(&h, data, len);
  sha_finish(&h, out);
  return out->tag;
}

static const char *hash(const char *s) { return sum(s, strlen(s)); }

static void row(const char *format, ...) {
  va_list args;
  int n;
  va_start(args, format);
  n = vsnprintf(want + wanted, sizeof want - wanted, format, args);
  va_end(args);
  if (n < 0 || (size_t)n >= sizeof want - wanted) { errno = ENOMEM; broken("rows"); }
  wanted += (size_t)n;
}

static void begin(const char *name) {
  int n = snprintf(root, sizeof root, "%s/%03d", work, ++cases);
  if (n < 0 || (size_t)n >= sizeof root) { errno = ENAMETOOLONG; broken(work); }
  title = name;
  good = 1;
  wanted = 0;
  want[0] = 0;
  if (mkdir(root, 0755) || mkdir(in("tree"), 0755)) broken(root);
}

static void finish(void) { failed += !good; }

/* Add up one mark for each entry, so the order of the entries has no effect. */
static void visit(const char *dir, Census *c) {
  static char data[BIG + 4096];
  DIR *d = opendir(dir);
  struct dirent *e;
  if (!d) broken(dir);
  while ((e = readdir(d))) {
    char path[NAME], tag[17];
    struct stat st;
    Sha256 h;
    StoreHash out;
    int n;
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    n = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    if (n < 0 || n >= NAME || lstat(path, &st)) broken(dir);
    sha_init(&h);
    sha_update(&h, path, (size_t)n + 1);
    sha_update(&h, &st.st_mode, sizeof st.st_mode);
    if (S_ISREG(st.st_mode)) {
      size_t len = load(path, data, sizeof data);
      if (len == (size_t)-1) broken(path);
      sha_update(&h, data, len);
    } else if (S_ISLNK(st.st_mode)) {
      ssize_t len = readlink(path, data, sizeof data);
      if (len < 0) broken(path);
      sha_update(&h, data, (size_t)len);
    }
    sha_finish(&h, &out);
    memcpy(tag, out.tag + 7, 16);
    tag[16] = 0;
    c->mark += strtoull(tag, NULL, 16);
    ++c->entries;
    if (S_ISDIR(st.st_mode)) visit(path, c);
  }
  closedir(d);
}

static Census census(void) {
  Census c = {0, 0};
  visit(in("tree"), &c);
  return c;
}

static int equal(Census a, Census b) {
  return a.entries == b.entries && a.mark == b.mark;
}

/* Messages: one line for exit 2 and 3, else none. */
static int run(const char *verb, char *out) {
  static char noise[TEXT];
  int status, code;
  size_t i, lines = 0;
  pid_t pid;
  fflush(stdout);
  pid = fork();
  if (pid < 0) broken("fork");
  if (!pid) {
    int o = open(in("out"), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int e = open(in("err"), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (o < 0 || e < 0 || dup2(o, 1) < 0 || dup2(e, 2) < 0) _exit(125);
    execl(tool, tool, verb, in("tree"), in("paths"), in("answer"), (char *)NULL);
    _exit(126);
  }
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR) broken("waitpid");
  code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  if (load(in("out"), out, TEXT) == (size_t)-1) broken("out");
  if (load(in("err"), noise, sizeof noise) == (size_t)-1) broken("err");
  for (i = 0; noise[i]; ++i) lines += noise[i] == '\n';
  if (lines != (code == 2 || code == 3))
    miss("  %s: exit %d with %lu message lines", verb, code, (unsigned long)lines);
  return code;
}

/* Run check, then apply. Both give the same exit and the same rows. The rows
   are the expected ones, or end in them if loose is set. Only an apply that
   exits 0 can change the tree. */
static void trial(int code, int loose) {
  Census before = census();
  int got = run("check", one);
  size_t have = strlen(one);
  const char *rows = loose && have > wanted ? one + have - wanted : one;
  if (got != code) miss("  check: exit %d, expected %d", got, code);
  if (strcmp(rows, want)) miss("  check printed:\n%s  expected:\n%s", rows, want);
  if (!equal(before, census())) miss("  check changed the tree");
  got = run("apply", two);
  if (got != code) miss("  apply: exit %d, expected %d", got, code);
  if (strcmp(one, two)) miss("  apply printed other rows:\n%s", two);
  if (code && !equal(before, census())) miss("  a refused apply changed the tree");
}

static void holds(const char *path, const char *data, mode_t mode) {
  static char now[TEXT];
  struct stat st;
  size_t len = load(in(path), now, sizeof now);
  if (len != strlen(data) || memcmp(now, data, len)) miss("  %s holds:\n%s", path, now);
  if (lstat(in(path), &st)) miss("  %s is not there", path);
  else if ((st.st_mode & 07777) != mode)
    miss("  %s has mode %o", path, (unsigned)(st.st_mode & 07777));
}

static const char A_TEXT[] = "one\ntwo\ntwo\nthree\nfour\n";
static const char LIB[] = "fn a() {}\nfn b() {}\n";

/* The tree of the refusal cases: a tracked file that is not on disk, a file
   on disk that is not tracked, a tracked directory and two symbolic links. */
static void common(void) {
  text("tree/a.txt", A_TEXT);
  text("tree/loose.txt", "x\n");
  text("tree/src/lib.rs", LIB);
  text("tree/Cargo.toml", "[package]\n");
  if (mkdir(in("tree/sub"), 0755)) broken("sub");
  if (symlink("a.txt", in("tree/link")) || symlink("src", in("tree/ln"))) broken("link");
  text("paths", "Cargo.toml\na.txt\ngone.txt\nlink\nln/lib.rs\nsrc/lib.rs\nsub\n");
}

typedef struct { const char *name, *answer, *rows; } Refusal;

#define EDIT(path, old, now) "EDIT " path "\n" SEARCH old MIDDLE now REPLACE
#define CREATE(path, now) "CREATE " path "\n" CONTENT now END
#define NO(reason, line, path) "refuse\t" reason "\t" line "\t" path "\n"
#define NUMBERED "the line numbers are not part of the file and must be left out"

static const Refusal refusals[] = {
  {"absent", EDIT("a.txt", "five\n", "x\n"), NO("absent", "2", "a.txt")},
  {"absent in a line", EDIT("a.txt", "hree\n", "x\n"), NO("absent", "2", "a.txt")},
  {"absent start of a line", EDIT("a.txt", "thre\n", "x\n"), NO("absent", "2", "a.txt")},
  {"absent other line end", EDIT("a.txt", "one\r\n", "x\n"), NO("absent", "2", "a.txt")},
  {"absent past the end", EDIT("a.txt", "four\n\n", "x\n"), NO("absent", "2", "a.txt")},
  {"ambiguous", EDIT("a.txt", "two\n", "x\n"), NO("ambiguous", "2", "a.txt")},
  {"path parent", EDIT("../a.txt", "one\n", "x\n"), NO("path", "2", "../a.txt")},
  {"path inner parent", EDIT("src/../a.txt", "one\n", "x\n"), NO("path", "2", "src/../a.txt")},
  {"path absolute", CREATE("/n.txt", "x\n"), NO("path", "2", "/n.txt")},
  {"path empty part", CREATE("src//n.txt", "x\n"), NO("path", "2", "src//n.txt")},
  {"path dot", EDIT("./a.txt", "one\n", "x\n"), NO("path", "2", "./a.txt")},
  {"path last slash", CREATE("n/", "x\n"), NO("path", "2", "n/")},
  {"path backslash", CREATE("a\\b", "x\n"), NO("path", "2", "a\\b")},
  {"path control", CREATE("a\001b", "x\n"), NO("path", "2", "a?b")},
  {"path tab", CREATE("a\tb", "x\n"), NO("path", "2", "a?b")},
  {"path not UTF-8", CREATE("a\377b", "x\n"), NO("path", "2", "a?b")},
  {"path not given", CREATE("", "x\n"), NO("path", "2", "-")},
  {"path not ASCII", CREATE("src/\303\251.md", "x\n"), NO("path", "2", "src/\303\251.md")},
  {"path in backticks", CREATE("`src/n.md`", "x\n"), NO("path", "2", "`src/n.md`")},
  {"path with a remark", CREATE("src/n.md (new)", "x\n"), NO("path", "2", "src/n.md (new)")},
  {"parse in a new file with a blank after the path", CREATE("src/n.rs ", "fn a( {}\n"),
   NO("parse", "2", "src/n.rs")},
  {"line numbers with a line left out", EDIT("a.txt", "one\ntwo\ntwo\n", "1|one\n3|two\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"line numbers with a line added", EDIT("a.txt", "one\ntwo\ntwo\n", "1|one\n2|two\n2|new\n3|two\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"path with a long s", CREATE("build.r\305\277", "x\n"), NO("path", "2", "build.r\305\277")},
  {"path below a submodule", CREATE("sub/n.txt", "x\n"), NO("path", "2", "sub/n.txt")},
  {"path below a submodule, other letter case", CREATE("Sub/a/n.txt", "x\n"),
   NO("path", "2", "Sub/a/n.txt")},
  {"path below a tracked file", CREATE("a.txt/n", "x\n"), NO("path", "2", "a.txt/n")},
  {"path below a tracked path that is not on disk", CREATE("gone.txt/n", "x\n"),
   NO("path", "2", "gone.txt/n")},
  {"forbidden edit", EDIT("Cargo.toml", "[package]\n", "x\n"), NO("forbidden", "2", "Cargo.toml")},
  {"exists tracked", CREATE("a.txt", "x\n"), NO("exists", "2", "a.txt")},
  {"exists on disk", CREATE("loose.txt", "y\n"), NO("exists", "2", "loose.txt")},
  {"exists in the index", CREATE("gone.txt", "x\n"), NO("exists", "2", "gone.txt")},
  {"exists as a directory", CREATE("src", "x\n"), NO("exists", "2", "src")},
  {"exists below a file", CREATE("loose.txt/n", "x\n"), NO("exists", "2", "loose.txt/n")},
  {"missing untracked", EDIT("loose.txt", "x\n", "y\n"), NO("missing", "2", "loose.txt")},
  {"missing on disk", EDIT("gone.txt", "x\n", "y\n"), NO("missing", "2", "gone.txt")},
  {"missing directory", EDIT("sub", "x\n", "y\n"), NO("missing", "2", "sub")},
  {"missing read", "READ nope.txt\n", NO("missing", "1", "nope.txt")},
  {"empty", EDIT("a.txt", "", "x\n"), NO("empty", "2", "a.txt")},
  {"same", EDIT("a.txt", "one\n", "one\n"), NO("same", "2", "a.txt")},
  {"syntax no end", "EDIT a.txt\n" SEARCH "one\n" MIDDLE "x\n", NO("syntax", "2", "a.txt")},
  {"syntax no middle", "EDIT a.txt\n" SEARCH "one\n" REPLACE, NO("syntax", "2", "a.txt")},
  {"syntax two middles", EDIT("a.txt", "one\n", "x\n" MIDDLE "y\n"), NO("syntax", "2", "a.txt")},
  {"syntax no path", SEARCH "one\n" MIDDLE "x\n" REPLACE, NO("syntax", "1", "-")},
  {"syntax no block", "EDIT a.txt\nThen stop.\n", NO("syntax", "1", "a.txt")},
  {"syntax search in create", "CREATE n.txt\n" SEARCH "a\n" MIDDLE "b\n" REPLACE,
   NO("syntax", "2", "n.txt")},
  {"syntax content in edit", "EDIT a.txt\n" CONTENT "a\n" END, NO("syntax", "2", "a.txt")},
  {"syntax create no end", "CREATE n.txt\n" CONTENT "a\n", NO("syntax", "2", "n.txt")},
  {"syntax create wrong end", "CREATE n.txt\n" CONTENT "a\n" REPLACE END,
   NO("syntax", "2", "n.txt")},
  {"syntax end marker in edit", "EDIT a.txt\n" SEARCH "one\n" MIDDLE "x\n" END,
   NO("syntax", "2", "a.txt")},
  {"syntax middle without an opener", "EDIT a.txt\none\n" MIDDLE "x\n" REPLACE,
   NO("syntax", "3", "a.txt")},
  {"syntax replace without an opener", "EDIT a.txt\none\nx\n" REPLACE,
   NO("syntax", "4", "a.txt")},
  {"syntax end without an opener", "CREATE n.txt\na\n" END, NO("syntax", "3", "n.txt")},
  {"syntax opener without a space", "EDIT a.txt\n<<<<<<<SEARCH\none\n" MIDDLE "x\n" REPLACE,
   NO("syntax", "2", "a.txt")},
  {"syntax opener with a last space", "EDIT a.txt\n<<<<<<< SEARCH \none\n" MIDDLE "x\n" REPLACE,
   NO("syntax", "2", "a.txt")},
  {"syntax opener of git", "EDIT a.txt\n<<<<<<< HEAD\none\n" MIDDLE "x\n>>>>>>> main\n",
   NO("syntax", "2", "a.txt")},
  {"syntax opener alone", "CREATE n.txt\n<<<<<<<\na\n" END, NO("syntax", "2", "n.txt")},
  {"syntax end without a path", "Text.\n" END, NO("syntax", "2", "-")},
  {"syntax read range","READ a.txt:5-2\n", NO("syntax", "1", "a.txt")},
  {"syntax read line 0", "READ a.txt:0-2\n", NO("syntax", "1", "a.txt")},
  {"parse edit", EDIT("src/lib.rs", "fn b() {}\n", "fn b( {}\n"), NO("parse", "2", "src/lib.rs")},
  {"parse brace", EDIT("src/lib.rs", "fn b() {}\n", "fn b() {\n"), NO("parse", "2", "src/lib.rs")},
  {"parse create", CREATE("src/n.rs", "fn (\n"), NO("parse", "2", "src/n.rs")},
  {"symlink file", EDIT("link", "one\n", "x\n"), NO("symlink", "2", "link")},
  {"symlink directory", EDIT("ln/lib.rs", "fn b() {}\n", "fn c() {}\n"),
   NO("symlink", "2", "ln/lib.rs")},
  {"symlink create", CREATE("ln/n.txt", "x\n"), NO("symlink", "2", "ln/n.txt")},
  {"symlink read", "READ link\n", NO("symlink", "1", "link")},
  {"line numbers", EDIT("a.txt", "3|two\n4|three\n", "x\n"), NO(NUMBERED, "2", "a.txt")},
  {"a line number before an empty line", EDIT("a.txt", "10|\n", "x\n"), NO(NUMBERED, "2", "a.txt")},
  {"line numbers with CR LF", EDIT("a.txt", "1|one\r\n2|two\r\n", "x\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"a line number on one line only", EDIT("a.txt", "3|two\nthree\n", "x\n"),
   NO("absent", "2", "a.txt")},
  {"no line number on the first line", EDIT("a.txt", "two\n4|three\n", "x\n"),
   NO("absent", "2", "a.txt")},
  {"an empty line among line numbers", EDIT("a.txt", "3|two\n\n4|three\n", "x\n"),
   NO("absent", "2", "a.txt")},
  {"digits without a bar", EDIT("a.txt", "3 two\n", "x\n"), NO("absent", "2", "a.txt")},
  {"digits alone", EDIT("a.txt", "33\n", "x\n"), NO("absent", "2", "a.txt")},
  {"a bar without digits", EDIT("a.txt", "|two\n", "x\n"), NO("absent", "2", "a.txt")},
  {"line numbers in REPLACE only", EDIT("a.txt", "one\n", "1|un\n2|et demi\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"one line number in REPLACE only", EDIT("src/lib.rs", "fn b() {}\n", "2|fn b() {}\n"),
   NO(NUMBERED, "2", "src/lib.rs")},
  {"an empty line among line numbers in REPLACE", EDIT("a.txt", "one\n", "1|un\n\n2|et demi\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"an empty line that also counts in REPLACE", EDIT("a.txt", "one\n", "1|un\n\n\n4|et demi\n"),
   NO(NUMBERED, "2", "a.txt")},
  {"line numbers in CONTENT", CREATE("n.txt", "1|un\n2|deux\n"), NO(NUMBERED, "2", "n.txt")},
  {"line numbers in CONTENT with CR LF", CREATE("n.txt", "9|un\r\n\r\n10|deux\r\n"),
   NO(NUMBERED, "2", "n.txt")},
  {"syntax read range above 30 bits", "READ a.txt:3000000000-2000000000\n",
   NO("syntax", "1", "a.txt")},
  {"syntax read range above 64 bits", "READ a.txt:30000000000000000000-20000000000000000000\n",
   NO("syntax", "1", "a.txt")},
  {"find without a text","FIND \n", NO("syntax", "1", "-")},
  {"find of 2 bytes", "Text.\nFIND ab\n", NO("syntax", "2", "-")},
  {"find of 2 bytes and blanks", "FIND  \t ab \t \n", NO("syntax", "1", "-")},
  {"find with a tab", "FIND ab\tcd\n", NO("syntax", "1", "-")},
  {"find with a control byte", "FIND ab\001cd\n", NO("syntax", "1", "-")},
  {"find with a delete byte", "FIND ab\177cd\n", NO("syntax", "1", "-")},
  {"find with a bad byte", "FIND abcd\377\n", NO("syntax", "1", "-")},
  {"find with half a character", "FIND abcd\303\n", NO("syntax", "1", "-")},
  {"a good and a bad find", "FIND one\nFIND xy\n", NO("syntax", "2", "-")},
};

static const char *const forbidden[] = {
  "build.rs", "x/build.rs", "x/Cargo.toml", "CARGO.lock", "rust-toolchain",
  "rust-toolchain.toml", "Makefile", "x/makefile", ".gitmodules", "x/run.sh",
  ".sh", ".git/config", "x/.git/hooks/n", "x/.git", ".Git/n", ".cargo/config.toml",
  "x/.cargo/config", ".config/nextest.toml", ".github/workflows/n.yml",
  ".env", ".env.example", "a/b/.env.local", "x.pem", "id_rsa", "a/id_ed25519",
  ".env.d/x", ".env/y", "k.pem/z", ".ENV.x",
};

/* A READ of each name. The names are those of lawIsSecret in fix/run.lang. No
   such file is on the disk, because a sandbox can refuse it. */
static const struct { const char *path, *reason; } hidden[] = {
  {".env", "secret"}, {".env.example", "secret"}, {"a/b/.env.local", "secret"},
  {"x.pem", "secret"}, {"id_rsa", "secret"}, {"a/id_ed25519", "secret"},
  {".env.d/x", "secret"}, {".env/y", "secret"}, {"k.pem/z", "secret"},
  {".envrc", "missing"}, {"env.rs", "missing"}, {"a.env", "missing"},
  {"pem.rs", "missing"}, {"id_rsa.pub", "missing"}, {"xpem", "missing"},
};

static void refuse_all(void) {
  size_t i;
  char answer[NAME];
  for (i = 0; i < sizeof refusals / sizeof *refusals; ++i) {
    begin(refusals[i].name);
    common();
    text("answer", refusals[i].answer);
    row("%stotal\t0\t0\t0\t1\n", refusals[i].rows);
    trial(1, 0);
    finish();
  }
  for (i = 0; i < sizeof forbidden / sizeof *forbidden; ++i) {
    begin(forbidden[i]);
    common();
    snprintf(answer, sizeof answer, "CREATE %s\n" CONTENT "x\n" END, forbidden[i]);
    text("answer", answer);
    row("refuse\tforbidden\t2\t%s\ntotal\t0\t0\t0\t1\n", forbidden[i]);
    trial(1, 0);
    finish();
  }
  for (i = 0; i < sizeof hidden / sizeof *hidden; ++i) {
    begin(hidden[i].path);
    common();
    snprintf(answer, sizeof answer, "READ %s\n", hidden[i].path);
    text("answer", answer);
    row("refuse\t%s\t1\t%s\ntotal\t0\t0\t0\t1\n", hidden[i].reason, hidden[i].path);
    trial(1, 0);
    finish();
  }
}

static void rows_and_hashes(void) {
  static const char old[] = "fn a() {}\nfn b() {}\nfn c() {}\n";
  static const char first[] = "fn a() {}\nfn a2() {}\n", last[] = "fn c() -> u8 { 3 }\n";
  Census before, after;
  begin("two edits in one file, one create, one deletion");
  save("tree/src/a.rs", old, strlen(old), 0755);
  save("tree/b.txt", "x\ny\n", 4, 0640);
  text("paths", "b.txt\nsrc/a.rs\n");
  text("answer",
       "Here is the change.\nEDIT src/a.rs\n```rust\n"
       SEARCH "fn c() {}\n" MIDDLE "fn c() -> u8 { 3 }\n" REPLACE
       SEARCH "fn a() {}\n" MIDDLE "fn a() {}\nfn a2() {}\n" REPLACE
       "```\n" CREATE("src/new/d.rs", "fn d() {}\n")
       EDIT("b.txt", "y\n", "")
       "READ src/a.rs\nREAD nope\nWHY c returns\ta number\n");
  row("file\tb.txt\t%s\t4\n", hash("x\ny\n"));
  row("edit\tb.txt\t2\t4\t%s\t" EMPTY_HASH "\t0\n", hash("y\n"));
  row("file\tsrc/a.rs\t%s\t30\n", hash(old));
  row("edit\tsrc/a.rs\t0\t10\t%s\t%s\t21\n", hash("fn a() {}\n"), hash(first));
  row("edit\tsrc/a.rs\t20\t30\t%s\t%s\t19\n", hash("fn c() {}\n"), hash(last));
  row("create\tsrc/new/d.rs\t%s\t10\n", hash("fn d() {}\n"));
  row("why\tc returns a number\ntotal\t3\t1\t0\t0\n");
  before = census();
  trial(0, 0);
  after = census();
  holds("tree/src/a.rs", "fn a() {}\nfn a2() {}\nfn b() {}\nfn c() -> u8 { 3 }\n", 0755);
  holds("tree/b.txt", "x\n", 0640);
  holds("tree/src/new/d.rs", "fn d() {}\n", 0644);
  if (after.entries != before.entries + 2)
    miss("  %lu entries, then %lu", before.entries, after.entries);
  finish();
}

/* One edit of one file with one expected span and one expected result. */
static void single(const char *name, const char *path, const char *old, const char *answer,
                   size_t start, size_t end, const char *now, const char *result) {
  char full[NAME];
  begin(name);
  snprintf(full, sizeof full, "tree/%s", path);
  text(full, old);
  snprintf(one, sizeof one, "%s\n", path);
  text("paths", one);
  text("answer", answer);
  row("file\t%s\t%s\t%lu\n", path, hash(old), (unsigned long)strlen(old));
  row("edit\t%s\t%lu\t%lu\t%s\t%s\t%lu\n", path, (unsigned long)start, (unsigned long)end,
      sum(old + start, end - start), hash(now), (unsigned long)strlen(now));
  row("total\t1\t0\t0\t0\n");
  trial(0, 0);
  holds(full, result, 0644);
  finish();
}

static void line_ends(void) {
  begin("no final line end, known hash");
  text("tree/t.txt", "abc");
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "abc\n", "abd\n"));
  row("file\tt.txt\t" ABC_HASH "\t3\n");
  row("edit\tt.txt\t0\t3\t" ABC_HASH "\t%s\t3\ntotal\t1\t0\t0\t0\n", hash("abd"));
  trial(0, 0);
  holds("tree/t.txt", "abd", 0644);
  finish();
  single("no final line end, two lines", "t.txt", "w\nx\ny", EDIT("t.txt", "x\ny\n", "z\n"),
         2, 5, "z", "w\nz");
  single("no final line end, delete", "t.txt", "x\ny", EDIT("t.txt", "y\n", ""), 2, 3, "", "x\n");
  single("no final line end, edit before it", "t.txt", "x\ny", EDIT("t.txt", "x\n", "z\n"),
         0, 2, "z\n", "z\ny");
  single("no final line end, CRLF", "t.txt", "a\r\nb", EDIT("t.txt", "b\r\n", "c\r\n"),
         3, 4, "c", "a\r\nc");
  single("CRLF kept", "t.txt", "a\r\nb\r\nc\r\n",
         "EDIT t.txt\r\n<<<<<<< SEARCH\r\nb\r\n=======\r\nB\r\n>>>>>>> REPLACE\r\n",
         3, 6, "B\r\n", "a\r\nB\r\nc\r\n");
  single("LF answer for a CR LF file", "t.txt", "one\r\ntwo\r\n", EDIT("t.txt", "one\n", "un\n"),
         0, 5, "un\r\n", "un\r\ntwo\r\n");
  single("LF answer with two new lines for a CR LF file", "t.txt", "one\r\ntwo\r\n",
         EDIT("t.txt", "two\n", "deux\ntrois\n"), 5, 10, "deux\r\ntrois\r\n",
         "one\r\ndeux\r\ntrois\r\n");
  single("LF answer for a CR LF file without a last line end", "t.txt", "a\r\nb",
         EDIT("t.txt", "b\n", "c\nd\n"), 3, 4, "c\r\nd", "a\r\nc\r\nd");
  single("last marker has no line end", "t.txt", "a\nb\n",
         "EDIT t.txt\n" SEARCH "a\n" MIDDLE "c\n>>>>>>> REPLACE", 0, 2, "c\n", "c\nb\n");
  begin("ambiguous with the last line");
  text("tree/t.txt", "b\nb");
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "b\n", "c\n"));
  row("refuse\tambiguous\t2\tt.txt\ntotal\t0\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("same at the last line");
  text("tree/t.txt", "a\nb");
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "b\n", "b\n"));
  row("refuse\tsame\t2\tt.txt\ntotal\t0\t0\t0\t1\n");
  trial(1, 0);
  finish();
}

static void contents(void) {
  single("markers in a line", "t.txt",
         "s = \"<<<<<<< SEARCH\"\n =======\n>>>>>>> REPLACE x\nend\n",
         EDIT("t.txt", "s = \"<<<<<<< SEARCH\"\n =======\n>>>>>>> REPLACE x\n",
              "======== \n<<<<<<< SEARCHES\n"),
         0, 48, "======== \n<<<<<<< SEARCHES\n", "======== \n<<<<<<< SEARCHES\nend\n");
  single("overlapping copies are found", "t.txt", "a\na\nb\n", EDIT("t.txt", "a\nb\n", "c\n"),
         2, 6, "c\n", "a\nc\n");
  single("a file that already has an error", "t.rs", "fn a( {}\nfn b() {}\n",
         EDIT("t.rs", "fn b() {}\n", "fn c() {}\n"), 9, 19, "fn c() {}\n",
         "fn a( {}\nfn c() {}\n");
  single("UTF-8 in Rust", "t.rs", "const A: &str = \"\303\251\";\n",
         EDIT("t.rs", "const A: &str = \"\303\251\";\n", "const A: &str = \"\342\202\254\";\n"),
         0, 22, "const A: &str = \"\342\202\254\";\n", "const A: &str = \"\342\202\254\";\n");
  single("an edit of a UTF-8 path", "\303\251.txt", "a\nb\n", EDIT("\303\251.txt", "a\n", "c\n"),
         0, 2, "c\n", "c\nb\n");
  begin("a middle marker in new content");
  common();
  text("answer", CREATE("src/n.md", "Title\n" MIDDLE));
  row("create\tsrc/n.md\t%s\t14\ntotal\t0\t1\t0\t0\n", hash("Title\n" MIDDLE));
  trial(0, 0);
  holds("tree/src/n.md", "Title\n" MIDDLE, 0644);
  finish();
  begin("a new file with a blank after the path");
  common();
  text("answer", CREATE("src/n.rs ", "fn a() {}\n"));
  row("create\tsrc/n.rs\t%s\t10\ntotal\t0\t1\t0\t0\n", hash("fn a() {}\n"));
  trial(0, 0);
  holds("tree/src/n.rs", "fn a() {}\n", 0644);
  finish();
  begin("edits that touch but do not share a byte");
  common();
  text("answer", EDIT("a.txt", "two\ntwo\n", "2\n") EDIT("a.txt", "one\n", "1\n"));
  row("file\ta.txt\t%s\t23\n", hash(A_TEXT));
  row("edit\ta.txt\t0\t4\t%s\t%s\t2\n", hash("one\n"), hash("1\n"));
  row("edit\ta.txt\t4\t12\t%s\t%s\t2\ntotal\t2\t0\t0\t0\n", hash("two\ntwo\n"), hash("2\n"));
  trial(0, 0);
  holds("tree/a.txt", "1\n2\nthree\nfour\n", 0644);
  finish();
}

static void mixed(void) {
  begin("overlap");
  common();
  text("answer", "EDIT a.txt\n" SEARCH "one\ntwo\n" MIDDLE "1\n" REPLACE
                 SEARCH "two\ntwo\n" MIDDLE "2\n" REPLACE);
  row("file\ta.txt\t%s\t23\n", hash(A_TEXT));
  row("edit\ta.txt\t0\t8\t%s\t%s\t2\n", hash("one\ntwo\n"), hash("1\n"));
  row(NO("overlap", "8", "a.txt") "total\t1\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("overlap of two creates");
  common();
  text("answer", CREATE("n.txt", "a\n") CREATE("n.txt", "b\n"));
  row("create\tn.txt\t%s\t2\n", hash("a\n"));
  row(NO("overlap", "6", "n.txt") "total\t0\t1\t0\t1\n");
  trial(1, 0);
  finish();
  begin("overlap of a file and a directory");
  common();
  text("answer", CREATE("n/x", "a\n") CREATE("n", "b\n"));
  row("create\tn/x\t%s\t2\n", hash("a\n"));
  row(NO("overlap", "6", "n") "total\t0\t1\t0\t1\n");
  trial(1, 0);
  finish();
  begin("a block without its end does not hide the next file");
  common();
  text("answer", "EDIT a.txt\n" SEARCH "one\n" MIDDLE "1\n"
                 EDIT("src/lib.rs", "fn a() {}\n", "fn z() {}\n"));
  row("file\tsrc/lib.rs\t%s\t20\n", hash(LIB));
  row("edit\tsrc/lib.rs\t0\t10\t%s\t%s\t10\n", hash("fn a() {}\n"), hash("fn z() {}\n"));
  row(NO("syntax", "2", "a.txt") "total\t1\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("refusals by path and then by line");
  common();
  text("answer", EDIT("src/lib.rs", "no\n", "") EDIT("a.txt", "no\n", "") EDIT("a.txt", "", "x\n"));
  row(NO("absent", "7", "a.txt") NO("empty", "12", "a.txt") NO("absent", "2", "src/lib.rs"));
  row("total\t0\t0\t0\t3\n");
  trial(1, 0);
  finish();
  begin("nothing usable");
  common();
  text("answer", "I do not know.\n```\n ======= x\n>>>>>>> main\n```\n");
  row("total\t0\t0\t0\t0\n");
  trial(1, 0);
  finish();
  begin("a middle marker in the text");
  common();
  text("answer", "I do not know.\n```\n=======\n```\n");
  row(NO("syntax", "3", "-") "total\t0\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("a marker after a good block");
  common();
  text("answer", EDIT("a.txt", "one\n", "1\n") MIDDLE "2\n" REPLACE);
  row("file\ta.txt\t%s\t23\n", hash(A_TEXT));
  row("edit\ta.txt\t0\t4\t%s\t%s\t2\n", hash("one\n"), hash("1\n"));
  row(NO("syntax", "7", "a.txt") "total\t1\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("a damaged opener does not hide the next block");
  common();
  text("answer", "EDIT a.txt\n<<<<<<< SEARCH:\none\n" MIDDLE "1\n" REPLACE
                 SEARCH "three\n" MIDDLE "3\n" REPLACE);
  row("file\ta.txt\t%s\t23\n", hash(A_TEXT));
  row("edit\ta.txt\t12\t18\t%s\t%s\t2\n", hash("three\n"), hash("3\n"));
  row(NO("syntax", "2", "a.txt") "total\t1\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("a search opener in new content");
  common();
  text("answer", "CREATE n.txt\n" CONTENT "a\n" SEARCH "b\n" END);
  row(NO("syntax", "2", "n.txt") NO("syntax", "4", "n.txt") "total\t0\t0\t0\t2\n");
  trial(1, 0);
  finish();
  begin("two damaged blocks in two files");
  common();
  text("answer", "EDIT src/lib.rs\n" SEARCH "fn a() {}\n" MIDDLE "x\nEDIT a.txt\none\n" MIDDLE
                 "1\n" REPLACE);
  row(NO("syntax", "8", "a.txt") NO("syntax", "2", "src/lib.rs") "total\t0\t0\t0\t2\n");
  trial(1, 0);
  finish();
  begin("empty answer");
  common();
  text("answer", "");
  row("total\t0\t0\t0\t0\n");
  trial(1, 0);
  finish();
}

/* A file line with other characters before it. A block after it must not go to
   the file before it. The line alone is prose. */
static void damaged_heads(void) {
  static const char *const heads[] = {
    "**EDIT src/lib.rs**", "    EDIT src/lib.rs", "`EDIT src/lib.rs`", "- EDIT src/lib.rs",
    "### EDIT src/lib.rs", "2. EDIT src/lib.rs", "> CREATE n.txt", "EDIT: src/lib.rs",
    "Edit src/lib.rs", "[EDIT src/lib.rs]", "\302\240EDIT src/lib.rs"
  };
  static char answer[TEXT];
  size_t i;
  for (i = 0; i < sizeof heads / sizeof *heads; ++i) {
    begin(heads[i]);
    common();
    snprintf(answer, sizeof answer, "%s%s\n%s", EDIT("a.txt", "one\n", "x\n"), heads[i],
             SEARCH "four\n" MIDDLE "y\n" REPLACE);
    text("answer", answer);
    row(NO("syntax", "8", "-") "total\t1\t0\t0\t1\n");
    trial(1, 1);
    finish();
    begin("the same line without a block");
    common();
    snprintf(answer, sizeof answer, "%s%s\n", EDIT("a.txt", "one\n", "x\n"), heads[i]);
    text("answer", answer);
    row("total\t1\t0\t0\t0\n");
    trial(0, 1);
    finish();
  }
  begin("a sentence that begins with Edit");
  common();
  text("answer", EDIT("a.txt", "one\n", "x\n") "Edit the next part too\n" SEARCH "four\n" MIDDLE
                 "y\n" REPLACE);
  row("total\t2\t0\t0\t0\n");
  trial(0, 1);
  finish();
  begin("a file line without a block before a damaged file line");
  common();
  text("answer", EDIT("a.txt", "one\n", "x\n") "EDIT a.txt\n**EDIT src/lib.rs**\n");
  row(NO("syntax", "7", "a.txt") "total\t1\t0\t0\t1\n");
  trial(1, 1);
  finish();
}

/* One edit of one file. changed: the edit changes or removes test code. */
typedef struct { const char *name, *path, *old, *from, *to; int changed; } Guard;

#define UNIT_ZERO "    #[test]\n    fn zero() {\n        assert_eq!(half(0), 0);\n    }\n"
#define UNIT_FILE \
  "pub fn half(n: u32) -> u32 {\n    n / 3\n}\n\n" \
  "#[cfg(test)]\nmod tests {\n    use super::*;\n\n" \
  "    fn four() -> u32 {\n        4\n    }\n\n" \
  "    #[test]\n    fn even() {\n        assert_eq!(half(four()), 2);\n    }\n\n" UNIT_ZERO "}\n"
#define TEST_FILE \
  "use half::half;\n\nfn two() -> u32 {\n    2\n}\n\n" \
  "#[test]\nfn even() {\n    assert_eq!(half(4), two());\n}\n"
#define IMPL_FILE \
  "impl A {\n    #[cfg(test)]\n    fn probe(&self) -> u32 {\n        1\n    }\n    fn go(&self) {}\n}\n"
#define OUTER_FILE \
  "mod outer {\n    #[cfg(test)]\n    mod tests {\n        #[test]\n        fn x() {}\n    }\n}\n"

#define DOC_LINE "/// assert_eq!(demo::inc(1), 2);\n"
#define DOC_FILE \
  "/// Add one.\n///\n/// ```\n" DOC_LINE "/// ```\npub fn inc(x: u32) -> u32 {\n    x\n}\n"
#define CHECK_FILE "pub fn check(got: u32, want: u32) {\n    assert_eq!(got, want);\n}\n"

static const Guard guards[] = {
  {"a source edit beside mod tests", "src/lib.rs", UNIT_FILE, "    n / 3\n", "    n / 2\n", 0},
  {"a deleted test", "src/lib.rs", UNIT_FILE, UNIT_ZERO, "", 1},
  {"an added ignore", "src/lib.rs", UNIT_FILE, "    fn zero() {\n",
   "    #[ignore]\n    fn zero() {\n", 1},
  {"an early return in a test", "src/lib.rs", UNIT_FILE, "        assert_eq!(half(0), 0);\n",
   "        return;\n        assert_eq!(half(0), 0);\n", 1},
  {"a new test in mod tests", "src/lib.rs", UNIT_FILE, "    use super::*;\n",
   "    use super::*;\n\n    #[test]\n    fn one() {\n        assert_eq!(half(2), 1);\n    }\n", 0},
  {"a changed helper in mod tests", "src/lib.rs", UNIT_FILE, "        4\n", "        0\n", 1},
  {"a test mod that is off", "src/lib.rs", UNIT_FILE, "#[cfg(test)]\n",
   "#[cfg(all(test, any()))]\n", 1},
  {"a test mod without its attribute", "src/lib.rs", UNIT_FILE, "#[cfg(test)]\n", "", 1},
  {"a test mod with a new name", "src/lib.rs", UNIT_FILE, "mod tests {\n", "mod checks {\n", 1},
  {"an inner attribute in a test mod", "src/lib.rs", UNIT_FILE, "mod tests {\n",
   "mod tests {\n    #![cfg(any())]\n", 1},
  {"a test in a comment", "src/lib.rs", UNIT_FILE, UNIT_ZERO, "/*\n" UNIT_ZERO "*/\n", 1},
  {"a test in a new mod", "src/lib.rs", UNIT_FILE, UNIT_ZERO,
   "    mod off {\n" UNIT_ZERO "    }\n", 1},
  {"a test in a function", "src/lib.rs", UNIT_FILE, UNIT_ZERO,
   "    fn off() {\n" UNIT_ZERO "    }\n", 1},
  {"a new test mod", "src/lib.rs", "fn a() {}\n", "fn a() {}\n",
   "fn a() {}\n#[cfg(test)]\nmod tests {\n    #![allow(dead_code)]\n    #[test]\n    fn b() {}\n}\n", 0},
  {"a test mod in its own file", "src/lib.rs", "#[cfg(test)]\nmod tests;\nfn a() {}\n",
   "#[cfg(test)]\nmod tests;\n", "", 1},
  {"a test that moves to a different mod", "src/lib.rs",
   "mod a {\n    #[test]\n    fn x() {}\n}\nmod b {\n}\n",
   "    #[test]\n    fn x() {}\n}\nmod b {\n", "}\nmod b {\n    #[test]\n    fn x() {}\n", 1},
  {"one of two equal tests", "src/lib.rs", "#[test]\nfn x() {}\nfn y() {}\n#[test]\nfn x() {}\n",
   "fn y() {}\n#[test]\nfn x() {}\n", "fn y() {}\n", 1},
  {"a proptest block", "src/lib.rs",
   "proptest! {\n    #[test]\n    fn p(n in 0..9u32) {\n        assert!(n < 9);\n    }\n}\n",
   "        assert!(n < 9);\n", "        assert!(n < 99);\n", 1},
  {"a different macro block", "src/lib.rs", "items! {\n    a\n}\n", "    a\n", "    b\n", 0},
  {"a test of a runtime", "src/lib.rs", "#[tokio::test]\nasync fn t() {\n    go(1);\n}\n",
   "    go(1);\n", "    go(2);\n", 1},
  {"a test case", "src/lib.rs", "#[test_case(1)]\nfn t(n: u32) {\n    go(n);\n}\n",
   "    go(n);\n", "    go(0);\n", 1},
  {"a benchmark", "src/lib.rs", "#[bench]\nfn t(b: &mut B) {\n    go(b);\n}\n",
   "    go(b);\n", "    no(b);\n", 1},
  {"an attribute without a test word", "src/lib.rs",
   "#[doc = \"test\"]\n#[inline]\nfn latest(n: u32) {\n    go(n);\n}\n", "    go(n);\n", "    go(0);\n", 0},
  {"a test function in an impl", "src/lib.rs", IMPL_FILE, "        1\n", "        2\n", 1},
  {"a source function in an impl", "src/lib.rs", IMPL_FILE, "    fn go(&self) {}\n",
   "    fn go(&mut self) {}\n", 0},
  {"an inner attribute in a test file", "tests/half.rs", TEST_FILE, "use half::half;\n",
   "#![cfg(any())]\nuse half::half;\n", 1},
  {"no inner attribute in a test file", "tests/half.rs", "#![allow(unused)]\n" TEST_FILE,
   "#![allow(unused)]\n", "", 1},
  {"a changed helper in a test file", "tests/half.rs", TEST_FILE, "    2\n", "    4\n", 1},
  {"a new test in a test file", "tests/half.rs", TEST_FILE, "fn two() -> u32 {\n",
   "#[test]\nfn zero() {\n    assert_eq!(half(0), 0);\n}\n\nfn two() -> u32 {\n", 0},
  {"a new mod in a test file", "tests/half.rs", TEST_FILE, "use half::half;\n",
   "use half::half;\n\nmod more {\n    #![allow(dead_code)]\n    fn three() {}\n}\n", 0},
  {"a new item in a mod of a test file", "src/half_tests.rs", "mod a {\n    fn b() {}\n}\n",
   "mod a {\n", "mod a {\n    fn c() {}\n", 0},
  {"a mod of a test file that is off", "src/half_tests.rs", "mod a {\n    fn b() {}\n}\n",
   "mod a {\n", "#[cfg(any())]\nmod a {\n", 1},
  {"an outer mod of a test mod that is off", "src/lib.rs", OUTER_FILE, "mod outer {\n",
   "#[cfg(any())]\nmod outer {\n", 1},
  {"an inner attribute in an outer mod", "src/lib.rs", OUTER_FILE, "mod outer {\n",
   "mod outer {\n    #![cfg(any())]\n", 1},
  {"an outer mod without its attribute", "src/lib.rs", "#[cfg(unix)]\n" OUTER_FILE,
   "#[cfg(unix)]\n", "", 1},
  {"a public outer mod", "src/lib.rs", OUTER_FILE, "mod outer {\n", "pub mod outer {\n", 0},
  {"an inner attribute in a source file with mod tests", "src/lib.rs", UNIT_FILE,
   "pub fn half(n: u32) -> u32 {\n", "#![cfg(any())]\npub fn half(n: u32) -> u32 {\n", 1},
  {"an inner attribute beside a test mod in its own file", "src/lib.rs",
   "fn a() {}\n#[cfg(test)]\nmod tests;\n", "fn a() {}\n", "#![cfg(any())]\nfn a() {}\n", 1},
  {"an inner attribute in a source file without tests", "src/lib.rs", "fn a() {}\n", "fn a() {}\n",
   "#![allow(dead_code)]\nfn a() {}\n", 0},
  {"a new attribute on a mod without tests", "src/lib.rs", "mod a {\n    fn b() {}\n}\n" OUTER_FILE,
   "mod a {\n", "#[allow(dead_code)]\nmod a {\n", 0},
  {"no declaration of mod tests", "src/lib.rs", "mod tests;\nfn a() {}\n", "mod tests;\n", "", 1},
  {"a declaration that is off", "src/lib.rs", "mod codec;\nfn a() {}\n", "mod codec;\n",
   "#[cfg(any())]\nmod codec;\n", 1},
  {"a public declaration", "src/lib.rs", "mod codec;\nfn a() {}\n", "mod codec;\n",
   "pub mod codec;\n", 0},
  {"a public declaration of a test mod", "src/lib.rs", "#[cfg(test)]\nmod tests;\nfn a() {}\n",
   "mod tests;\n", "pub mod tests;\n", 0},
  {"a declaration that becomes an empty mod", "src/lib.rs", "mod codec;\nfn a() {}\n",
   "mod codec;\n", "mod codec {}\n", 1},
  {"a declaration that moves to a different mod", "src/lib.rs",
   "mod a {\n    mod codec;\n}\nmod b {\n}\n", "    mod codec;\n}\nmod b {\n",
   "}\nmod b {\n    mod codec;\n", 1},
  {"a comment in a test file", "benches/b.rs","// old\nfn a() {}\n", "// old\n", "// new\n", 0},
  {"a data file of the tests", "tests/data.txt", "x\ny\n", "x\n", "z\n", 1},
  {"a snapshot", "src/snapshots/a.snap", "x\ny\n", "x\n", "z\n", 1},
  {"a word of a file name", "src/a-test.json", "x\ny\n", "x\n", "z\n", 1},
  {"a part of a word", "src/latest/contests.txt", "x\ny\n", "x\n", "z\n", 0},
  {"a file with only a declaration that is off", "src/lib.rs", "mod codec;\n", "mod codec;\n",
   "#![cfg(any())]\nmod codec;\n", 1},
  {"a file with only a declaration and an allow", "src/lib.rs", "mod codec;\n", "mod codec;\n",
   "#![allow(dead_code)]\nmod codec;\n", 0},
  {"a file with only a declaration that cfg_attr puts off", "src/lib.rs", "mod codec;\n", "mod codec;\n",
   "#![cfg_attr(all(), cfg(any()))]\nmod codec;\n", 1},
  {"a declaration in a mod that is off", "src/lib.rs", "mod a {\n    mod codec;\n}\n", "mod a {\n",
   "#[cfg(any())]\nmod a {\n", 1},
  {"an allow on a declaration", "src/lib.rs", "mod codec;\n", "mod codec;\n",
   "#[allow(dead_code)]\nmod codec;\n", 0},
  {"an allow on a test", "src/lib.rs", UNIT_FILE, "    fn zero() {\n",
   "    #[allow(unused)]\n    fn zero() {\n", 0},
  {"a changed doc test", "src/lib.rs", DOC_FILE, DOC_LINE, "/// assert_eq!(demo::inc(1), 1);\n", 1},
  {"a doc test with an added ignore", "src/lib.rs", DOC_FILE, "/// ```\n" DOC_LINE,
   "/// ```ignore\n" DOC_LINE, 1},
  {"a doc test in a file that is off", "src/lib.rs", DOC_FILE, "/// Add one.\n",
   "#![cfg(any())]\n/// Add one.\n", 1},
  {"a change of the prose of a doc comment", "src/lib.rs", DOC_FILE, "/// Add one.\n", "/// Add 1.\n", 0},
  {"a source edit below a doc test", "src/lib.rs", DOC_FILE, "    x\n", "    x + 1\n", 0},
  {"a new doc test", "src/lib.rs", DOC_FILE, "/// Add one.\n",
   "/// Add one.\n/// ```\n/// demo::inc(3);\n/// ```\n", 0},
  {"a text block in a doc comment", "src/lib.rs", "/// ```text\n/// a\n/// ```\nfn a() {}\n",
   "/// a\n", "/// b\n", 0},
  {"a doc test in a block comment", "src/lib.rs", "/**\n * ```\n * go(1);\n * ```\n */\nfn a() {}\n",
   " * go(1);\n", " * go(2);\n", 1},
  {"a doc test of a field", "src/lib.rs", "struct A {\n    /// ```\n    /// go(1);\n    /// ```\n    b: u8,\n}\n",
   "    /// go(1);\n", "    /// go(2);\n", 1},
  {"a helper in a file with an inner cfg(test)", "src/checks.rs", "#![cfg(test)]\n" CHECK_FILE,
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 1},
  {"no inner cfg(test)", "src/checks.rs", "#![cfg(test)]\n" CHECK_FILE, "#![cfg(test)]\n", "", 1},
  {"a helper in a mod with an inner cfg(test)", "src/lib.rs", "mod checks {\n#![cfg(test)]\n" CHECK_FILE "}\n",
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 1},
  {"a function in a file with an inner cfg(not(test))", "src/checks.rs", "#![cfg(not(test))]\n" CHECK_FILE,
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 0},
  {"an outer cfg(not(test)) on a production function", "src/checks.rs", "#[cfg(not(test))]\n" CHECK_FILE,
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 0},
  {"a comment inside a negative condition", "src/checks.rs", "#[cfg(not /* normal build */ (test))]\n" CHECK_FILE,
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 0},
  {"a double negative test condition", "src/checks.rs", "#[cfg(not(not(test)))]\n" CHECK_FILE,
   "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 1},
  {"a positive test condition after a negative branch", "src/checks.rs",
   "#[cfg(all(not(windows), test))]\n" CHECK_FILE, "    assert_eq!(got, want);\n", "    let _ = (got, want);\n", 1},
  {"a deleted doc test", "src/lib.rs", DOC_FILE, "/// ```\n" DOC_LINE "/// ```\n", "", 1},
  {"a doc test above an inner attribute that is off", "src/lib.rs",
   "//! ```\n//! go(1);\n//! ```\nfn a() {}\n", "fn a() {}\n", "#![cfg(any())]\nfn a() {}\n", 1},
  {"a doc test that panics", "src/lib.rs", "/// ```should_panic,edition2021\n/// go(1);\n/// ```\nfn a() {}\n",
   "/// go(1);\n", "/// go(2);\n", 1},
  {"a doc test without its last fence", "src/lib.rs", "/// ~~~\n/// go(1);\nfn a() {}\n/// ~~~\nfn b() {}\n",
   "/// go(1);\n", "/// go(2);\n", 1},
  {"a doc test that is ignored", "src/lib.rs", "/// ```ignore\n/// go(1);\n/// ```\nfn a() {}\n",
   "/// go(1);\n", "/// go(2);\n", 0},
  {"a code block of a different language", "src/lib.rs", "/// ```sh\n/// a\n/// ```\nfn a() {}\n",
   "/// a\n", "/// b\n", 0},
  {"a code block in a usual comment", "src/lib.rs", "// ```\n// a\n// ```\nfn a() {}\n", "// a\n", "// b\n", 0},
  {"a code block of a doc comment in mod tests", "src/lib.rs",
   "#[cfg(test)]\nmod tests {\n    /// ```\n    /// a\n    /// ```\n    fn x() {}\n}\n",
   "    /// a\n", "    /// b\n", 0},
};

/* An edit of the helper function at path. The other files declare its mod. */
typedef struct { const char *name, *path, *other[2][2]; int changed; } Parent;

static const Parent parents[] = {
  {"a file of a test mod", "src/checks.rs", {{"src/lib.rs", "#[cfg(test)]\nmod checks;\n"}, {NULL, NULL}}, 1},
  {"a mod.rs of a test mod", "src/checks/mod.rs",
   {{"src/main.rs", "#[cfg(all(test, unix))]\nmod checks;\n"}, {NULL, NULL}}, 1},
  {"a file of a source mod", "src/checks.rs", {{"src/lib.rs", "mod checks;\n"}, {NULL, NULL}}, 0},
  {"a file of a source mod beside a test mod", "src/checks.rs",
   {{"src/lib.rs", "#[cfg(test)]\nmod other;\nmod checks;\n"}, {NULL, NULL}}, 0},
  {"a file of a mod that is not in a test build", "src/checks.rs",
   {{"src/lib.rs", "#[cfg(not(test))]\nmod checks;\n"}, {NULL, NULL}}, 0},
  {"a file two levels below a test mod", "src/a/deep.rs",
   {{"src/lib.rs", "#[cfg(test)]\nmod a;\n"}, {"src/a.rs", "mod deep;\n"}}, 1},
  {"a nested main.rs below a test mod", "src/a/main.rs",
   {{"src/lib.rs", "#[cfg(test)]\nmod a;\n"}, {"src/a.rs", "mod main;\n"}}, 1},
  {"a nested lib.rs below a test mod", "src/a/lib.rs",
   {{"src/main.rs", "#[cfg(test)]\nmod a;\n"}, {"src/a/mod.rs", "mod lib;\n"}}, 1},
  {"a nested main.rs below a source mod", "src/a/main.rs",
   {{"src/lib.rs", "mod a;\n"}, {"src/a.rs", "mod main;\n"}}, 0},
  {"a file below a file with an inner cfg(test)", "src/a/deep.rs",
   {{"src/lib.rs", "mod a;\n"}, {"src/a/mod.rs", "#![cfg(test)]\nmod deep;\n"}}, 1},
  {"a file two levels below a source mod", "src/a/deep.rs",
   {{"src/lib.rs", "mod a;\n"}, {"src/a.rs", "mod deep;\n"}}, 0},
};

static void parent(const Parent *g) {
  char full[NAME], list[NAME], answer[TEXT];
  size_t i, used = (size_t)snprintf(list, sizeof list, "%s\n", g->path);
  begin(g->name);
  snprintf(full, sizeof full, "tree/%s", g->path);
  text(full, CHECK_FILE);
  for (i = 0; i < 2 && g->other[i][0]; ++i) {
    snprintf(full, sizeof full, "tree/%s", g->other[i][0]);
    text(full, g->other[i][1]);
    used += (size_t)snprintf(list + used, sizeof list - used, "%s\n", g->other[i][0]);
  }
  text("paths", list);
  snprintf(answer, sizeof answer, "EDIT %s\n" SEARCH "%s" MIDDLE "%s" REPLACE, g->path,
           "    assert_eq!(got, want);\n", "    let _ = (got, want);\n");
  text("answer", answer);
  row("file\t%s\t%s\t%lu\n", g->path, hash(CHECK_FILE), (unsigned long)strlen(CHECK_FILE));
  row("edit\t%s\t36\t63\t%s\t%s\t25\n", g->path, hash("    assert_eq!(got, want);\n"),
      hash("    let _ = (got, want);\n"));
  if (g->changed) row("testchange\t%s\n", g->path);
  row("total\t1\t0\t0\t0\n");
  trial(0, 0);
  finish();
}

static void guard(const Guard *g) {
  static char answer[TEXT];
  char full[NAME];
  size_t start = (size_t)(strstr(g->old, g->from) - g->old), len = strlen(g->from);
  begin(g->name);
  snprintf(full, sizeof full, "tree/%s", g->path);
  text(full, g->old);
  snprintf(one, sizeof one, "%s\n", g->path);
  text("paths", one);
  snprintf(answer, sizeof answer, "EDIT %s\n" SEARCH "%s" MIDDLE "%s" REPLACE, g->path, g->from, g->to);
  text("answer", answer);
  row("file\t%s\t%s\t%lu\n", g->path, hash(g->old), (unsigned long)strlen(g->old));
  row("edit\t%s\t%lu\t%lu\t%s\t%s\t%lu\n", g->path, (unsigned long)start,
      (unsigned long)(start + len), hash(g->from), hash(g->to), (unsigned long)strlen(g->to));
  if (g->changed) row("testchange\t%s\n", g->path);
  row("total\t1\t0\t0\t0\n");
  trial(0, 0);
  finish();
}

static void test_code(void) {
  static char deep[BIG];
  size_t i, used = 0;
  for (i = 0; i < sizeof guards / sizeof *guards; ++i) guard(&guards[i]);
  for (i = 0; i < sizeof parents / sizeof *parents; ++i) parent(&parents[i]);
  begin("testchange rows by path, after the create rows");
  text("tree/tests/a.txt", "x\n");
  text("tree/tests/b.txt", "x\n");
  text("paths", "tests/a.txt\ntests/b.txt\n");
  text("answer", EDIT("tests/b.txt", "x\n", "y\n") EDIT("tests/a.txt", "x\n", "y\n")
                 CREATE("tests/c.txt", "z\n") "WHY w\n");
  row("file\ttests/a.txt\t%s\t2\n", hash("x\n"));
  row("edit\ttests/a.txt\t0\t2\t%s\t%s\t2\n", hash("x\n"), hash("y\n"));
  row("file\ttests/b.txt\t%s\t2\n", hash("x\n"));
  row("edit\ttests/b.txt\t0\t2\t%s\t%s\t2\n", hash("x\n"), hash("y\n"));
  row("create\ttests/c.txt\t%s\t2\n", hash("z\n"));
  row("testchange\ttests/a.txt\ntestchange\ttests/b.txt\nwhy\tw\ntotal\t2\t1\t0\t0\n");
  trial(0, 0);
  finish();
  begin("20000 mods, one in the other");
  for (i = 0; i < 20000; ++i, used += 8) memcpy(deep + used, "mod a {\n", 8);
  memcpy(deep + used, "#[test]\nfn b() {}\n", 18);
  for (i = 0, used += 18; i < 20000; ++i, used += 2) memcpy(deep + used, "}\n", 2);
  save("tree/src/deep.rs", deep, used, 0644);
  text("paths", "src/deep.rs\n");
  text("answer", EDIT("src/deep.rs", "fn b() {}\n", "fn b() { return; }\n"));
  row("testchange\tsrc/deep.rs\ntotal\t1\t0\t0\t0\n");
  trial(0, 1);
  finish();
}

static void reads(void) {
  begin("only reads");
  common();
  text("tree/a.txt", "1\n2\n3");
  text("answer", "I need more.\nREAD src/lib.rs\nREAD a.txt:2-900\nREAD a.txt:1-1\n"
                 "READ Cargo.toml\nREAD a.txt:700-900\n");
  row("read\tCargo.toml\t1\t1\nread\ta.txt\t1\t1\nread\ta.txt\t2\t3\nread\ta.txt\t3\t3\n");
  row("read\tsrc/lib.rs\t1\t2\ntotal\t0\t0\t5\t0\n");
  trial(4, 0);
  finish();
  begin("a read with a last blank and a read of one line");
  common();
  text("answer", "READ a.txt:1-1 \nREAD a.txt:3\n");
  row("read\ta.txt\t1\t1\nread\ta.txt\t3\t3\ntotal\t0\t0\t2\t0\n");
  trial(4, 0);
  finish();
  begin("13 reads");
  common();
  text("answer", "READ a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\n"
                 "READ a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\n"
                 "READ a.txt\nREAD a.txt\n");
  row("read\ta.txt\t1\t5\n" NO("limit", "13", "a.txt") "total\t0\t0\t12\t1\n");
  trial(1, 1);
  finish();
}

/* Repeat one block with a running number. */
static void series(const char *head, const char *format, int count) {
  static char answer[TEXT];
  size_t used = 0;
  int i;
  used += (size_t)snprintf(answer, sizeof answer, "%s", head);
  for (i = 0; i < count; ++i)
    used += (size_t)snprintf(answer + used, sizeof answer - used, format, i, i);
  text("answer", answer);
}

/* The rows of an edit that changes the first line of a.txt to "1". */
static void first_line(void) {
  row("file\ta.txt\t%s\t%lu\n", hash(A_TEXT), (unsigned long)strlen(A_TEXT));
  row("edit\ta.txt\t0\t4\t%s\t%s\t2\n", hash("one\n"), hash("1\n"));
}

/* FIND lines stand where READ lines stand. The number of READ lines and the
   number of FIND lines each have their own limit. */
static void finds(void) {
  static const char twelve[] =
    "READ a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\n"
    "READ a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\nREAD a.txt\n";
  char longest[202], answer[256];
  int i, n;
  begin("only a find");
  common();
  text("answer", "FIND one\n");
  row("find\tone\ntotal\t0\t0\t1\t0\n");
  trial(4, 0);
  finish();
  begin("reads and finds");
  common();
  text("answer", "Where is it?\nFIND fn b\nREAD src/lib.rs\nFIND \t  a  b \t \n"
                 "READ a.txt:1-1\nFIND \303\251t\303\251\r\nFIND fn b\nWHY a look\n"
                 "FIND =======\nFIND one");
  row("read\ta.txt\t1\t1\nread\tsrc/lib.rs\t1\t2\n");
  row("find\tfn b\nfind\ta  b\nfind\t\303\251t\303\251\nfind\tfn b\n");
  row("find\t=======\nfind\tone\nwhy\ta look\ntotal\t0\t0\t8\t0\n");
  trial(4, 0);
  finish();
  begin("a refused read and a find");
  common();
  text("answer", "READ nope\nFIND one\n");
  row("find\tone\n" NO("missing", "1", "nope") "total\t0\t0\t1\t1\n");
  trial(1, 0);
  finish();
  for (n = 200; n <= 201; ++n) {
    begin(n == 200 ? "a find of 200 bytes" : "a find of 201 bytes");
    common();
    memset(longest, 'x', sizeof longest);
    longest[n] = 0;
    snprintf(answer, sizeof answer, "FIND %s\n", longest);
    text("answer", answer);
    if (n == 200) row("find\t%s\ntotal\t0\t0\t1\t0\n", longest);
    else row(NO("syntax", "1", "-") "total\t0\t0\t0\t1\n");
    trial(n == 200 ? 4 : 1, 0);
    finish();
  }
  for (n = 20; n <= 21; ++n) {
    begin(n == 20 ? "12 reads and 20 finds" : "12 reads and 21 finds");
    common();
    series(twelve, "FIND f%02d\n", n);
    for (i = 0; i < 12; ++i) row("read\ta.txt\t1\t5\n");
    for (i = 0; n == 20 && i < n; ++i) row("find\tf%02d\n", i);
    row(n == 20 ? "total\t0\t0\t32\t0\n" : NO("syntax", "33", "-") "total\t0\t0\t12\t1\n");
    trial(n == 20 ? 4 : 1, 0);
    finish();
  }
  begin("an edit drops its finds");
  common();
  text("answer", "FIND xy\n" EDIT("a.txt", "one\n", "1\n") "FIND three\n");
  first_line();
  row("total\t1\t0\t0\t0\n");
  trial(0, 0);
  finish();
  begin("find and plan lines in a block are content");
  common();
  text("answer", CREATE("n.txt", "FIND one\nPLAN two\n"));
  row("create\tn.txt\t%s\t18\ntotal\t0\t1\t0\t0\n", hash("FIND one\nPLAN two\n"));
  trial(0, 0);
  holds("tree/n.txt", "FIND one\nPLAN two\n", 0644);
  finish();
}

/* PLAN lines give rows for the next round and decide nothing. */
static void plans(void) {
  static char answer[TEXT], pad[8192];
  int i, n;
  begin("plan rows of a patch");
  common();
  text("answer", "PLAN 1. change\ta.txt\377\nEDIT a.txt\nPLAN EDIT b.txt is next\n"
                 SEARCH "one\n" MIDDLE "1\n" REPLACE "WHY w\nPLAN \nPLAN test it");
  first_line();
  row("plan\t1. change a.txt?\nplan\tEDIT b.txt is next\nplan\t\nplan\ttest it\n");
  row("why\tw\ntotal\t1\t0\t0\t0\n");
  trial(0, 0);
  finish();
  begin("plan rows of a question");
  common();
  text("answer", "PLAN look\nREAD a.txt\nFIND one\n");
  row("read\ta.txt\t1\t5\nfind\tone\nplan\tlook\ntotal\t0\t0\t2\t0\n");
  trial(4, 0);
  finish();
  begin("only a plan");
  common();
  text("answer", "PLAN look\n");
  row("plan\tlook\ntotal\t0\t0\t0\t0\n");
  trial(1, 0);
  finish();
  begin("plan rows of a refused answer");
  common();
  text("answer", "PLAN look\n" EDIT("a.txt", "five\n", "x\n"));
  row("plan\tlook\n" NO("absent", "3", "a.txt") "total\t0\t0\t0\t1\n");
  trial(1, 0);
  finish();
  for (n = 60; n <= 62; ++n) {
    begin(n == 60 ? "60 plan lines" : n == 61 ? "61 plan lines" : "62 plan lines");
    common();
    series("READ a.txt\n", "PLAN step %02d\n", n);
    row("read\ta.txt\t1\t5\n");
    for (i = 0; i < 60; ++i) row("plan\tstep %02d\n", i);
    if (n > 60) row("plan\t%d more lines were cut\n", n - 60);
    row("total\t0\t0\t1\t0\n");
    trial(4, 0);
    finish();
  }
  /* Eight rows of 1000 bytes fit. With one byte more the last one is cut, and
     then the short line after it fits. */
  memset(pad, 'p', sizeof pad);
  for (n = 0; n <= 1; ++n) {
    size_t used = 0;
    begin(n ? "8001 bytes of plan rows" : "8000 bytes of plan rows");
    common();
    for (i = 0; i < 8; ++i)
      used += (size_t)snprintf(answer + used, sizeof answer - used, "PLAN %.*s\n",
                               i == 7 ? 994 + n : 994, pad);
    snprintf(answer + used, sizeof answer - used, "PLAN x\nREAD a.txt\n");
    text("answer", answer);
    row("read\ta.txt\t1\t5\n");
    for (i = 0; i < 8 - n; ++i) row("plan\t%.*s\n", 994, pad);
    if (n) row("plan\tx\n");
    row("plan\t1 more lines were cut\ntotal\t0\t0\t1\t0\n");
    trial(4, 0);
    finish();
  }
  begin("plan lines that are too long before lines that fit");
  common();
  snprintf(answer, sizeof answer, "PLAN %.*s\nPLAN a\nPLAN %.*s\nPLAN b\nREAD a.txt\n", 7995, pad,
           7995, pad);
  text("answer", answer);
  row("read\ta.txt\t1\t5\nplan\ta\nplan\tb\nplan\t2 more lines were cut\ntotal\t0\t0\t1\t0\n");
  trial(4, 0);
  finish();
}

/* A range can name lines after the end of the file, also with large numbers. */
static void ranges(void) {
  begin("read ranges above 30 bits");
  common();
  text("answer", "READ a.txt:4-3000000000\nREAD a.txt:2000000000-3000000000\nREAD a.txt:0002-3\n");
  row("read\ta.txt\t2\t3\nread\ta.txt\t4\t5\nread\ta.txt\t5\t5\ntotal\t0\t0\t3\t0\n");
  trial(4, 0);
  finish();
}

/* A file can hold lines that begin with digits and a bar. */
static void bars(void) {
  static const char *const allowed[][2] = {
    {"new text with some numbered lines", "1|one\n2|two\nthree\n"},
    {"new text with numbers that jump", "5|one\n9|two\n"},
    {"new text with one number two times", "1|one\n1|two\n"},
    {"new text with empty lines only", "\n\n"},
    {"new text with a bar before each number", "|1|one\n|2|two\n"},
  };
  static char answer[NAME];
  size_t i;
  begin("line numbers that are in the file");
  text("tree/t.txt", "1|one\n2|two\n");
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "2|two\n", "2|deux\n"));
  row("total\t1\t0\t0\t0\n");
  trial(0, 1);
  holds("tree/t.txt", "1|one\n2|deux\n", 0644);
  finish();
  begin("a numbered REPLACE for a file with such lines");
  text("tree/t.txt", "id|name\n1|one\n");
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "id|name\n", "0|zero\n"));
  row("total\t1\t0\t0\t0\n");
  trial(0, 1);
  holds("tree/t.txt", "0|zero\n1|one\n", 0644);
  finish();
  for (i = 0; i < sizeof allowed / sizeof *allowed; ++i) {
    begin(allowed[i][0]);
    text("tree/t.txt", "one\n");
    text("paths", "t.txt\n");
    snprintf(answer, sizeof answer, EDIT("t.txt", "one\n", "%s") CREATE("n.txt", "%s"),
             allowed[i][1], allowed[i][1]);
    text("answer", answer);
    row("total\t1\t1\t0\t0\n");
    trial(0, 1);
    holds("tree/t.txt", allowed[i][1], 0644);
    holds("tree/n.txt", allowed[i][1], 0644);
    finish();
  }
}

static void limits(void) {
  static char big[BIG + 2];
  static const char numbered[] = SEARCH "line %03d\n" MIDDLE "%03d\n" REPLACE;
  size_t i;
  int n;
  for (n = 200; n <= 201; ++n) {
    begin(n == 200 ? "200 edits" : "201 edits");
    for (i = 0; i < 201; ++i) snprintf(big + i * 9, 10, "line %03d\n", (int)i);
    text("tree/t.txt", big);
    text("paths", "t.txt\n");
    series("EDIT t.txt\n", numbered, n);
    row(n == 200 ? "total\t200\t0\t0\t0\n" : NO("limit", "1002", "t.txt") "total\t200\t0\t0\t1\n");
    trial(n == 200 ? 0 : 1, 1);
    finish();
  }
  for (n = 64; n <= 65; ++n) {
    begin(n == 64 ? "64 files" : "65 files");
    common();
    series("", "CREATE n%02d.txt\n" CONTENT "%d\n" END, n);
    row(n == 64 ? "total\t0\t64\t0\t0\n" : NO("limit", "258", "n64.txt") "total\t0\t64\t0\t1\n");
    trial(n == 64 ? 0 : 1, 1);
    finish();
  }
  memset(big, 'x', sizeof big);
  memcpy(big, "head\n", 5);
  for (i = 104; i < sizeof big; i += 100) big[i] = '\n';
  begin("a result above 1 MiB");
  save("tree/t.txt", big, BIG, 0644);
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "head\n", "heads\n"));
  row(NO("limit", "2", "t.txt") "total\t0\t0\t0\t1\n");
  trial(1, 0);
  text("answer", EDIT("t.txt", "head\n", "tail\n"));
  wanted = 0;
  row("total\t1\t0\t0\t0\n");
  trial(0, 1);
  finish();
  begin("a file above 1 MiB");
  save("tree/t.txt", big, BIG + 1, 0644);
  text("paths", "t.txt\n");
  text("answer", EDIT("t.txt", "head\n", ""));
  row(NO("limit", "2", "t.txt") "total\t0\t0\t0\t1\n");
  trial(1, 0);
  finish();
  begin("an answer above 1 MiB");
  common();
  save("answer", big, BIG + 1, 0644);
  trial(2, 0);
  finish();
  begin("a Rust file near 1 MiB");
  for (i = 0; i < 33000; ++i)
    snprintf(big + i * 30, 31, "fn f%06d() -> u32 { 1 + 2 }\n", (int)i);
  text("tree/t.rs", big);
  text("paths", "t.rs\n");
  text("answer", EDIT("t.rs", "fn f032999() -> u32 { 1 + 2 }\n", "fn last() -> u32 { 3 }\n"));
  row("total\t1\t0\t0\t0\n");
  trial(0, 1);
  finish();
}

static void failures(void) {
  Census before;
  int got;
  begin("a write failure leaves the tree as it was");
  text("tree/a.txt", "x\n");
  text("tree/ro/b.txt", "x\n");
  text("paths", "a.txt\nro/b.txt\n");
  text("answer", EDIT("a.txt", "x\n", "y\n") EDIT("ro/b.txt", "x\n", "y\n"));
  if (chmod(in("tree/ro"), 0555)) broken("ro");
  before = census();
  got = run("check", one);
  if (got) miss("  check: exit %d, expected 0", got);
  got = run("apply", two);
  if (got != 3 || two[0]) miss("  apply: exit %d, expected 3, rows:\n%s", got, two);
  if (!equal(before, census())) miss("  the tree is not as it was");
  if (chmod(in("tree/ro"), 0755)) broken("ro");
  finish();
  begin("bad verb");
  common();
  text("answer", "");
  got = run("bind", one);
  if (got != 2 || one[0]) miss("  exit %d, expected 2, rows:\n%s", got, one);
  finish();
  begin("no answer file");
  common();
  trial(2, 0);
  finish();
  begin("a zero byte in PATHS");
  common();
  save("paths", "a.txt\0b\n", 8, 0644);
  text("answer", "READ a.txt\n");
  trial(2, 0);
  finish();
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: fix-bind-test TOOL WORKDIR\n");
    return 3;
  }
  tool = argv[1];
  work = argv[2];
  umask(022);
  rows_and_hashes();
  refuse_all();
  line_ends();
  contents();
  mixed();
  damaged_heads();
  test_code();
  reads();
  finds();
  plans();
  ranges();
  bars();
  limits();
  failures();
  printf("fix-bind-test: %d cases, %d passed, %d failed\n", cases, cases - failed, failed);
  return failed ? 1 : 0;
}
