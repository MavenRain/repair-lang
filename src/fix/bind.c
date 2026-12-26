/* fix-bind turns the plain text answer of a model into exact byte edits.

   fix-bind check TREE PATHS ANSWER    print the rows and write nothing
   fix-bind apply TREE PATHS ANSWER    print the same rows and write the files

   All edits bind to the bytes that are in TREE now. Each block of the answer
   gives one row: edit, create or refuse. Rows that belong to a file come
   first, by path and then by start. Next are the testchange rows by path,
   the read rows by path and range, then find, plan and why rows in answer
   order, the refuse rows by path and then by line, and the total. The refuse
   rows of FIND lines are the last ones. The total counts find rows as reads.
   A testchange row names an existing file in which the answer changes or
   removes a test unit, a declaration "mod NAME;" or a code block that rustdoc
   runs, or changes the attributes of one of the first two, of a mod around it
   or of the file. The attributes allow, warn, deny, forbid, expect and doc
   have no effect there, but each inner attribute of a test file or test mod
   counts. Test code is a file with a test word in its path, a file or mod with
   an inner or outer cfg(test), and an item with a test attribute. A refusal of
   a whole result (parse, or limit for its size) names the first block of that
   file. A block without a path shows "-". In a printed path a control byte
   shows "?".

   Exit: 0 usable, 1 refused or nothing usable, 2 bad arguments or input,
   3 tool failure, 4 only reads or finds. Memory stays allocated until the
   exit. */
#include "m1/rust.h"
#include "secret.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <tree_sitter/api.h>

extern const TSLanguage *tree_sitter_rust(void);

enum {
  FILE_CAP = 1 << 20, ANSWER_CAP = 1 << 20, PATHS_CAP = 1 << 24,
  FILES = 64, EDITS = 200, READS = 12, ITEMS = FILES + EDITS + 1,
  LINE_TOP = 1 << 30, PARSE_TICKS = 400000,
  FINDS = 20, FIND_MIN = 3, FIND_MAX = 200, NOTES = 60, NOTE_BYTES = 8000
};

enum { USABLE = 0, REFUSED = 1, BAD_INPUT = 2, TOOL_FAILURE = 3, ONLY_READS = 4 };

#define OPEN_SEARCH "<<<<<<< SEARCH"
#define MIDDLE "======="
#define CLOSE_REPLACE ">>>>>>> REPLACE"
#define OPEN_CONTENT "<<<<<<< CONTENT"
#define CLOSE_END ">>>>>>> END"

typedef enum {
  R_OKAY, R_ABSENT, R_AMBIGUOUS, R_OVERLAP, R_PATH, R_FORBIDDEN, R_EXISTS,
  R_MISSING, R_EMPTY, R_SAME, R_SYNTAX, R_PARSE, R_LIMIT, R_SYMLINK, R_SECRET,
  R_NUMBERED
} Reason;

/* The last name is a sentence, because the model reads the reason. */
static const char *const reason_name[] = {
  "okay", "absent", "ambiguous", "overlap", "path", "forbidden", "exists",
  "missing", "empty", "same", "syntax", "parse", "limit", "symlink", "secret",
  "the line numbers are not part of the file and must be left out"
};

typedef enum { H_NONE, H_EDIT, H_CREATE } HeadKind;
typedef enum { P_NONE, P_FILE, P_OTHER, P_LINK, P_BLOCKED, P_LONG } Place;

/* One line of a text. The end is before the line end, next is after it. */
typedef struct { size_t start, end, next; } Line;

/* The last EDIT or CREATE line. over: this path is above the file limit. */
typedef struct {
  HeadKind kind;
  M1Bytes path;
  size_t line;
  int file, used, over;
} Head;

/* A path that the answer edits or creates. verdict[1] is for CREATE. */
typedef struct {
  M1Bytes path, old, now;
  StoreHash hash;
  mode_t mode;
  int known[2], fresh, ready, touched;
  Reason verdict[2];
  char *temp;
} File;

typedef struct {
  M1Bytes path, search, text;
  M1Span span;
  size_t line;
  int file, create;
  Reason reason;
} Item;

typedef struct {
  M1Bytes path;
  size_t line, from, to;
  int ranged, backward;
  Reason reason;
} Read;

/* A FIND line. */
typedef struct {
  M1Bytes text;
  size_t line;
  Reason reason;
} Find;

/* note: the PLAN lines that are kept. notes counts all PLAN lines. */
typedef struct {
  M1Bytes answer;
  File file[FILES];
  Item item[ITEMS];
  Read read[READS + 1];
  Find find[FINDS + 1];
  M1Bytes note[NOTES], *why;
  size_t files, items, edits, creates, reads, whys, finds, notes, kept, note_bytes;
  int full;
} Plan;

static void die(int code, const char *message) {
  fprintf(stderr, "fix-bind: %s\n", message);
  exit(code);
}

static void *grab(size_t size) {
  void *p = malloc(size ? size : 1);
  if (!p) die(TOOL_FAILURE, "out of memory");
  return p;
}

static void copy(void *to, const void *from, size_t len) {
  if (len) memcpy(to, from, len);
}

static M1Bytes slice(M1Bytes t, size_t start, size_t end) {
  M1Bytes out;
  out.data = t.data + start;
  out.len = end - start;
  return out;
}

static int same_bytes(M1Bytes a, M1Bytes b) {
  return a.len == b.len && (!a.len || !memcmp(a.data, b.data, a.len));
}

static StoreHash digest(M1Bytes b) {
  Sha256 h;
  StoreHash out;
  sha_init(&h);
  if (b.len && !sha_update(&h, b.data, b.len)) die(TOOL_FAILURE, "cannot hash");
  sha_finish(&h, &out);
  return out;
}

/* Read to the end of the input. A length above cap means too long. */
static M1Bytes slurp(int fd, size_t cap) {
  M1Bytes out;
  unsigned char *data = NULL;
  size_t room = 0, len = 0;
  int more = 1;
  while (more) {
    ssize_t got;
    if (len == room) {
      unsigned char *grown;
      if (room > cap) break;
      room = !room ? 65536 : room > cap / 2 ? cap + 1 : room * 2;
      if (room > cap + 1) room = cap + 1;
      grown = realloc(data, room);
      if (!grown) die(TOOL_FAILURE, "out of memory");
      data = grown;
    }
    got = read(fd, data + len, room - len);
    if (got < 0 && errno != EINTR) die(TOOL_FAILURE, "cannot read an input");
    if (got > 0) len += (size_t)got;
    more = got != 0;
  }
  out.data = data;
  out.len = len;
  return out;
}

static M1Bytes input(const char *name, size_t cap, const char *what) {
  M1Bytes out;
  int fd = open(name, O_RDONLY | O_CLOEXEC);
  if (fd < 0) die(BAD_INPUT, what);
  out = slurp(fd, cap);
  if (out.len > cap) die(BAD_INPUT, what);
  close(fd);
  return out;
}

/* ---- text ---- */

static int line_at(M1Bytes t, size_t at, Line *line) {
  const unsigned char *lf;
  if (at >= t.len) return 0;
  lf = memchr(t.data + at, '\n', t.len - at);
  line->start = at;
  line->next = lf ? (size_t)(lf - t.data) + 1 : t.len;
  line->end = lf ? line->next - 1 : t.len;
  if (line->end > at && t.data[line->end - 1] == '\r') --line->end;
  return 1;
}

static int is_line(M1Bytes t, Line l, const char *want) {
  size_t n = strlen(want);
  return l.end - l.start == n && !memcmp(t.data + l.start, want, n);
}

static int begins(M1Bytes t, Line l, const char *word) {
  size_t n = strlen(word);
  return l.end - l.start >= n && !memcmp(t.data + l.start, word, n);
}

/* The length of the UTF-8 character at s, or 0. */
static size_t utf8(const unsigned char *s, size_t left) {
  unsigned c = s[0], low = 0x80, high = 0xBF;
  size_t n, i;
  if (c < 0x80) return 1;
  n = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
  if (!n || n > left) return 0;
  if (c == 0xE0) low = 0xA0;
  if (c == 0xED) high = 0x9F;
  if (c == 0xF0) low = 0x90;
  if (c == 0xF4) high = 0x8F;
  if (s[1] < low || s[1] > high) return 0;
  for (i = 2; i < n; ++i)
    if ((s[i] & 0xC0) != 0x80) return 0;
  return n;
}

/* Print text as one field. A control byte or a bad byte cannot break a row. */
static void show(M1Bytes t, char control) {
  size_t i = 0;
  while (i < t.len) {
    size_t n = utf8(t.data + i, t.len - i);
    if (!n) putchar('?');
    else if (t.data[i] < 32 || t.data[i] == 127) putchar(control);
    else fwrite(t.data + i, 1, n, stdout);
    i += n ? n : 1;
  }
}

static void show_path(M1Bytes path) {
  if (path.len) show(path, '?');
  else putchar('-');
}

/* ---- the answer ---- */

static int find(Plan *p, M1Bytes path) {
  size_t i;
  for (i = 0; i < p->files; ++i)
    if (same_bytes(p->file[i].path, path)) return (int)i;
  if (p->files == FILES) return -1;
  p->file[p->files].path = path;
  return (int)p->files++;
}

/* The item that goes above a limit is the last one. The scan stops there. */
static Item *add(Plan *p, const Head *head, int create, size_t line, Reason reason) {
  Item *it = &p->item[p->items++];
  size_t count = create ? ++p->creates : ++p->edits;
  memset(it, 0, sizeof *it);
  if (head->over || count > (create ? (size_t)FILES : (size_t)EDITS)) {
    reason = R_LIMIT;
    p->full = 1;
  }
  it->path = head->path;
  it->file = head->file;
  it->create = create;
  it->line = line;
  it->reason = reason;
  return it;
}

/* An EDIT or CREATE line without a block is not a complete form. */
static void leave(Plan *p, const Head *head) {
  if (head->kind != H_NONE && !head->used)
    add(p, head, head->kind == H_CREATE, head->line, R_SYNTAX);
}

/* Read the rest of a block. On success move past its end marker. A marker at
   a wrong place means that the block is not complete. Then do not move, so
   that the scan can find an EDIT line that the open block has hidden. Only
   new content can hold the middle marker, because that form does not use it. */
static int block(M1Bytes t, int create, size_t *at, size_t *number, M1Bytes *search, M1Bytes *text) {
  size_t from = *at, begin = *at, n = *number;
  int second = create;
  Line l;
  while (line_at(t, from, &l)) {
    ++n;
    from = l.next;
    if (is_line(t, l, OPEN_SEARCH) || is_line(t, l, OPEN_CONTENT) ||
        is_line(t, l, create ? CLOSE_REPLACE : CLOSE_END)) return 0;
    if (is_line(t, l, create ? CLOSE_END : CLOSE_REPLACE)) {
      if (!second) return 0;
      *text = slice(t, begin, l.start);
      *at = l.next;
      *number = n;
      return 1;
    }
    if (!create && is_line(t, l, MIDDLE)) {
      if (second) return 0;
      *search = slice(t, begin, l.start);
      begin = l.next;
      second = 1;
    }
  }
  return 0;
}

/* Return 0 if the block is not complete. */
static int take_block(Plan *p, Head *head, int create, size_t *at, size_t *number) {
  M1Bytes search = {NULL, 0}, text = {NULL, 0};
  size_t line = *number;
  int whole = block(p->answer, create, at, number, &search, &text);
  int fits = head->kind == (create ? H_CREATE : H_EDIT);
  Item *it = add(p, head, create, line, whole && fits ? R_OKAY : R_SYNTAX);
  it->search = search;
  it->text = text;
  head->used = 1;
  return whole;
}

/* A line that only a block can hold, or an opener that is not correct. */
static int stray(M1Bytes t, Line l) {
  return begins(t, l, "<<<<<<<") || is_line(t, l, MIDDLE) ||
         is_line(t, l, CLOSE_REPLACE) || is_line(t, l, CLOSE_END);
}

static int digit(unsigned c) { return c >= '0' && c <= '9'; }

static size_t number_of(const unsigned char *s, size_t len) {
  size_t i, n = 0;
  for (i = 0; i < len; ++i) {
    n = n * 10 + (size_t)(s[i] - '0');
    if (n > LINE_TOP) n = LINE_TOP;
  }
  return n;
}

/* Compare two numbers of any length by their digits. number_of gives the same
   value for all numbers above LINE_TOP. */
static int number_order(M1Bytes a, M1Bytes b) {
  while (a.len && a.data[0] == '0') a = slice(a, 1, a.len);
  while (b.len && b.data[0] == '0') b = slice(b, 1, b.len);
  if (a.len != b.len) return a.len < b.len ? -1 : 1;
  return a.len ? memcmp(a.data, b.data, a.len) : 0;
}

/* Blanks at the ends of a line are not a part of its path or text. */
static M1Bytes trim(M1Bytes t) {
  while (t.len && memchr(" \t", t.data[0], 2)) t = slice(t, 1, t.len);
  while (t.len && memchr(" \t", t.data[t.len - 1], 2)) --t.len;
  return t;
}

/* Cut ":FROM-TO" or ":LINE" off the end of the path of r. */
static int take_range(Read *r) {
  M1Bytes *path = &r->path;
  const unsigned char *s = path->data;
  size_t i = path->len, dash, tail;
  while (i && digit(s[i - 1])) --i;
  if (i == path->len || !i) return 0;
  if (s[i - 1] == ':') {
    r->from = r->to = number_of(s + i, path->len - i);
    r->backward = 0;
    path->len = i - 1;
    return 1;
  }
  if (s[i - 1] != '-') return 0;
  tail = i;
  dash = --i;
  while (i && digit(s[i - 1])) --i;
  if (i == dash || !i || s[i - 1] != ':') return 0;
  r->from = number_of(s + i, dash - i);
  r->to = number_of(s + tail, path->len - tail);
  r->backward = number_order(slice(*path, i, dash), slice(*path, tail, path->len)) > 0;
  path->len = i - 1;
  return 1;
}

static void take_read(Plan *p, M1Bytes path, size_t line) {
  Read *r;
  if (p->reads > READS) return;
  r = &p->read[p->reads++];
  r->path = trim(path);
  r->line = line;
  r->ranged = take_range(r);
  r->reason = p->reads > READS ? R_LIMIT : R_OKAY;
}

/* A text that a search can use: not too short or long, UTF-8, and without a
   control byte. */
static int findable(M1Bytes t) {
  size_t i = 0;
  if (t.len < FIND_MIN || t.len > FIND_MAX) return 0;
  while (i < t.len) {
    size_t n = utf8(t.data + i, t.len - i);
    if (!n || t.data[i] < 32 || t.data[i] == 127) return 0;
    i += n;
  }
  return 1;
}

static void take_find(Plan *p, M1Bytes text, size_t line) {
  Find *f;
  if (p->finds > FINDS) return;
  text = trim(text);
  f = &p->find[p->finds++];
  f->text = text;
  f->line = line;
  f->reason = p->finds > FINDS || !findable(text) ? R_SYNTAX : R_OKAY;
}

static size_t bad_finds(const Plan *p) {
  size_t i, bad = 0;
  for (i = 0; i < p->finds; ++i) bad += p->find[i].reason != R_OKAY;
  return bad;
}

/* Keep each PLAN line whose row fits after the rows that are kept. The size of
   a row includes its first field and its line end. */
static void take_note(Plan *p, M1Bytes text) {
  size_t row = text.len + sizeof "plan\t";
  ++p->notes;
  if (p->kept == NOTES || row > NOTE_BYTES - p->note_bytes) return;
  p->note_bytes += row;
  p->note[p->kept++] = text;
}

static int same_fold(const unsigned char *a, const unsigned char *b, size_t len);

/* Skip the characters of marks and all characters that are not ASCII. */
static size_t skip_marks(M1Bytes t, size_t at, size_t end, const char *marks) {
  while (at < end && (t.data[at] >= 128 || (t.data[at] && strchr(marks, t.data[at])))) ++at;
  return at;
}

/* The size of the word EDIT or CREATE at this place, in any letter case. */
static size_t head_word(M1Bytes t, size_t at, size_t end) {
  static const char *const words[] = {"EDIT", "CREATE"};
  size_t i;
  for (i = 0; i < 2; ++i) {
    size_t n = strlen(words[i]);
    unsigned next = end - at > n ? t.data[at + n] : ' ';
    if (end - at < n || !same_fold(t.data + at, (const unsigned char *)words[i], n)) continue;
    if (!digit(next) && next != '_' && next != '-' && !(next >= 'A' && next <= 'Z') &&
        !(next >= 'a' && next <= 'z')) return n;
  }
  return 0;
}

/* A file line in a form that is not correct, such as a list item, bold text, a
   colon after the word, or small letters. The block after it is not for the
   file of the last good line. A word with small letters can also begin a
   sentence, so it counts only if the next word looks like a path. */
static int damaged_head(M1Bytes t, Line l) {
  size_t at = skip_marks(t, l.start, l.end, " \t*`#->+.)0123456789([{<\"'_~|:");
  size_t n = head_word(t, at, l.end), end;
  if (!n) return 0;
  if (!memcmp(t.data + at, n == 4 ? "EDIT" : "CREATE", n)) return 1;
  at = end = skip_marks(t, at + n, l.end, " \t:*`\"'([{<");
  while (end < l.end && t.data[end] != ' ' && t.data[end] != '\t') ++end;
  while (end > at && strchr(".,:;)", t.data[end - 1])) --end;
  while (at < end && t.data[at] != '/' && t.data[at] != '.') ++at;
  return at < end;
}

/* No damaged block is dropped: a marker outside a block is refused. The
   refusal of a damaged block also covers its later middle and end markers, up
   to the next opener, EDIT line or CREATE line. After a damaged file line a
   block has no path, so it is refused. */
static void scan(Plan *p) {
  M1Bytes t = p->answer;
  size_t at = 0, number = 0;
  int damaged = 0;
  Head head;
  Line l;
  memset(&head, 0, sizeof head);
  head.file = -1;
  while (!p->full && line_at(t, at, &l)) {
    int content = is_line(t, l, OPEN_CONTENT), create = begins(t, l, "CREATE ");
    ++number;
    at = l.next;
    if (content || is_line(t, l, OPEN_SEARCH)) {
      damaged = !take_block(p, &head, content, &at, &number);
    } else if (stray(t, l)) {
      if (damaged && !begins(t, l, "<<<<<<<")) continue;
      add(p, &head, head.kind == H_CREATE, number, R_SYNTAX);
      head.used = damaged = 1;
    } else if (create || begins(t, l, "EDIT ")) {
      leave(p, &head);
      damaged = 0;
      head.kind = create ? H_CREATE : H_EDIT;
      head.path = trim(slice(t, l.start + (create ? 7 : 5), l.end));
      head.line = number;
      head.file = find(p, head.path);
      head.over = head.file < 0;
      head.used = 0;
    } else if (begins(t, l, "READ ")) {
      take_read(p, slice(t, l.start + 5, l.end), number);
    } else if (begins(t, l, "FIND ")) {
      take_find(p, slice(t, l.start + 5, l.end), number);
    } else if (begins(t, l, "PLAN ")) {
      take_note(p, slice(t, l.start + 5, l.end));
    } else if (begins(t, l, "WHY ")) {
      p->why[p->whys++] = slice(t, l.start + 4, l.end);
    } else if (damaged_head(t, l)) {
      leave(p, &head);
      memset(&head, 0, sizeof head);
      head.file = -1;
    }
  }
  if (!p->full) leave(p, &head);
}

/* ---- paths ---- */

static unsigned fold(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int same_fold(const unsigned char *a, const unsigned char *b, size_t len) {
  size_t i;
  for (i = 0; i < len; ++i)
    if (fold(a[i]) != fold(b[i])) return 0;
  return 1;
}

static int named(M1Bytes part, const char *name) {
  return part.len == strlen(name) && same_fold(part.data, (const unsigned char *)name, part.len);
}

/* Take the next part of a path. Return 0 after the last one. */
static int next_part(M1Bytes path, size_t *at, M1Bytes *part) {
  size_t end = *at;
  if (*at > path.len) return 0;
  while (end < path.len && path.data[end] != '/') ++end;
  *part = slice(path, *at, end);
  *at = end + 1;
  return 1;
}

static int valid_path(M1Bytes path) {
  size_t i = 0, at = 0;
  M1Bytes part;
  if (!path.len) return 0;
  while (i < path.len) {
    size_t n = utf8(path.data + i, path.len - i);
    unsigned c = path.data[i];
    if (!n || c < 32 || c == 127 || c == '\\') return 0;
    i += n;
  }
  while (next_part(path, &at, &part))
    if (!part.len || named(part, ".") || named(part, "..")) return 0;
  return 1;
}

/* These files run code or select tools when the gates start. Letter case has
   no effect here, because it has none on the usual macOS file system. */
static int forbidden(M1Bytes path) {
  static const char *const dirs[] = {".git", ".cargo", ".config", ".github"};
  static const char *const files[] = {
    "build.rs", "Cargo.toml", "Cargo.lock", "rust-toolchain",
    "rust-toolchain.toml", "Makefile", ".gitmodules"
  };
  size_t at = 0, i;
  M1Bytes part = {NULL, 0};
  if (secret_path((const char *)path.data, path.len)) return 1;
  while (next_part(path, &at, &part))
    for (i = 0; i < sizeof dirs / sizeof *dirs; ++i)
      if (named(part, dirs[i])) return 1;
  for (i = 0; i < sizeof files / sizeof *files; ++i)
    if (named(part, files[i])) return 1;
  return part.len >= 3 && named(slice(part, part.len - 3, part.len), ".sh");
}

/* The usual macOS file system takes some characters as ASCII letters, such as
   U+017F as s. A new path with one of them could name a forbidden file. A
   blank, a quote or a backtick in a new path is a part of the text around it,
   as in "a.rs (new)", and gives a file that no tool reads. */
static int ascii(M1Bytes path) {
  size_t i = 0;
  while (i < path.len && path.data[i] < 128 && !memchr(" \"'`", path.data[i], 4)) ++i;
  return i == path.len;
}

/* Take the next row of PATHS. Return 0 after the last one. */
static int next_row(M1Bytes paths, size_t *at, M1Bytes *row) {
  const unsigned char *lf;
  size_t end;
  if (*at >= paths.len) return 0;
  lf = memchr(paths.data + *at, '\n', paths.len - *at);
  end = lf ? (size_t)(lf - paths.data) : paths.len;
  *row = slice(paths, *at, end);
  *at = end + 1;
  return 1;
}

static int tracked(M1Bytes paths, M1Bytes path) {
  size_t at = 0;
  M1Bytes row;
  while (next_row(paths, &at, &row))
    if (same_bytes(row, path)) return 1;
  return 0;
}

/* Git adds no file below a path that it tracks. Such a path can be a
   submodule, which is one row of PATHS. Letter case has no effect. */
static int below(M1Bytes paths, M1Bytes path) {
  size_t at = 0;
  M1Bytes row;
  while (next_row(paths, &at, &row))
    if (row.len && row.len < path.len && path.data[row.len] == '/' &&
        same_fold(row.data, path.data, row.len)) return 1;
  return 0;
}

static char *join(const char *tree, M1Bytes path) {
  size_t root = strlen(tree);
  char *out;
  if (path.len > (size_t)-1 - root - 2) die(TOOL_FAILURE, "a path is too long");
  out = grab(root + path.len + 2);
  memcpy(out, tree, root);
  out[root] = '/';
  copy(out + root + 1, path.data, path.len);
  out[root + 1 + path.len] = 0;
  return out;
}

/* Find what is at a path below the tree. Look at each part with lstat, so
   that no symbolic link is followed. */
static Place look(const char *tree, M1Bytes path) {
  char *full = join(tree, path), *part = full + strlen(tree) + 1;
  Place place = P_NONE;
  size_t i;
  int more = 1;
  for (i = 0; more && i <= path.len; ++i) {
    struct stat st;
    if (i < path.len && path.data[i] != '/') continue;
    part[i] = 0;
    more = 0;
    if (lstat(full, &st)) {
      if (errno != ENOENT && errno != ENOTDIR && errno != ENAMETOOLONG)
        die(TOOL_FAILURE, "cannot look at a path in the tree");
      place = errno == ENOENT ? P_NONE : errno == ENOTDIR ? P_BLOCKED : P_LONG;
    } else if (S_ISLNK(st.st_mode)) {
      place = P_LINK;
    } else if (i == path.len) {
      place = S_ISREG(st.st_mode) ? P_FILE : P_OTHER;
    } else if (!S_ISDIR(st.st_mode)) {
      place = P_BLOCKED;
    } else {
      part[i] = '/';
      more = 1;
    }
  }
  free(full);
  return place;
}

/* Read a tracked file of the tree. */
static Reason fetch(const char *tree, M1Bytes paths, File *f) {
  struct stat st;
  Place place;
  char *full;
  int fd;
  if (!valid_path(f->path)) return R_PATH;
  place = look(tree, f->path);
  if (place == P_LONG) return R_PATH;
  if (place == P_LINK) return R_SYMLINK;
  if (place != P_FILE || !tracked(paths, f->path)) return R_MISSING;
  full = join(tree, f->path);
  fd = open(full, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  free(full);
  if (fd < 0 || fstat(fd, &st)) die(TOOL_FAILURE, "cannot open a file in the tree");
  if (!S_ISREG(st.st_mode)) die(TOOL_FAILURE, "a file in the tree changed");
  f->old = slurp(fd, FILE_CAP);
  close(fd);
  if (f->old.len > FILE_CAP) return R_LIMIT;
  f->hash = digest(f->old);
  f->mode = st.st_mode & 07777;
  return R_OKAY;
}

static Reason admit(const char *tree, M1Bytes paths, File *f, int create) {
  Place place;
  if (!valid_path(f->path)) return R_PATH;
  if (create && !ascii(f->path)) return R_PATH;
  if (forbidden(f->path)) return R_FORBIDDEN;
  if (!create) return fetch(tree, paths, f);
  if (below(paths, f->path)) return R_PATH;
  place = look(tree, f->path);
  if (place == P_LONG) return R_PATH;
  if (place == P_LINK) return R_SYMLINK;
  return place != P_NONE || tracked(paths, f->path) ? R_EXISTS : R_OKAY;
}

/* ---- binding ---- */

/* Count the line starts, at most two, where want occurs. This is the search
   of Knuth, Morris and Pratt, so the time is linear for any input. */
static int places(M1Bytes text, M1Bytes want, size_t *first) {
  uint32_t *back;
  size_t i, k = 0;
  int found = 0;
  if (!want.len || want.len > text.len) return 0;
  back = grab(want.len * sizeof *back);
  back[0] = 0;
  for (i = 1; i < want.len; ++i) {
    while (k && want.data[i] != want.data[k]) k = back[k - 1];
    if (want.data[i] == want.data[k]) ++k;
    back[i] = (uint32_t)k;
  }
  k = 0;
  for (i = 0; i < text.len && found < 2; ++i) {
    while (k && (k == want.len || text.data[i] != want.data[k])) k = back[k - 1];
    if (text.data[i] == want.data[k]) ++k;
    if (k == want.len) {
      size_t at = i + 1 - k;
      if (at && text.data[at - 1] != '\n') continue;
      if (!found++) *first = at;
    }
  }
  free(back);
  return found;
}

static int ends(M1Bytes t, unsigned c) { return t.len && t.data[t.len - 1] == c; }

/* The last line of the text has no line end. Compare the end of the text
   with want less its line end. Return the bytes that were left out, or 0. */
static size_t at_tail(M1Bytes text, M1Bytes want, size_t *first) {
  size_t cut;
  if (!text.len || ends(text, '\n') || !ends(want, '\n')) return 0;
  for (cut = 1; cut <= 2; ++cut) {
    size_t n, at;
    if (want.len <= cut || (cut == 2 && want.data[want.len - 2] != '\r')) return 0;
    n = want.len - cut;
    if (n > text.len) continue;
    at = text.len - n;
    if ((at && text.data[at - 1] != '\n') || memcmp(text.data + at, want.data, n)) continue;
    *first = at;
    return cut;
  }
  return 0;
}

/* The count of lines, and of those that begin with digits and a bar, as the
   lines of a SOURCE part of the request do. */
typedef struct { size_t all, numbered; } Bars;

static Bars bars_of(M1Bytes t) {
  Bars b = {0, 0};
  size_t at = 0;
  Line l;
  while (line_at(t, at, &l)) {
    size_t i = l.start;
    while (i < l.end && digit(t.data[i])) ++i;
    b.numbered += i > l.start && i < l.end && t.data[i] == '|';
    ++b.all;
    at = l.next;
  }
  return b;
}

static int all_numbered(M1Bytes t) {
  Bars b = bars_of(t);
  return b.all && b.all == b.numbered;
}

/* New text with copied line numbers: each line that is not empty begins with a
   number and a bar, and the numbers go up by one. An empty line between two
   numbers can count too, because its own number can be left out. */
static int copied_numbers(M1Bytes t) {
  size_t at = 0, lines = 0, empty = 0, last = 0;
  Line l;
  while (line_at(t, at, &l)) {
    size_t i = l.start, number;
    at = l.next;
    if (l.start == l.end) {
      ++empty;
      continue;
    }
    while (i < l.end && digit(t.data[i])) ++i;
    if (i == l.start || i == l.end || t.data[i] != '|') return 0;
    number = number_of(t.data + l.start, i - l.start);
    if (lines++ && number != last + 1 && number != last + 1 + empty) return 0;
    last = number;
    empty = 0;
  }
  return lines > 0;
}

static int has_line(M1Bytes t, M1Bytes want) {
  size_t at = 0;
  Line l;
  while (line_at(t, at, &l)) {
    if (same_bytes(slice(t, l.start, l.end), want)) return 1;
    at = l.next;
  }
  return 0;
}

/* Copied lines with their numbers, after a line was deleted or added: the
   numbers can jump or repeat, but the text after each bar, or after two or
   more bars, is a line of SEARCH. */
static int changed_numbers(M1Bytes t, M1Bytes search) {
  size_t at = 0, lines = 0, same = 0;
  Line l;
  while (line_at(t, at, &l)) {
    size_t i = l.start;
    at = l.next;
    if (l.start == l.end) continue;
    while (i < l.end && digit(t.data[i])) ++i;
    if (i == l.start || i == l.end || t.data[i] != '|') return 0;
    ++lines;
    same += i + 1 < l.end && has_line(search, slice(t, i + 1, l.end));
  }
  return same && (same == lines || same > 1);
}

/* All line ends of the text are CR LF, and there is one or more. */
static int all_crlf(M1Bytes t) {
  size_t i, count = 0;
  for (i = 0; i < t.len; ++i) {
    if (t.data[i] != '\n') continue;
    if (!i || t.data[i - 1] != '\r') return 0;
    ++count;
  }
  return count > 0;
}

/* The same text with CR LF line ends. It is in use until the program ends. */
static M1Bytes to_crlf(M1Bytes t) {
  size_t i, count = 0, n = 0;
  unsigned char *to;
  M1Bytes out;
  for (i = 0; i < t.len; ++i) count += t.data[i] == '\n';
  to = grab(t.len + count);
  for (i = 0; i < t.len; ++i) {
    if (t.data[i] == '\n' && (!i || t.data[i - 1] != '\r')) to[n++] = '\r';
    to[n++] = t.data[i];
  }
  out.data = to;
  out.len = n;
  return out;
}

/* An edit of a last line without a line end does not add one. A REPLACE with
   copied line numbers is refused, but not if the file itself has such lines.
   A request does not show the CR of a CR LF line end, so a SEARCH without a CR
   binds to such a file, and the new lines get its line ends. */
static Reason bind(const File *f, Item *it) {
  size_t first = 0, cut;
  int found;
  if (!it->search.len) return R_EMPTY;
  if (!memchr(it->search.data, '\r', it->search.len) && all_crlf(f->old)) {
    it->search = to_crlf(it->search);
    it->text = to_crlf(it->text);
  }
  found = places(f->old, it->search, &first);
  cut = at_tail(f->old, it->search, &first);
  if (!found && !cut) return all_numbered(it->search) ? R_NUMBERED : R_ABSENT;
  if (found + (cut != 0) > 1) return R_AMBIGUOUS;
  if ((copied_numbers(it->text) || changed_numbers(it->text, it->search)) &&
      !bars_of(f->old).numbered) return R_NUMBERED;
  it->span.start = first;
  it->span.end = first + it->search.len - cut;
  if (cut && ends(it->text, '\n')) --it->text.len;
  if (cut == 2 && ends(it->text, '\r')) --it->text.len;
  return same_bytes(slice(f->old, it->span.start, it->span.end), it->text) ? R_SAME : R_OKAY;
}

static int path_order(M1Bytes a, M1Bytes b) {
  size_t n = a.len < b.len ? a.len : b.len;
  int c = n ? memcmp(a.data, b.data, n) : 0;
  return c ? c : (a.len > b.len) - (a.len < b.len);
}

static int item_order(const void *x, const void *y) {
  const Item *a = *(Item *const *)x, *b = *(Item *const *)y;
  int c = path_order(a->path, b->path);
  if (c) return c;
  c = (a->span.start > b->span.start) - (a->span.start < b->span.start);
  return c ? c : (a->line > b->line) - (a->line < b->line);
}

static int read_order(const void *x, const void *y) {
  const Read *a = x, *b = y;
  int c = path_order(a->path, b->path);
  if (c) return c;
  c = (a->from > b->from) - (a->from < b->from);
  if (!c) c = (a->to > b->to) - (a->to < b->to);
  return c ? c : (a->line > b->line) - (a->line < b->line);
}

/* Two new files cannot have one path, and a new file cannot be a directory
   of another one. */
static int collide(M1Bytes a, M1Bytes b) {
  M1Bytes low = a.len < b.len ? a : b, high = a.len < b.len ? b : a;
  return same_fold(low.data, high.data, low.len) &&
         (low.len == high.len || high.data[low.len] == '/');
}

/* An empty SEARCH is refused, so each span has a byte and two inserts at one
   place cannot occur. Refuse the block that is later in the answer. */
static void overlaps(Plan *p, Item **order) {
  Item *last = NULL;
  size_t i, j;
  for (i = 0; i < p->items; ++i) {
    Item *it = order[i];
    if (it->reason != R_OKAY || it->create) continue;
    if (!last || last->file != it->file || it->span.start >= last->span.end) {
      last = it;
    } else if (it->line > last->line) {
      it->reason = R_OVERLAP;
    } else {
      last->reason = R_OVERLAP;
      last = it;
    }
  }
  for (i = 0; i < p->items; ++i) {
    Item *it = &p->item[i];
    for (j = 0; j < i && it->create && it->reason == R_OKAY; ++j)
      if (p->item[j].create && p->item[j].reason == R_OKAY && collide(p->item[j].path, it->path))
        it->reason = R_OVERLAP;
  }
}

/* ---- Rust ---- */

static bool stop(TSParseState *state) {
  unsigned long *ticks = state->payload;
  if (!*ticks) return true;
  --*ticks;
  return false;
}

static const char *read_source(void *data, uint32_t pos, TSPoint point, uint32_t *len) {
  const M1Bytes *src = data;
  (void)point;
  *len = 0;
  if (pos >= src->len) return "";
  *len = (uint32_t)(src->len - pos);
  return (const char *)src->data + pos;
}

/* Return NULL if the work limit stops the parser. */
static TSTree *parse(M1Bytes src) {
  unsigned long ticks = PARSE_TICKS;
  TSParseOptions options = {&ticks, stop};
  TSParser *parser = ts_parser_new();
  TSInput input;
  TSTree *tree;
  if (!parser || !ts_parser_set_language(parser, tree_sitter_rust()))
    die(TOOL_FAILURE, "cannot start the Rust parser");
  input.payload = &src;
  input.read = read_source;
  input.encoding = TSInputEncodingUTF8;
  input.decode = NULL;
  tree = ts_parser_parse_with_options(parser, NULL, input, options);
  if (!tree && ticks) die(TOOL_FAILURE, "the Rust parser failed");
  ts_parser_delete(parser);
  return tree;
}

/* Count the ERROR and MISSING nodes. */
static size_t errors(const TSTree *tree) {
  TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(tree));
  size_t count = 0;
  int more = 1;
  while (more) {
    TSNode node = ts_tree_cursor_current_node(&cursor);
    if (ts_node_is_error(node) || ts_node_is_missing(node)) ++count;
    if (ts_node_has_error(node) && ts_tree_cursor_goto_first_child(&cursor)) continue;
    while (more && !ts_tree_cursor_goto_next_sibling(&cursor))
      more = ts_tree_cursor_goto_parent(&cursor);
  }
  ts_tree_cursor_delete(&cursor);
  return count;
}

/* ---- test code ---- */

/* A mark stands for one thing that an answer must keep: a test unit, a
   declaration of a mod in its own file, a doc test, an inner attribute, or a
   test file or test mod that holds them. The key is a digest of its text and
   of the names of the mods around it. The key of a unit, a declaration or a
   doc test has also the attributes of these mods and of the file, because they
   can switch it off. Such a key has no harmless attribute. */
typedef enum { M_UNIT, M_INNER, M_PLACE } MarkKind;
typedef struct { MarkKind kind; StoreHash key, place; } Mark;
typedef struct { Mark *at; size_t len, room; } Marks;

/* One open level of a tree. list: its nodes are items, else they are the
   parts of one item. test: each item in it is a test unit. mod: it is the file
   or a mod. around: a digest of the attributes of the file and of each mod down
   to this level, in their order. */
typedef struct { StoreHash key, around; int test, list, mod; } Level;

static const M1Bytes nothing = {NULL, 0};

static int is_type(TSNode node, const char *type) {
  return !ts_node_is_null(node) && !strcmp(ts_node_type(node), type);
}

static TSNode field(TSNode node, const char *name) {
  return ts_node_child_by_field_name(node, name, (uint32_t)strlen(name));
}

static M1Bytes text_of(M1Bytes src, TSNode node) {
  return ts_node_is_null(node) ? nothing : slice(src, ts_node_start_byte(node), ts_node_end_byte(node));
}

static int is_word(M1Bytes text, const char *word) {
  return text.len == strlen(word) && !memcmp(text.data, word, text.len);
}

static int is_rust(M1Bytes path) {
  return path.len > 3 && !memcmp(path.data + path.len - 3, ".rs", 3);
}

/* Compare each word of each part of a path. */
static int test_path(M1Bytes path) {
  static const char *const words[] = {
    "test", "tests", "testing", "bench", "benches", "fixtures", "testdata", "snapshots"
  };
  size_t start = 0, end, i;
  for (end = 0; end <= path.len; ++end) {
    if (end < path.len && !memchr("/-_.", path.data[end], 4)) continue;
    for (i = 0; i < sizeof words / sizeof *words; ++i)
      if (named(slice(path, start, end), words[i])) return 1;
    start = end + 1;
  }
  return 0;
}

static int test_word(M1Bytes text) {
  static const char *const words[] = {
    "test", "rstest", "proptest", "bench", "should_panic", "ignore"
  };
  size_t i;
  for (i = 0; i < sizeof words / sizeof *words; ++i)
    if (is_word(text, words[i])) return 1;
  return text.len >= 5 && !memcmp(text.data, "test_", 5);
}

static int is_comment(TSNode node) {
  return is_type(node, "line_comment") || is_type(node, "block_comment");
}

/* The parentheses of not(...), even with comments after the word not. */
static int not_group(TSNode node, M1Bytes src) {
  TSNode word;
  if (!is_type(node, "token_tree")) return 0;
  word = ts_node_prev_named_sibling(node);
  while (is_comment(word)) word = ts_node_prev_named_sibling(word);
  return is_type(word, "identifier") && is_word(text_of(src, word), "not");
}

/* The name of an attribute item, such as cfg. */
static M1Bytes attribute_name(TSNode item, M1Bytes src) {
  uint32_t i = 0;
  TSNode part = ts_node_named_child(item, 0);
  while (!ts_node_is_null(part) && !is_type(part, "attribute")) part = ts_node_named_child(item, ++i);
  return ts_node_is_null(part) ? nothing : text_of(src, ts_node_named_child(part, 0));
}

/* An attribute that has an effect only on messages or on the documentation. */
static int harmless(TSNode item, M1Bytes src) {
  static const char *const names[] = {"allow", "warn", "deny", "forbid", "expect", "doc"};
  M1Bytes name = attribute_name(item, src);
  size_t i = 0;
  while (i < sizeof names / sizeof *names && !is_word(name, names[i])) ++i;
  return i < sizeof names / sizeof *names;
}

/* A cfg selects tests for a positive occurrence of test. Entering and
   leaving each not(...) flips the sign, including nested negations. */
static int test_attribute(TSNode item, M1Bytes src) {
  int cfg = is_word(attribute_name(item, src), "cfg");
  TSTreeCursor cursor = ts_tree_cursor_new(item);
  int found = 0, negated = 0, more = 1;
  while (more && !found) {
    TSNode node = ts_tree_cursor_current_node(&cursor);
    if (is_type(node, "identifier")) {
      M1Bytes word = text_of(src, node);
      found = cfg ? !negated && is_word(word, "test") : test_word(word);
    }
    if (cfg) negated ^= not_group(node, src);
    if (ts_tree_cursor_goto_first_child(&cursor)) continue;
    do {
      if (cfg) negated ^= not_group(ts_tree_cursor_current_node(&cursor), src);
      if (ts_tree_cursor_goto_next_sibling(&cursor)) break;
      more = ts_tree_cursor_goto_parent(&cursor);
    } while (more);
  }
  ts_tree_cursor_delete(&cursor);
  return found;
}

static int test_cfg(TSNode item, M1Bytes src) {
  return is_word(attribute_name(item, src), "cfg") && test_attribute(item, src);
}

static int proptest_block(TSNode node, M1Bytes src) {
  TSNode call = is_type(node, "expression_statement") ? ts_node_named_child(node, 0) : node;
  TSNode name;
  if (!is_type(call, "macro_invocation")) return 0;
  name = field(call, "macro");
  if (is_type(name, "scoped_identifier")) name = field(name, "name");
  return is_word(text_of(src, name), "proptest");
}

static StoreHash key_of(char kind, const StoreHash *place, M1Bytes text) {
  Sha256 h;
  StoreHash out;
  sha_init(&h);
  if (!sha_update(&h, &kind, 1) || !sha_update(&h, place->tag, strlen(place->tag)) ||
      (text.len && !sha_update(&h, text.data, text.len))) die(TOOL_FAILURE, "cannot hash");
  sha_finish(&h, &out);
  return out;
}

static M1Bytes tag_text(const StoreHash *hash) {
  M1Bytes out;
  out.data = (const unsigned char *)hash->tag;
  out.len = strlen(hash->tag);
  return out;
}

/* The key of a test unit in the level at. */
static StoreHash unit_key(char kind, const Level *at, M1Bytes text) {
  StoreHash spot = key_of('P', &at->key, tag_text(&at->around));
  return key_of(kind, &spot, text);
}

static void mark(Marks *m, MarkKind kind, StoreHash key, StoreHash place) {
  Mark *to;
  if (m->len == m->room) {
    m->room = m->room ? m->room * 2 : 64;
    m->at = realloc(m->at, m->room * sizeof *m->at);
    if (!m->at) die(TOOL_FAILURE, "out of memory");
  }
  to = &m->at[m->len++];
  memset(to, 0, sizeof *to);
  to->kind = kind;
  to->key = key;
  to->place = place;
}

/* The key of an item in the level at. own is the digest of its attributes. */
static StoreHash item_key(char kind, const Level *at, const StoreHash *own, M1Bytes text) {
  StoreHash head = unit_key(kind, at, tag_text(own));
  return key_of('N', &head, text);
}

/* The open code block of the doc comments that are read now. fence: its
   character, or 0 if no block is open. test: rustdoc runs the block. */
typedef struct { unsigned char fence; size_t width; int test, inner; Sha256 text; } Doc;

static void hash_line(Doc *doc, M1Bytes line) {
  if ((line.len && !sha_update(&doc->text, line.data, line.len)) || !sha_update(&doc->text, "\n", 1))
    die(TOOL_FAILURE, "cannot hash");
}

/* The doc comments of one item end here, and so does an open code block. */
static void end_doc(Marks *out, const Level *at, Doc *doc) {
  StoreHash text;
  if (doc->fence && doc->test) {
    sha_finish(&doc->text, &text);
    mark(out, M_UNIT, unit_key('C', at, tag_text(&text)), at->key);
  }
  doc->fence = 0;
}

static int is_number(M1Bytes text) {
  size_t i = 0;
  while (i < text.len && digit(text.data[i])) ++i;
  return text.len && i == text.len;
}

static int starts(M1Bytes text, const char *word) {
  size_t n = strlen(word);
  return text.len >= n && !memcmp(text.data, word, n);
}

/* Decide as rustdoc does if a code block is a test. A word that it does not
   know names a different language, but not after a word that it knows. */
static int runs(M1Bytes info) {
  static const char *const words[] = {
    "rust", "should_panic", "no_run", "compile_fail", "test_harness", "standalone", "standalone_crate"
  };
  size_t start = 0, end, i;
  int rust = 0, other = 0;
  for (end = 0; end <= info.len; ++end) {
    M1Bytes word;
    int known;
    if (end < info.len && !memchr(", \t", info.data[end], 3)) continue;
    word = slice(info, start, end);
    start = end + 1;
    if (!word.len) continue;
    if (is_word(word, "ignore")) return 0;
    known = starts(word, "ignore-") || starts(word, "edition") ||
            (word.len == 5 && word.data[0] == 'E' && is_number(slice(word, 1, 5)));
    for (i = 0; !known && i < sizeof words / sizeof *words; ++i) known = is_word(word, words[i]);
    rust |= is_word(word, "rust") || (known && !other);
    other |= !known;
  }
  return rust || !other;
}

/* Read one line of a doc comment. star: the line can start with a "*". */
static void doc_line(Marks *out, const Level *at, Doc *doc, M1Bytes line, int star) {
  size_t i = 0, first;
  unsigned char fence;
  while (i < line.len && (line.data[i] == ' ' || line.data[i] == '\t')) ++i;
  if (star && i < line.len && line.data[i] == '*')
    for (++i; i < line.len && (line.data[i] == ' ' || line.data[i] == '\t');) ++i;
  first = i;
  fence = i < line.len && (line.data[i] == '`' || line.data[i] == '~') ? line.data[i] : 0;
  while (fence && i < line.len && line.data[i] == fence) ++i;
  line = slice(line, doc->fence ? 0 : i, line.len);
  if (doc->fence) {
    size_t rest = i;
    while (rest < line.len && (line.data[rest] == ' ' || line.data[rest] == '\t')) ++rest;
    if (fence == doc->fence && i - first >= doc->width && rest == line.len) end_doc(out, at, doc);
    else hash_line(doc, line);
  } else if (i - first >= 3 && !(fence == '`' && line.len && memchr(line.data, '`', line.len))) {
    doc->fence = fence;
    doc->width = i - first;
    doc->test = runs(line);
    sha_init(&doc->text);
    hash_line(doc, line);
  }
}

/* Read a comment. One that is not a doc comment changes nothing. */
static void take_comment(Marks *out, const Level *at, Doc *doc, M1Bytes text) {
  int block = starts(text, "/*"), inner = starts(text, "//!") || starts(text, "/*!");
  int outer = block ? starts(text, "/**") && !starts(text, "/***") && !starts(text, "/**/")
                    : starts(text, "///") && !starts(text, "////");
  size_t next = 0;
  Line l;
  if (!inner && !outer) return;
  if (doc->inner != inner) end_doc(out, at, doc);
  doc->inner = inner;
  text = slice(text, 3, block && text.len >= 5 ? text.len - 2 : text.len);
  if (!text.len) doc_line(out, at, doc, text, 0);
  while (line_at(text, next, &l)) {
    doc_line(out, at, doc, slice(text, l.start, l.end), block);
    next = l.next;
  }
}

static int is_attribute(TSNode node) {
  return is_type(node, "attribute_item") || is_type(node, "inner_attribute_item");
}

/* Read the doc comments in an item, such as those of its fields. */
static void read_docs(Marks *out, const Level *at, M1Bytes src, TSNode item) {
  TSTreeCursor cursor = ts_tree_cursor_new(item);
  Doc doc;
  int more = 1;
  memset(&doc, 0, sizeof doc);
  while (more) {
    TSNode node = ts_tree_cursor_current_node(&cursor);
    int leaf = is_comment(node) || is_attribute(node);
    if (is_comment(node)) take_comment(out, at, &doc, text_of(src, node));
    if (!leaf) end_doc(out, at, &doc);
    if (!leaf && ts_tree_cursor_goto_first_child(&cursor)) continue;
    while (more && !ts_tree_cursor_goto_next_sibling(&cursor))
      more = ts_tree_cursor_goto_parent(&cursor);
  }
  end_doc(out, at, &doc);
  ts_tree_cursor_delete(&cursor);
}

/* Read the inner attributes of a level before its items, because a doc comment
   can stand above them. An inner cfg(test) makes the file or mod a test level.
   The cursor starts and ends at the first node of the level. */
static void enter(Marks *out, M1Bytes src, TSTreeCursor *cursor, Level *now) {
  do {
    TSNode node = ts_tree_cursor_current_node(cursor);
    if (!is_type(node, "inner_attribute_item")) continue;
    if (now->mod && !now->test && test_cfg(node, src)) {
      now->test = 1;
      mark(out, M_PLACE, now->key, now->key);
    }
    if (now->test) mark(out, M_INNER, key_of('I', &now->key, text_of(src, node)), now->key);
    if (now->mod && !harmless(node, src)) now->around = key_of('I', &now->around, text_of(src, node));
  } while (ts_tree_cursor_goto_next_sibling(cursor));
  ts_tree_cursor_goto_parent(cursor);
  ts_tree_cursor_goto_first_child(cursor);
}

/* Mark one item. own is the digest of its attributes. Return 1 if the nodes
   below it must be read too. A mod that has a body is not a unit: its header
   is one, and so is each of its items. The tests in the file of a mod do not
   run without its declaration, so keep the name and the attributes of each
   declaration. Its visibility has no effect on them. */
static int take_item(Marks *out, M1Bytes src, TSNode node, const StoreHash *own,
                     const Level *now, Level *next) {
  TSNode body = field(node, "body");
  if (is_type(node, "mod_item")) {
    M1Bytes name = text_of(src, field(node, "name"));
    if (ts_node_is_null(body)) {
      mark(out, M_UNIT, item_key('D', now, own, name), now->key);
      return 0;
    }
    next->key = key_of('M', &now->key, name);
    next->around = key_of('G', &now->around, tag_text(own));
    next->mod = 1;
    next->list = 0;
    if (!next->test) return 1;
    mark(out, M_UNIT, item_key('H', now, own, slice(src, ts_node_start_byte(node), ts_node_start_byte(body))), now->key);
    mark(out, M_PLACE, next->key, next->key);
    return 1;
  }
  if (next->test || proptest_block(node, src)) {
    mark(out, M_UNIT, item_key('U', now, own, text_of(src, node)), now->key);
    return 0;
  }
  if (ts_node_is_error(node)) return 1;
  if (!is_type(node, "impl_item") && !is_type(node, "trait_item") &&
      !is_type(node, "foreign_mod_item")) return 0;
  next->key = key_of('A', &now->key, nothing);
  next->mod = 0;
  next->list = 0;
  return 1;
}

static int mark_order(const void *x, const void *y) {
  const Mark *a = x, *b = y;
  int c = (a->kind > b->kind) - (a->kind < b->kind);
  return c ? c : strcmp(a->key.tag, b->key.tag);
}

/* Mark the test code of one tree. The levels are on the heap, because a file
   can hold a very large number of mods, one in the other. */
static Marks collect(const TSTree *tree, M1Bytes src, int test) {
  TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(tree));
  Marks out = {NULL, 0, 0};
  size_t depth = 0, room = 64;
  Level *level = grab(room * sizeof *level);
  int held = 0, marked = 0, more = ts_tree_cursor_goto_first_child(&cursor);
  const StoreHash none = digest(nothing);
  StoreHash own = none;
  Doc doc;
  memset(&doc, 0, sizeof doc);
  level[0].key = none;
  level[0].around = none;
  level[0].test = test;
  level[0].list = 1;
  level[0].mod = 1;
  if (test) mark(&out, M_PLACE, level[0].key, level[0].key);
  if (more) enter(&out, src, &cursor, &level[0]);
  while (more) {
    TSNode node = ts_tree_cursor_current_node(&cursor);
    Level *now = &level[depth];
    Level next = *now;
    int down = 0;
    if (!held) own = none;
    if (!is_comment(node) && !is_attribute(node)) end_doc(&out, now, &doc);
    if (!now->list) {
      down = next.list = is_type(node, "declaration_list");
    } else if (is_type(node, "attribute_item")) {
      if (!harmless(node, src)) own = key_of('O', &own, text_of(src, node));
      held = 1;
      marked |= test_attribute(node, src);
    } else if (is_comment(node)) {
      if (!now->test) take_comment(&out, now, &doc, text_of(src, node));
    } else if (ts_node_is_named(node) && !is_attribute(node) && !is_type(node, "empty_statement")) {
      next.test = now->test || marked;
      down = take_item(&out, src, node, &own, now, &next);
      if (!down && !next.test) read_docs(&out, now, src, node);
      held = marked = 0;
    }
    if (down && ts_tree_cursor_goto_first_child(&cursor)) {
      if (++depth == room) {
        room *= 2;
        level = realloc(level, room * sizeof *level);
        if (!level) die(TOOL_FAILURE, "out of memory");
      }
      level[depth] = next;
      if (next.list) enter(&out, src, &cursor, &level[depth]);
      continue;
    }
    while (more && !ts_tree_cursor_goto_next_sibling(&cursor)) {
      end_doc(&out, &level[depth], &doc);
      more = depth && ts_tree_cursor_goto_parent(&cursor);
      depth -= depth != 0;
      held = marked = 0;
    }
  }
  free(level);
  ts_tree_cursor_delete(&cursor);
  if (out.len) qsort(out.at, out.len, sizeof *out.at, mark_order);
  return out;
}

static int has_mark(const Marks *m, MarkKind kind, const StoreHash *key) {
  Mark want;
  memset(&want, 0, sizeof want);
  want.kind = kind;
  want.key = *key;
  return m->len && bsearch(&want, m->at, m->len, sizeof want, mark_order) != NULL;
}

/* Each old mark must be there at least as often as before. A new inner
   attribute is a change only in a test file or test mod that was there. */
static int tests_change(const Marks *old, const Marks *now) {
  size_t i = 0, j;
  for (j = 0; i < old->len && j < now->len; ++j) {
    int c = mark_order(&old->at[i], &now->at[j]);
    if (c < 0) return 1;
    i += c == 0;
  }
  if (i < old->len) return 1;
  for (j = 0; j < now->len; ++j) {
    const Mark *m = &now->at[j];
    if (m->kind == M_INNER && !has_mark(old, M_INNER, &m->key) &&
        has_mark(old, M_PLACE, &m->place)) return 1;
  }
  return 0;
}

/* A file has at most 1 MiB, and so have all new texts together, so these
   sums stay small. */
static M1Bytes splice(const Plan *p, Item *const *order, int file) {
  M1Bytes old = p->file[file].old, out;
  size_t i, size = old.len, at = 0, used = 0;
  unsigned char *data;
  for (i = 0; i < p->items; ++i)
    if (order[i]->file == file) size += order[i]->text.len;
  data = grab(size);
  for (i = 0; i < p->items; ++i) {
    const Item *it = order[i];
    if (it->file != file) continue;
    copy(data + used, old.data + at, it->span.start - at);
    used += it->span.start - at;
    copy(data + used, it->text.data, it->text.len);
    used += it->text.len;
    at = it->span.end;
  }
  copy(data + used, old.data + at, old.len - at);
  out.data = data;
  out.len = used + old.len - at;
  return out;
}

/* Is the declaration "mod NAME;" in this file test code? */
static int declares_test(M1Bytes src, M1Bytes name) {
  TSTree *tree = parse(src);
  TSTreeCursor cursor;
  int found = 0, whole = 0, held = 0, more;
  if (!tree) return 0;
  cursor = ts_tree_cursor_new(ts_tree_root_node(tree));
  more = ts_tree_cursor_goto_first_child(&cursor);
  while (more && !found) {
    TSNode node = ts_tree_cursor_current_node(&cursor);
    if (is_type(node, "attribute_item")) held |= test_cfg(node, src);
    else if (is_type(node, "inner_attribute_item")) whole |= test_cfg(node, src);
    else if (!is_comment(node)) {
      found = (held || whole) && is_type(node, "mod_item") && ts_node_is_null(field(node, "body")) &&
              same_bytes(text_of(src, field(node, "name")), name);
      held = 0;
    }
    more = ts_tree_cursor_goto_next_sibling(&cursor);
  }
  ts_tree_cursor_delete(&cursor);
  ts_tree_delete(tree);
  return found;
}

static M1Bytes glue(M1Bytes a, const char *b) {
  size_t n = strlen(b);
  unsigned char *data = grab(a.len + n);
  M1Bytes out;
  copy(data, a.data, a.len);
  copy(data + a.len, b, n);
  out.data = data;
  out.len = a.len + n;
  return out;
}

/* Is the .rs file at path the file of a mod that is test code? Look in the
   files of the tree that can declare it, and then for the file of the mod
   around it. Each step looks at a shorter path. */
static int below_test(const char *tree, M1Bytes paths, M1Bytes path) {
  static const char *const parents[] = {"lib.rs", "main.rs", "mod.rs", ".rs"};
  size_t end = path.len - 3, at, i;
  M1Bytes name, dir;
  if (end >= 4 && !memcmp(path.data + end - 4, "/mod", 4)) end -= 4;
  for (at = end; at && path.data[at - 1] != '/';) --at;
  name = slice(path, at, end);
  dir = slice(path, 0, at);
  /* A nested module may itself be named lib or main. */
  for (i = 0; i < 3 + (at != 0); ++i) {
    File parent;
    memset(&parent, 0, sizeof parent);
    parent.path = glue(slice(dir, 0, at - (i == 3)), parents[i]);
    if (same_bytes(parent.path, path) || fetch(tree, paths, &parent) != R_OKAY) continue;
    if (declares_test(parent.old, name)) return 1;
    if (i > 1) return below_test(tree, paths, parent.path);
  }
  return 0;
}

/* Judge the new bytes of a file. For a file that exists, find also if the
   answer changes its test code. A file that is not Rust has no units, so there
   each edit of a test file is a change. */
static Reason judge(const char *tree, M1Bytes paths, File *f) {
  int test = test_path(f->path);
  TSTree *old = NULL, *now;
  Reason reason;
  if (f->now.len > FILE_CAP) return R_LIMIT;
  if (!is_rust(f->path)) {
    f->touched = !f->fresh && test;
    return R_OKAY;
  }
  if (!f->fresh && !(old = parse(f->old))) return R_LIMIT;
  now = parse(f->now);
  reason = !now ? R_LIMIT : errors(now) > (old ? errors(old) : 0) ? R_PARSE : R_OKAY;
  if (old && reason == R_OKAY) {
    int whole = test || below_test(tree, paths, f->path);
    Marks before = collect(old, f->old, whole), after = collect(now, f->now, whole);
    f->touched = tests_change(&before, &after);
    free(before.at);
    free(after.at);
  }
  if (old) ts_tree_delete(old);
  if (now) ts_tree_delete(now);
  return reason;
}

/* Make the new bytes of each file. If a block of the file is refused, its
   other blocks alone show nothing, so do not judge that file. */
static void results(Plan *p, Item *const *order, const char *tree, M1Bytes paths) {
  size_t i;
  int n;
  for (n = 0; n < (int)p->files; ++n) {
    File *f = &p->file[n];
    Item *first = NULL;
    int refused = 0;
    for (i = 0; i < p->items; ++i) {
      Item *it = &p->item[i];
      if (it->file != n) continue;
      if (it->reason != R_OKAY) refused = 1;
      else if (!first) first = it;
    }
    if (!first || refused) continue;
    f->fresh = first->create;
    f->now = f->fresh ? first->text : splice(p, order, n);
    first->reason = judge(tree, paths, f);
    f->ready = first->reason == R_OKAY;
  }
}

static void grant(const char *tree, M1Bytes paths, Read *r) {
  File f;
  size_t i, lines;
  if (r->reason != R_OKAY) return;
  if (r->ranged && (!r->from || r->backward)) {
    r->reason = R_SYNTAX;
    return;
  }
  /* Before each look at the disk, because a sandbox can refuse it. */
  if (valid_path(r->path) && secret_path((const char *)r->path.data, r->path.len)) {
    r->reason = R_SECRET;
    return;
  }
  memset(&f, 0, sizeof f);
  f.path = r->path;
  r->reason = fetch(tree, paths, &f);
  if (r->reason != R_OKAY) return;
  lines = f.old.len && !ends(f.old, '\n');
  for (i = 0; i < f.old.len; ++i) lines += f.old.data[i] == '\n';
  if (!lines) {
    r->reason = R_EMPTY;
    return;
  }
  if (!r->ranged) {
    r->from = 1;
    r->to = lines;
  }
  if (r->from > lines) r->from = lines;
  if (r->to > lines) r->to = lines;
}

/* Decide each block and each read. Return the exit code. */
static int decide(Plan *p, Item **order, const char *tree, M1Bytes paths) {
  size_t i, refused = 0;
  for (i = 0; i < p->items; ++i) {
    Item *it = &p->item[i];
    order[i] = it;
    if (it->reason == R_OKAY) {
      File *f = &p->file[it->file];
      if (!f->known[it->create]) f->verdict[it->create] = admit(tree, paths, f, it->create);
      f->known[it->create] = 1;
      it->reason = f->verdict[it->create];
      if (it->reason == R_OKAY && !it->create) it->reason = bind(f, it);
      else if (it->reason == R_OKAY && copied_numbers(it->text)) it->reason = R_NUMBERED;
    }
  }
  qsort(order, p->items, sizeof *order, item_order);
  overlaps(p, order);
  results(p, order, tree, paths);
  p->edits = p->creates = 0;
  for (i = 0; i < p->items; ++i) {
    Item *it = &p->item[i];
    if (it->reason != R_OKAY) {
      it->span.start = it->span.end = 0;
      ++refused;
    } else if (it->create) ++p->creates;
    else ++p->edits;
  }
  qsort(order, p->items, sizeof *order, item_order);
  if (p->items) p->reads = p->finds = 0;
  refused += bad_finds(p);
  for (i = 0; i < p->reads; ++i) {
    grant(tree, paths, &p->read[i]);
    refused += p->read[i].reason != R_OKAY;
  }
  qsort(p->read, p->reads, sizeof *p->read, read_order);
  if (refused) return REFUSED;
  return p->items ? USABLE : p->reads || p->finds ? ONLY_READS : REFUSED;
}

/* ---- output ---- */

static void print_refusal(Reason reason, size_t line, M1Bytes path) {
  printf("refuse\t%s\t%zu\t", reason_name[reason], line);
  show_path(path);
  putchar('\n');
}

static void print_rows(const Plan *p, Item *const *order) {
  size_t i, reads = 0, refused = 0;
  int last = -1;
  for (i = 0; i < p->items; ++i) {
    const Item *it = order[i];
    StoreHash now;
    if (it->reason != R_OKAY) continue;
    now = digest(it->text);
    if (!it->create && it->file != last) {
      const File *f = &p->file[it->file];
      last = it->file;
      printf("file\t");
      show_path(it->path);
      printf("\t%s\t%zu\n", f->hash.tag, f->old.len);
    }
    printf(it->create ? "create\t" : "edit\t");
    show_path(it->path);
    if (!it->create) {
      StoreHash old = digest(slice(p->file[it->file].old, it->span.start, it->span.end));
      printf("\t%zu\t%zu\t%s", it->span.start, it->span.end, old.tag);
    }
    printf("\t%s\t%zu\n", now.tag, it->text.len);
  }
  for (i = 0, last = -1; i < p->items; ++i) {
    int file = order[i]->file;
    if (file < 0 || file == last) continue;
    last = file;
    if (!p->file[file].touched) continue;
    printf("testchange\t");
    show_path(p->file[file].path);
    putchar('\n');
  }
  for (i = 0; i < p->reads; ++i) {
    const Read *r = &p->read[i];
    if (r->reason != R_OKAY) continue;
    ++reads;
    printf("read\t");
    show_path(r->path);
    printf("\t%zu\t%zu\n", r->from, r->to);
  }
  for (i = 0; !bad_finds(p) && i < p->finds; ++i) {
    ++reads;
    printf("find\t");
    show(p->find[i].text, '?');
    putchar('\n');
  }
  for (i = 0; i < p->kept; ++i) {
    printf("plan\t");
    show(p->note[i], ' ');
    putchar('\n');
  }
  if (p->notes > p->kept) printf("plan\t%zu more lines were cut\n", p->notes - p->kept);
  for (i = 0; i < p->whys; ++i) {
    printf("why\t");
    show(p->why[i], ' ');
    putchar('\n');
  }
  for (i = 0; i < p->items; ++i) {
    if (order[i]->reason == R_OKAY) continue;
    ++refused;
    print_refusal(order[i]->reason, order[i]->line, order[i]->path);
  }
  for (i = 0; i < p->reads; ++i) {
    if (p->read[i].reason == R_OKAY) continue;
    ++refused;
    print_refusal(p->read[i].reason, p->read[i].line, p->read[i].path);
  }
  for (i = 0; i < p->finds; ++i) {
    static const M1Bytes none = {NULL, 0};
    if (p->find[i].reason == R_OKAY) continue;
    ++refused;
    print_refusal(p->find[i].reason, p->find[i].line, none);
  }
  printf("total\t%zu\t%zu\t%zu\t%zu\n", p->edits, p->creates, reads, refused);
  if (fflush(stdout) || ferror(stdout)) die(TOOL_FAILURE, "cannot write the rows");
}

/* ---- apply ---- */

static int write_all(int fd, M1Bytes b) {
  size_t at = 0;
  while (at < b.len) {
    ssize_t n = write(fd, b.data + at, b.len - at);
    if (n < 0 && errno != EINTR) return 0;
    if (n > 0) at += (size_t)n;
  }
  return 1;
}

/* Write the new bytes to a temporary file in the directory of the target. */
static int stage(const char *tree, File *f) {
  static const char name[] = ".fix-bind.XXXXXX";
  char *full = join(tree, f->path), *part = full + strlen(tree) + 1, *slash;
  char *temp;
  size_t i, dir;
  int fd, ok = 1;
  for (i = 0; f->fresh && ok && part[i]; ++i) {
    if (part[i] != '/') continue;
    part[i] = 0;
    ok = !mkdir(full, 0777) || errno == EEXIST;
    part[i] = '/';
  }
  slash = strrchr(full, '/');
  if (!ok || !slash) {
    free(full);
    return 0;
  }
  dir = (size_t)(slash - full) + 1;
  temp = grab(dir + sizeof name);
  memcpy(temp, full, dir);
  memcpy(temp + dir, name, sizeof name);
  free(full);
  fd = mkstemp(temp);
  if (fd < 0) return 0;
  f->temp = temp;
  ok = write_all(fd, f->now) && !fchmod(fd, f->mode);
  return !close(fd) && ok;
}

static void give_up(Plan *p, const char *message) {
  size_t i;
  for (i = 0; i < p->files; ++i)
    if (p->file[i].temp) unlink(p->file[i].temp);
  die(TOOL_FAILURE, message);
}

/* Write all temporary files first. A full disk or a closed directory then
   stops the work before the first file of the tree changes. */
static void apply(const char *tree, Plan *p) {
  mode_t mask = umask(0);
  size_t i;
  umask(mask);
  for (i = 0; i < p->files; ++i) {
    File *f = &p->file[i];
    if (!f->ready) continue;
    if (f->fresh) f->mode = 0666 & ~mask;
    if (!stage(tree, f)) give_up(p, "cannot write a file in the tree");
  }
  for (i = 0; i < p->files; ++i) {
    File *f = &p->file[i];
    char *full;
    if (!f->ready) continue;
    full = join(tree, f->path);
    if (rename(f->temp, full)) give_up(p, "cannot replace a file in the tree");
    f->temp = NULL;
    free(full);
  }
}

int main(int argc, char **argv) {
  static Plan plan;
  static Item *order[ITEMS];
  struct stat st;
  M1Bytes paths;
  size_t i, whys = 0;
  int code;
  if (argc != 5 || (strcmp(argv[1], "check") && strcmp(argv[1], "apply")))
    die(BAD_INPUT, "usage: fix-bind check|apply TREE PATHS ANSWER");
  if (stat(argv[2], &st) || !S_ISDIR(st.st_mode)) die(BAD_INPUT, "TREE is not a directory");
  paths = input(argv[3], PATHS_CAP, "cannot open PATHS, or it is above 16 MiB");
  if (paths.len && memchr(paths.data, 0, paths.len)) die(BAD_INPUT, "PATHS holds a zero byte");
  plan.answer = input(argv[4], ANSWER_CAP, "cannot open ANSWER, or it is above 1 MiB");
  for (i = 0; i < plan.answer.len; ++i) whys += plan.answer.data[i] == 'W';
  plan.why = grab(whys * sizeof *plan.why);
  scan(&plan);
  code = decide(&plan, order, argv[2], paths);
  if (code == USABLE && !strcmp(argv[1], "apply")) apply(argv[2], &plan);
  print_rows(&plan, order);
  return code;
}
