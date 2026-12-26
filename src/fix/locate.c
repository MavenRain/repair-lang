/* Rank the Rust definitions of a work tree against the text of one issue.
   Usage: fix-locate TREE PATHS ISSUE
   PATHS is the output of git ls-files. The output has two kinds of rows:
     cite PATH LINE
     def RANK PATH KIND NAME FROMLINE TOLINE START END SCORE WHY
   Fields are separated by a tab. The same input gives the same bytes.
   Exit 2 means bad arguments or bad input. Exit 3 means a tool failure. */
#ifndef __APPLE__
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "secret.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <tree_sitter/api.h>

extern const TSLanguage *tree_sitter_rust(void);

enum { BAD = 2, TOOL = 3 };
enum {
  FILE_CAP = 1 << 20, TOTAL_CAP = 64 << 20, PATHS_CAP = 32 << 20, ISSUE_CAP = 1 << 20,
  PATH_CAP = 4096, PATH_ROWS = 1 << 20, NAME_CAP = 256, WORD_CAP = 128,
  DEF_CAP = 1 << 20, HIT_CAP = 1 << 25, CITE_CAP = 50, RANGE_CAP = 1000,
  DEF_ROWS = 400, IMPL_LINES = 200, DEPTH = 64, TICKS = 1 << 18,
  LINE_CAP = 10000000, READ_STEP = 1 << 16, FULL_CAP = 2 * NAME_CAP + 2
};

/* The boosts are on the scale of the BM25 value. A cited line is worth more
   than a cited file, and a cited file is worth more than a name. */
static const double K1 = 1.2, B = 0.75;
static const double BOOST_NAMED = 12.0, BOOST_FILE = 20.0, BOOST_LINE = 40.0;

typedef struct { const unsigned char *data; size_t len; } Text;
typedef struct { unsigned char *data; size_t len, cap; } Buffer;
typedef struct { char *text; const char **item; size_t len, cap, items; } Set;
typedef struct { uint32_t path, from, to; } Range;
typedef struct { uint32_t path, line; } Cite;
typedef struct { uint32_t term, count; } Hit;
typedef struct {
  size_t name, hit, hits, start, end;
  uint64_t words;
  const char *kind, *why;
  uint32_t path, from, to;
  int64_t score;
} Def;

typedef struct {
  const char **path, **tail;   /* sorted from the start and from the end */
  size_t paths, quoted;
  Set term, named;             /* words and full names of the issue */
  uint32_t *tally, *with;      /* count in one definition, definitions with it */
  size_t *touched, touches;
  Def *def;
  size_t defs, def_cap;
  Hit *hit;
  size_t hits, hit_cap;
  char *name;
  size_t name_len, name_cap;
  size_t *line, lines, line_cap;
  Cite cite[CITE_CAP];
  Range range[RANGE_CAP];
  size_t cites, ranges;
  Text file;
  uint32_t file_path, weight;
  uint64_t words, total;
} Rank;

typedef enum { GOT, LARGE, LINK, MISSING, STRANGE, SLOW, FAILED, GOTS } Got;

static int fail(int code, const char *what) {
  fprintf(stderr, "fix-locate: %s\n", what);
  return code;
}

static int memory(void) { return fail(TOOL, "out of memory"); }

/* Return DATA with room for NEED items. On NULL the caller keeps DATA. */
static void *grown(void *data, size_t *cap, size_t need, size_t size) {
  size_t next = *cap ? *cap : 64;
  void *p;
  if (data && need <= *cap) return data;
  while (next < need) {
    if (next > SIZE_MAX / 2) return NULL;
    next *= 2;
  }
  if (next > SIZE_MAX / size) return NULL;
  p = realloc(data, next * size);
  if (p) *cap = next;
  return p;
}

static int by_text(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Compare from the last byte, so that all paths with one suffix are together. */
static int compare_tail(const char *x, const char *y) {
  size_t i = strlen(x), j = strlen(y);
  while (i && j) {
    unsigned char c = (unsigned char)x[--i], d = (unsigned char)y[--j];
    if (c != d) return c < d ? -1 : 1;
  }
  return (i > 0) - (j > 0);
}

static int by_tail(const void *a, const void *b) {
  return compare_tail(*(const char *const *)a, *(const char *const *)b);
}

static int set_add(Set *s, const void *data, size_t len) {
  char *next;
  if (len >= SIZE_MAX - s->len) return memory();
  next = grown(s->text, &s->cap, s->len + len + 1, 1);
  if (!next) return memory();
  s->text = next;
  memcpy(next + s->len, data, len);
  s->len += len;
  next[s->len++] = 0;
  ++s->items;
  return 0;
}

/* Sort the items and drop equal ones. No item can be added after this. */
static int set_close(Set *s) {
  size_t i, at = 0, keep = 0;
  if (!s->items) return 0;
  if (s->items > SIZE_MAX / sizeof *s->item) return memory();
  s->item = malloc(s->items * sizeof *s->item);
  if (!s->item) return memory();
  for (i = 0; i < s->items; ++i) {
    s->item[i] = s->text + at;
    at += strlen(s->text + at) + 1;
  }
  qsort(s->item, s->items, sizeof *s->item, by_text);
  for (i = 0; i < s->items; ++i)
    if (!keep || strcmp(s->item[keep - 1], s->item[i])) s->item[keep++] = s->item[i];
  s->items = keep;
  return 0;
}

static const char **find(const char **item, size_t items, const char *word) {
  return items ? bsearch(&word, item, items, sizeof *item, by_text) : NULL;
}

static int digit(unsigned c) { return c >= '0' && c <= '9'; }
static int upper(unsigned c) { return c >= 'A' && c <= 'Z'; }
static int lower(unsigned c) { return c >= 'a' && c <= 'z'; }

static int starts(Text t, size_t at, const char *want) {
  size_t len = strlen(want);
  return at <= t.len && len <= t.len - at && !memcmp(t.data + at, want, len);
}

/* Return the width of the code point at AT, or 0 if it is not valid UTF-8. */
static size_t decode(Text t, size_t at, uint32_t *code) {
  static const uint32_t least[] = {0, 0x80, 0x800, 0x10000};
  unsigned c = t.data[at];
  size_t i, more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
  *code = c;
  if (c < 0x80) return 1;
  if (c < 0xc2 || c > 0xf4 || t.len - at <= more) return 0;
  *code = c & (0x3fu >> more);
  for (i = 1; i <= more; ++i) {
    unsigned d = t.data[at + i];
    if ((d & 0xc0) != 0x80) return 0;
    *code = *code << 6 | (d & 0x3f);
  }
  if (*code < least[more] || *code > 0x10ffff || (*code >= 0xd800 && *code < 0xe000)) return 0;
  return more + 1;
}

/* Say if a letter, a digit or an underscore is at AT, and give its width.
   Above ASCII, all but the common punctuation and symbols count as letters. */
static int letter(Text t, size_t at, size_t *width) {
  uint32_t c;
  size_t n = decode(t, at, &c);
  *width = n ? n : 1;
  if (!n) return 0;
  if (c < 0x80) return digit(c) || upper(c) || lower(c) || c == '_';
  return c >= 0xc0 && c != 0xd7 && c != 0xf7 && (c < 0x2000 || c > 0x2bff) &&
         (c < 0x3000 || c > 0x3020) && (c < 0xfe00 || c > 0xfe6f) &&
         (c < 0xff00 || c > 0xff0f) && (c < 0x1f000 || c > 0x1faff);
}

/* Words with no value for a search. Main sorts them. */
static const char *STOP[] = {
  "about", "after", "all", "also", "and", "any", "are", "async", "await", "because",
  "been", "before", "being", "both", "break", "but", "can", "const", "continue", "could",
  "crate", "did", "does", "dyn", "each", "else", "enum", "extern", "false", "for", "from",
  "had", "has", "have", "here", "how", "however", "impl", "instead", "into", "its", "just",
  "let", "loop", "match", "may", "might", "mod", "more", "most", "move", "must", "mut",
  "not", "now", "one", "only", "other", "our", "out", "please", "pub", "ref", "return",
  "same", "see", "self", "should", "some", "src", "static", "struct", "such", "super",
  "than", "that", "the", "their", "them", "then", "there", "these", "they", "this",
  "those", "trait", "true", "type", "unsafe", "use", "used", "using", "very", "via",
  "was", "were", "what", "when", "where", "which", "while", "who", "will", "with",
  "would", "you", "your"
};

/* Copy one word in lower case. Say if it counts for a search. */
static int counted(Text t, size_t from, size_t end, char *low) {
  size_t i, len = end - from;
  if (len < 3 || len > WORD_CAP) return 0;
  for (i = 0; i < len; ++i) {
    unsigned char c = t.data[from + i];
    low[i] = (char)(upper(c) ? c - 'A' + 'a' : c);
  }
  low[len] = 0;
  return !find(STOP, sizeof STOP / sizeof *STOP, low);
}

typedef int (*Take)(Rank *, const char *);

static int word(Rank *r, Text t, size_t from, size_t end, Take take) {
  char low[WORD_CAP + 1];
  return counted(t, from, end, low) ? take(r, low) : 0;
}

/* A new part begins at the S of parseSource and at the S of HTTPServer. */
static int turns(Text t, size_t at, size_t end) {
  return upper(t.data[at]) &&
         (!upper(t.data[at - 1]) || (at + 1 < end && lower(t.data[at + 1])));
}

/* Give the whole identifier, then its parts if there is more than one. */
static int identifier(Rank *r, Text t, size_t from, size_t end, Take take) {
  size_t i, part = from;
  int s = word(r, t, from, end, take);
  for (i = from; !s && i <= end; ++i) {
    int line = i < end && t.data[i] == '_';
    if (i < end && !line && !(i > part && turns(t, i, end))) continue;
    if (i > part && !(part == from && i == end)) s = word(r, t, part, i, take);
    part = line ? i + 1 : i;
  }
  return s;
}

/* FROM to AT is a run of letters. If it is the scheme of a URL, give the end of
   that URL. If not, give AT. */
static size_t url_end(Text t, size_t from, size_t at) {
  if (at == from || !starts(t, at, "://")) return at;
  while (at < t.len && t.data[at] > ' ' && !strchr("<>\"`)]", t.data[at])) ++at;
  return at;
}

/* The words of a URL do not count. */
static int words(Rank *r, Text t, Take take) {
  size_t at = 0, width = 1;
  int s = 0;
  while (!s && at < t.len) {
    size_t from = at, end;
    while (at < t.len && letter(t, at, &width)) at += width;
    end = at;
    at = url_end(t, from, end);
    if (at == from) at += width;
    else if (at == end && !digit(t.data[from])) s = identifier(r, t, from, end, take);
  }
  return s;
}

static int keep_term(Rank *r, const char *low) { return set_add(&r->term, low, strlen(low)); }

static int tally(Rank *r, const char *low) {
  const char **hit = find(r->term.item, r->term.items, low);
  r->words += r->weight;
  if (hit) {
    size_t k = (size_t)(hit - r->term.item);
    if (!r->tally[k]) r->touched[r->touches++] = k;
    r->tally[k] += r->weight;
  }
  return 0;
}

static size_t line_end(Text t, size_t at) {
  while (at < t.len && t.data[at] != '\n') ++at;
  return at;
}

static size_t past_blanks(Text t, size_t at) {
  while (at < t.len && (t.data[at] == ' ' || t.data[at] == '\t' || t.data[at] == '\r')) ++at;
  return at;
}

/* Give the end of the run of equal bytes at AT. */
static size_t run_end(Text t, size_t at) {
  size_t p = at;
  while (p < t.len && t.data[p] == t.data[at]) ++p;
  return p;
}

/* Say if the run from AT to END opens a fenced block. Only blanks and the marks
   of a quote or a list can come before it on its line. */
static int opens_fence(Text t, size_t at, size_t end) {
  size_t p = at;
  if (end - at < 3) return 0;
  for (; p && t.data[p - 1] != '\n'; --p)
    if (!strchr(" \t>-*+.)0123456789", t.data[p - 1])) return 0;
  if (t.data[at] == '~') return 1;
  for (p = end; p < t.len && t.data[p] != '\n'; ++p)
    if (t.data[p] == '`') return 0;
  return 1;
}

/* A fenced block with no closing line goes to the end of the text. */
static size_t fence_end(Text t, size_t at, size_t end) {
  size_t p = line_end(t, end);
  while (p < t.len) {
    size_t q = p + 1, close;
    while (q < t.len && strchr(" \t>", t.data[q])) ++q;
    close = q < t.len && t.data[q] == t.data[at] ? run_end(t, q) : q;
    p = line_end(t, q);
    if (close - q >= end - at && past_blanks(t, close) == p) return p;
  }
  return t.len;
}

/* A code span ends at the next run of the same length in the same paragraph. */
static size_t span_end(Text t, size_t at, size_t end) {
  size_t p = end;
  while (p < t.len) {
    size_t q = t.data[p] == '`' ? run_end(t, p) : p + 1;
    if (t.data[p] == '`' && q - p == end - at) return q;
    if (t.data[p] == '\n') {
      q = past_blanks(t, q);
      if (q == t.len || t.data[q] == '\n') return end;
    }
    p = q;
  }
  return end;
}

/* A run of backticks or tildes is at AT. Move AT to the text after the run and
   give the end of the code that it opens. An indented block is not code here,
   because prose in a list has the same indent. */
static size_t code_end(Text t, size_t *at) {
  size_t from = *at, end = run_end(t, from);
  if (opens_fence(t, from, end)) {
    *at = line_end(t, end);
    return fence_end(t, from, end);
  }
  *at = end;
  return t.data[from] == '`' ? span_end(t, from, end) : end;
}

/* Say if the bytes of a name or the bytes after it show that it is code. */
static int code_name(Text t, size_t from, size_t end) {
  size_t i;
  if (end < t.len && (t.data[end] == '(' || t.data[end] == '!' || starts(t, end, "::"))) return 1;
  for (i = from; i < end && t.data[i] != '_' && (i == from || !upper(t.data[i])); ++i) continue;
  return i < end;
}

/* Keep each identifier that the issue writes as code and each pair Type::name.
   A plain word such as main is not the name of a definition. */
static int full_names(Rank *r, Text t) {
  char low[WORD_CAP + 1];
  size_t at = 0, width = 1, prior = SIZE_MAX, code = 0;
  int s = 0;
  while (!s && at < t.len) {
    size_t from = at, end;
    while (at < t.len && letter(t, at, &width)) at += width;
    end = at;
    at = url_end(t, from, end);
    if (at == from || at != end) {
      if (at == from && at >= code && (t.data[at] == '`' || t.data[at] == '~')) code = code_end(t, &at);
      else if (at == from) at += width;
      prior = SIZE_MAX;
      continue;
    }
    if ((from < code || code_name(t, from, at)) && counted(t, from, at, low))
      s = set_add(&r->named, t.data + from, at - from);
    if (!s && prior != SIZE_MAX && at - prior <= FULL_CAP)
      s = set_add(&r->named, t.data + prior, at - prior);
    prior = SIZE_MAX;
    if (starts(t, at, "::")) {
      prior = from;
      at += 2;
    }
  }
  return s;
}

/* Read all of FD, at most CAP bytes, and put a zero byte after the text. */
static Got slurp(int fd, size_t cap, Buffer *out) {
  out->len = 0;
  for (;;) {
    ssize_t n;
    unsigned char *next = grown(out->data, &out->cap, out->len + READ_STEP, 1);
    if (!next) return FAILED;
    out->data = next;
    n = read(fd, next + out->len, out->cap - out->len - 1);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) return FAILED;
    if (!n) {
      next[out->len] = 0;
      return GOT;
    }
    out->len += (size_t)n;
    if (out->len > cap) return LARGE;
  }
}

static int load(const char *path, size_t cap, Buffer *out, const char *closed, const char *big) {
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  Got got;
  if (fd < 0) return fail(BAD, closed);
  got = slurp(fd, cap, out);
  close(fd);
  if (got == GOT) return 0;
  return got == LARGE ? fail(BAD, big) : fail(TOOL, "cannot read an input file");
}

/* A path must be relative and must stay inside the tree. */
static int inside(const char *path, size_t len) {
  size_t i, part = 0;
  if (!len || len > PATH_CAP) return 0;
  for (i = 0; i <= len; ++i) {
    unsigned char c = i < len ? (unsigned char)path[i] : '/';
    if (c < 32 || c == 127) return 0;
    if (c != '/') continue;
    if (i == part || (i - part == 1 && path[part] == '.') ||
        (i - part == 2 && path[part] == '.' && path[part + 1] == '.')) return 0;
    part = i + 1;
  }
  return 1;
}

/* Split the rows in place. Git puts quotes around a path with odd bytes.
   Such a row is not used, and the caller reports the count. */
static int index_paths(Rank *r, Buffer *b) {
  char *text = (char *)b->data;
  size_t at = 0, i, rows = 0, keep = 0, cap = 0;
  char message[96];
  while (at < b->len) {
    char *row = text + at, *end = memchr(row, '\n', b->len - at);
    size_t len = end ? (size_t)(end - row) : b->len - at;
    const char **next;
    at += len + 1;
    ++rows;
    if (len && row[0] == '"') {
      ++r->quoted;
      continue;
    }
    if (!inside(row, len)) {
      snprintf(message, sizeof message, "row %lu of PATHS is not a path in the tree",
               (unsigned long)rows);
      return fail(BAD, message);
    }
    if (r->paths == PATH_ROWS) return fail(BAD, "PATHS has over 1048576 rows");
    row[len] = 0;
    next = grown((void *)r->path, &cap, r->paths + 1, sizeof *next);
    if (!next) return memory();
    r->path = next;
    r->path[r->paths++] = row;
  }
  if (!r->paths) return 0;
  qsort((void *)r->path, r->paths, sizeof *r->path, by_text);
  for (i = 0; i < r->paths; ++i)
    if (!keep || strcmp(r->path[keep - 1], r->path[i])) r->path[keep++] = r->path[i];
  r->paths = keep;
  r->tail = malloc(keep * sizeof *r->tail);
  if (!r->tail) return memory();
  memcpy((void *)r->tail, (const void *)r->path, keep * sizeof *r->tail);
  qsort((void *)r->tail, keep, sizeof *r->tail, by_tail);
  return 0;
}

static int ends(const char *path, const char *tail) {
  size_t len = strlen(path), want = strlen(tail);
  return len >= want && !strcmp(path + len - want, tail);
}

/* Find the tracked path that WORD names. A bare file name must have only one
   owner in the whole tree. WHOLE means that WORD is a full path, not a name. */
static const char *tracked(const Rank *r, const char *name, int whole) {
  char key[PATH_CAP + 2];
  const char **full = find(r->path, r->paths, name);
  size_t low = 0, high = r->paths, found = 0, len = strlen(name);
  if (!len || len > PATH_CAP) return NULL;
  if (full && (whole || strchr(name, '/'))) return *full;
  key[0] = '/';
  memcpy(key + 1, name, len + 1);
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (compare_tail(r->tail[mid], key) < 0) low = mid + 1;
    else high = mid;
  }
  while (found < 2 && low + found < r->paths && ends(r->tail[low + found], key)) ++found;
  if (full) return found ? NULL : *full;
  return found == 1 ? r->tail[low] : NULL;
}

/* A number over LINE_CAP is not a line, so it reads as 0. */
static size_t number(Text t, size_t at, uint32_t *out) {
  uint32_t n = 0;
  while (at < t.len && digit(t.data[at])) {
    if (n <= LINE_CAP) n = n * 10 + (t.data[at] - (uint32_t)'0');
    ++at;
  }
  *out = n <= LINE_CAP ? n : 0;
  return at;
}

/* Read :12, :12-14, :12:5, #L12, #L12-L14 or #L12C1-L14C2 at AT. */
static size_t cited_lines(Text t, size_t at, int url, Range *range) {
  uint32_t column;
  size_t p = at;
  range->from = range->to = 0;
  if (url && p < t.len && t.data[p] == '?')
    while (p < t.len && t.data[p] > ' ' && t.data[p] != '#' && t.data[p] != ')') ++p;
  if (starts(t, p, "#L")) p = number(t, p + 2, &range->from);
  else if (p + 1 < t.len && t.data[p] == ':' && digit(t.data[p + 1]))
    p = number(t, p + 1, &range->from);
  else return at;
  if (p < t.len && t.data[p] == 'C') p = number(t, p + 1, &column);
  if (p + 1 < t.len && t.data[p] == '-') {
    size_t q = p + 1 + (t.data[p + 1] == 'L');
    if (q < t.len && digit(t.data[q])) p = number(t, q, &range->to);
  }
  if (range->to < range->from) range->to = range->from;
  return p;
}

/* Move FROM past ORG/REPO/blob/REV/. */
static int blob(Text t, size_t *from, size_t end) {
  size_t at = *from;
  unsigned part;
  for (part = 0; part < 4; ++part) {
    size_t begin = at;
    while (at < end && t.data[at] != '/') ++at;
    if (at == begin || at == end) return 0;
    if (part == 2 && (at - begin != 4 || memcmp(t.data + begin, "blob", 4))) return 0;
    ++at;
  }
  *from = at;
  return at < end;
}

/* The row of a path has the first line that the issue gives for it. The
   ranges keep every line, and the score uses all of them. */
static void cite(Rank *r, const char *path, Range range) {
  size_t i;
  range.path = (uint32_t)(find(r->path, r->paths, path) - r->path);
  for (i = 0; i < r->cites && r->cite[i].path != range.path; ++i) continue;
  if (i == CITE_CAP) return;
  if (i == r->cites) {
    r->cite[i].path = range.path;
    r->cite[i].line = 0;
    ++r->cites;
  }
  if (!r->cite[i].line) r->cite[i].line = range.from;
  if (range.from && r->ranges < RANGE_CAP) r->range[r->ranges++] = range;
}

static int path_byte(Text t, size_t at, size_t *width) {
  unsigned char c = t.data[at];
  return letter(t, at, width) || (c && strchr("-./+@", c));
}

/* A word needs a slash or a dot to be a path. So the file name Makefile is
   not a citation, and neither is a plain word that is also a file name. */
static void citations(Rank *r, Text t) {
  static const char HOST[] = "https://github.com/";
  size_t at = 0, width = 1;
  while (at < t.len) {
    char name[PATH_CAP + 1];
    const char *found;
    Range range;
    size_t from, end;
    int url = starts(t, at, HOST);
    if (url) at += sizeof HOST - 1;
    from = at;
    while (at < t.len && path_byte(t, at, &width)) at += width;
    if (at == from) {
      at += url ? 0 : width;
      continue;
    }
    end = at;
    at = cited_lines(t, at, url, &range);
    if (url && !blob(t, &from, end)) continue;
    while (end > from && t.data[end - 1] == '.') --end;
    while (end - from > 1 && t.data[from] == '.' && t.data[from + 1] == '/') from += 2;
    if (end == from || end - from > PATH_CAP) continue;
    memcpy(name, t.data + from, end - from);
    name[end - from] = 0;
    if (!strpbrk(name, "/.")) continue;
    found = tracked(r, name, url);
    if (!found && (name[0] == 'a' || name[0] == 'b') && name[1] == '/')
      found = tracked(r, name + 2, 1);
    if (found) cite(r, found, range);
  }
}

static int query(Rank *r, Text issue) {
  size_t room;
  int s = words(r, issue, keep_term);
  if (!s) s = full_names(r, issue);
  if (!s) s = set_close(&r->term);
  if (!s) s = set_close(&r->named);
  if (s) return s;
  room = r->term.items ? r->term.items : 1;
  r->tally = calloc(room, sizeof *r->tally);
  r->with = calloc(room, sizeof *r->with);
  r->touched = calloc(room, sizeof *r->touched);
  if (!r->tally || !r->with || !r->touched) return memory();
  citations(r, issue);
  return 0;
}

static int index_lines(Rank *r) {
  size_t i;
  r->lines = 0;
  for (i = 0; i <= r->file.len; ++i) {
    size_t *next;
    if (i && r->file.data[i - 1] != '\n') continue;
    next = grown(r->line, &r->line_cap, r->lines + 1, sizeof *next);
    if (!next) return memory();
    r->line = next;
    r->line[r->lines++] = i;
  }
  return 0;
}

static uint32_t line_of(const Rank *r, size_t at) {
  size_t low = 0, high = r->lines;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (r->line[mid] <= at) low = mid + 1;
    else high = mid;
  }
  return (uint32_t)low;
}

/* Record one definition and its words. The name and the path count 3 times. */
static int define(Rank *r, const char *kind, const char *name, size_t start, size_t end) {
  size_t i, len = strlen(name);
  const char *path = r->path[r->file_path];
  Text body, label, place;
  Def *defs, *d;
  Hit *hits;
  char *names;
  if (start >= end || end > r->file.len) return 0;
  if (r->defs == DEF_CAP) return fail(BAD, "over 1048576 definitions");
  body.data = r->file.data + start;
  body.len = end - start;
  label.data = (const unsigned char *)name;
  label.len = len;
  place.data = (const unsigned char *)path;
  place.len = strlen(path);
  r->words = 0;
  r->touches = 0;
  r->weight = 1;
  words(r, body, tally);
  r->weight = 3;
  words(r, label, tally);
  words(r, place, tally);
  if (r->touches > HIT_CAP - r->hits) return fail(BAD, "over 33554432 word matches");
  defs = grown(r->def, &r->def_cap, r->defs + 1, sizeof *defs);
  if (defs) r->def = defs;
  hits = grown(r->hit, &r->hit_cap, r->hits + r->touches, sizeof *hits);
  if (hits) r->hit = hits;
  names = grown(r->name, &r->name_cap, r->name_len + len + 1, 1);
  if (names) r->name = names;
  if (!defs || !hits || !names) return memory();
  d = &r->def[r->defs++];
  d->name = r->name_len;
  d->hit = r->hits;
  d->hits = r->touches;
  d->start = start;
  d->end = end;
  d->words = r->words;
  d->kind = kind;
  d->why = "text";
  d->path = r->file_path;
  d->from = line_of(r, start);
  d->to = line_of(r, end - 1);
  d->score = 0;
  memcpy(r->name + r->name_len, name, len + 1);
  r->name_len += len + 1;
  r->total += r->words;
  for (i = 0; i < r->touches; ++i) {
    size_t k = r->touched[i];
    r->hit[r->hits].term = (uint32_t)k;
    r->hit[r->hits++].count = r->tally[k];
    r->tally[k] = 0;
    ++r->with[k];
  }
  return 0;
}

static int is(TSNode n, const char *type) {
  return !ts_node_is_null(n) && !strcmp(ts_node_type(n), type);
}

static TSNode field(TSNode n, const char *name) {
  return ts_node_child_by_field_name(n, name, (uint32_t)strlen(name));
}

/* Copy the text of N on one line, at most NAME_CAP bytes of whole letters. */
static size_t copy_name(Text t, TSNode n, char *out) {
  size_t at, end, len = 0;
  out[0] = 0;
  if (ts_node_is_null(n)) return 0;
  at = ts_node_start_byte(n);
  end = ts_node_end_byte(n);
  if (end > t.len) return 0;
  for (; at < end && len < NAME_CAP; ++at) {
    unsigned char c = t.data[at];
    if (c > ' ' && c != 127) out[len++] = (char)c;
    else if (len && out[len - 1] != ' ') out[len++] = ' ';
  }
  if (at < end && (t.data[at] & 0xc0) == 0x80) {
    while (len && ((unsigned char)out[len - 1] & 0xc0) == 0x80) --len;
    if (len) --len;
  }
  while (len && out[len - 1] == ' ') --len;
  out[len] = 0;
  return len;
}

/* The base of &crate::Grid<T> is Grid. Other types keep their whole text. */
static TSNode base_type(TSNode n) {
  unsigned i;
  for (i = 0; i < 8 && !ts_node_is_null(n); ++i) {
    TSNode next;
    if (is(n, "generic_type") || is(n, "reference_type") || is(n, "pointer_type"))
      next = field(n, "type");
    else if (is(n, "scoped_type_identifier")) next = field(n, "name");
    else return n;
    if (ts_node_is_null(next)) return n;
    n = next;
  }
  return n;
}

/* Attributes and outer doc comments belong to the item that follows. */
static int attached(Text t, TSNode n) {
  size_t at = ts_node_start_byte(n);
  if (is(n, "attribute_item")) return 1;
  if (is(n, "line_comment")) return starts(t, at, "///") && !starts(t, at, "////");
  return is(n, "block_comment") && starts(t, at, "/**") && !starts(t, at, "/***") &&
         !starts(t, at, "/**/");
}

static const char *listed(TSNode n) {
  static const char *const KIND[] = {
    "function_item", "struct_item", "enum_item", "trait_item", "impl_item", "mod_item",
    "const_item", "static_item", "type_item", "macro_definition"
  };
  size_t i;
  for (i = 0; i < sizeof KIND / sizeof *KIND; ++i)
    if (is(n, KIND[i])) return KIND[i];
  return NULL;
}

static int walk(Rank *, TSTreeCursor *, const char *, unsigned);

/* Walk the declaration list of the item under the cursor. */
static int enter(Rank *r, TSTreeCursor *cursor, const char *owner, unsigned depth) {
  int s = 0;
  if (!ts_tree_cursor_goto_first_child(cursor)) return 0;
  do {
    if (is(ts_tree_cursor_current_node(cursor), "declaration_list"))
      s = walk(r, cursor, owner, depth);
  } while (!s && ts_tree_cursor_goto_next_sibling(cursor));
  ts_tree_cursor_goto_parent(cursor);
  return s;
}

/* An impl of over IMPL_LINES lines has no row, but its functions have. */
static int item(Rank *r, TSTreeCursor *cursor, TSNode n, size_t start,
                const char *owner, unsigned depth) {
  char name[NAME_CAP + 1], full[FULL_CAP + 1];
  const char *kind = listed(n);
  size_t end = ts_node_end_byte(n);
  int impl = is(n, "impl_item"), body = !ts_node_is_null(field(n, "body"));
  int s = 0;
  if (is(n, "ERROR")) return walk(r, cursor, owner, depth);
  if (body && (is(n, "mod_item") || is(n, "foreign_mod_item")))
    return enter(r, cursor, NULL, depth);
  if (!kind || start >= end) return 0;
  if (!copy_name(r->file, impl ? base_type(field(n, "type")) : field(n, "name"), name)) return 0;
  snprintf(full, sizeof full, "%s%s%s", owner ? owner : "", owner ? "::" : "", name);
  if (!impl || line_of(r, end - 1) - line_of(r, start) < IMPL_LINES)
    s = define(r, kind, full, start, end);
  if (!s && body && (impl || is(n, "trait_item"))) s = enter(r, cursor, name, depth);
  return s;
}

/* Visit the children of the node under the cursor. Go DEPTH lists deep. */
static int walk(Rank *r, TSTreeCursor *cursor, const char *owner, unsigned depth) {
  size_t lead = SIZE_MAX;
  int s = 0;
  if (!depth || !ts_tree_cursor_goto_first_child(cursor)) return 0;
  do {
    TSNode n = ts_tree_cursor_current_node(cursor);
    size_t start = ts_node_start_byte(n);
    if (!ts_node_is_named(n)) continue;
    if (attached(r->file, n)) {
      if (lead == SIZE_MAX) lead = start;
      continue;
    }
    if (is(n, "line_comment") || is(n, "block_comment")) continue;
    s = item(r, cursor, n, lead == SIZE_MAX ? start : lead, owner, depth - 1);
    lead = SIZE_MAX;
  } while (!s && ts_tree_cursor_goto_next_sibling(cursor));
  ts_tree_cursor_goto_parent(cursor);
  return s;
}

static bool stop(TSParseState *state) {
  unsigned *ticks = state->payload;
  if (!*ticks) return true;
  --*ticks;
  return false;
}

static const char *read_source(void *data, uint32_t pos, TSPoint point, uint32_t *len) {
  const Text *t = data;
  (void)point;
  *len = 0;
  if (pos >= t->len) return "";
  *len = (uint32_t)(t->len - pos);
  return (const char *)t->data + pos;
}

/* A file that the parser cannot finish in TICKS steps is skipped. */
static int parse(Rank *r, TSParser *parser, Got *got) {
  unsigned ticks = TICKS;
  TSParseOptions options = {&ticks, stop};
  TSTreeCursor cursor;
  TSInput input;
  TSTree *tree;
  int s = index_lines(r);
  if (s) return s;
  input.payload = &r->file;
  input.read = read_source;
  input.encoding = TSInputEncodingUTF8;
  input.decode = NULL;
  ts_parser_reset(parser);
  tree = ts_parser_parse_with_options(parser, NULL, input, options);
  if (!tree && ticks) return fail(TOOL, "the Rust parser failed");
  if (!tree) {
    *got = SLOW;
    return 0;
  }
  cursor = ts_tree_cursor_new(ts_tree_root_node(tree));
  s = walk(r, &cursor, NULL, DEPTH);
  ts_tree_cursor_delete(&cursor);
  ts_tree_delete(tree);
  return s;
}

/* Open one part of the path at a time and follow no symlink. */
static int open_inside(int root, const char *path) {
  char part[PATH_CAP + 1];
  int at = root;
  for (;;) {
    const char *slash = strchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : strlen(path);
    int flags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | (slash ? O_DIRECTORY : 0);
    int next, saved;
    memcpy(part, path, len);
    part[len] = 0;
    next = openat(at, part, flags);
    saved = errno;
    if (at != root) close(at);
    errno = saved;
    if (next < 0 || !slash) return next;
    at = next;
    path = slash + 1;
  }
}

static Got fetch(int root, const char *path, Buffer *out) {
  struct stat info;
  Text text;
  uint32_t code;
  size_t at = 0, width = 1;
  Got got;
  int fd = open_inside(root, path);
  if (fd < 0 && errno == ELOOP) return LINK;
  if (fd < 0) return errno == ENOENT || errno == ENOTDIR ? MISSING : FAILED;
  if (fstat(fd, &info)) got = FAILED;
  else if (!S_ISREG(info.st_mode)) got = STRANGE;
  else got = info.st_size > FILE_CAP ? LARGE : slurp(fd, FILE_CAP, out);
  close(fd);
  if (got != GOT) return got;
  text.data = out->data;
  text.len = out->len;
  if (text.len && memchr(text.data, 0, text.len)) return STRANGE;
  while (width && at < text.len) at += width = decode(text, at, &code);
  return width ? GOT : STRANGE;
}

static void report(const Rank *r, const size_t *seen) {
  size_t all = seen[LARGE] + seen[LINK] + seen[MISSING] + seen[STRANGE] + seen[SLOW] + r->quoted;
  if (all)
    fprintf(stderr, "fix-locate: skipped %lu: %lu large, %lu symlink, %lu missing, "
            "%lu not UTF-8 text, %lu slow, %lu quoted\n",
            (unsigned long)all, (unsigned long)seen[LARGE], (unsigned long)seen[LINK],
            (unsigned long)seen[MISSING], (unsigned long)seen[STRANGE],
            (unsigned long)seen[SLOW], (unsigned long)r->quoted);
}

static int files(Rank *r, int root) {
  size_t i, total = 0, seen[GOTS] = {0};
  Buffer source = {NULL, 0, 0};
  TSParser *parser = ts_parser_new();
  int s = 0;
  if (!parser || !ts_parser_set_language(parser, tree_sitter_rust()))
    s = fail(TOOL, "cannot start the Rust parser");
  for (i = 0; !s && i < r->paths; ++i) {
    size_t len = strlen(r->path[i]);
    Got got;
    if (len < 4 || strcmp(r->path[i] + len - 3, ".rs") || secret_path(r->path[i], len)) continue;
    got = fetch(root, r->path[i], &source);
    if (got == FAILED) s = fail(TOOL, "cannot read a file of the tree");
    if (got == GOT) {
      total += source.len;
      r->file.data = source.data;
      r->file.len = source.len;
      r->file_path = (uint32_t)i;
      s = total > TOTAL_CAP ? fail(BAD, "the Rust files are over 64 MiB")
                            : parse(r, parser, &got);
    }
    ++seen[got];
  }
  if (!s) report(r, seen);
  if (parser) ts_parser_delete(parser);
  free(source.data);
  return s;
}

/* Give the boost for a cited file, or the larger one for a cited line. */
static double cited(const Rank *r, const Def *d) {
  size_t i;
  for (i = 0; i < r->cites && r->cite[i].path != d->path; ++i) continue;
  if (i == r->cites) return 0.0;
  for (i = 0; i < r->ranges; ++i)
    if (r->range[i].path == d->path && r->range[i].from <= d->to && r->range[i].to >= d->from)
      return BOOST_LINE;
  return BOOST_FILE;
}

/* BM25 with each word of the issue once. A definition with score 0 goes. */
static void score(Rank *r) {
  double all = (double)r->defs, mean = r->total ? (double)r->total / all : 1.0;
  size_t i, j, keep = 0;
  for (i = 0; i < r->defs; ++i) {
    Def d = r->def[i];
    double norm = K1 * (1.0 - B + B * (double)d.words / mean), value = 0.0, boost;
    for (j = 0; j < d.hits; ++j) {
      Hit h = r->hit[d.hit + j];
      double count = (double)h.count, with = (double)r->with[h.term];
      value += log(1.0 + (all - with + 0.5) / (with + 0.5)) * count * (K1 + 1.0) / (count + norm);
    }
    boost = cited(r, &d);
    if (find(r->named.item, r->named.items, r->name + d.name)) {
      value += BOOST_NAMED;
      d.why = "named";
    }
    if (boost > 0.0) {
      value += boost;
      d.why = "cited";
    }
    d.score = (int64_t)(value * 1000.0 + 0.5);
    if (d.score > 0) r->def[keep++] = d;
  }
  r->defs = keep;
}

static int by_rank(const void *a, const void *b) {
  const Def *x = a, *y = b;
  if (x->score != y->score) return x->score > y->score ? -1 : 1;
  if (x->path != y->path) return x->path < y->path ? -1 : 1;
  if (x->start != y->start) return x->start < y->start ? -1 : 1;
  return (x->end > y->end) - (x->end < y->end);
}

static int print(const Rank *r) {
  size_t i, rows = r->defs < DEF_ROWS ? r->defs : DEF_ROWS;
  for (i = 0; i < r->cites; ++i)
    printf("cite\t%s\t%lu\n", r->path[r->cite[i].path], (unsigned long)r->cite[i].line);
  for (i = 0; i < rows; ++i) {
    const Def *d = &r->def[i];
    printf("def\t%lu\t%s\t%s\t%s\t%lu\t%lu\t%lu\t%lu\t%lld\t%s\n", (unsigned long)i + 1,
           r->path[d->path], d->kind, r->name + d->name, (unsigned long)d->from,
           (unsigned long)d->to, (unsigned long)d->start, (unsigned long)d->end,
           (long long)d->score, d->why);
  }
  return fflush(stdout) || ferror(stdout) ? fail(TOOL, "cannot write the output") : 0;
}

static void release(Rank *r) {
  free((void *)r->path);
  free((void *)r->tail);
  free(r->term.text);
  free((void *)r->term.item);
  free(r->named.text);
  free((void *)r->named.item);
  free(r->tally);
  free(r->with);
  free(r->touched);
  free(r->def);
  free(r->hit);
  free(r->name);
  free(r->line);
}

int main(int argc, char **argv) {
  static Rank r;
  Buffer paths = {NULL, 0, 0}, issue = {NULL, 0, 0};
  Text text;
  int root, s;
  if (argc != 4) return fail(BAD, "usage: fix-locate TREE PATHS ISSUE");
  qsort((void *)STOP, sizeof STOP / sizeof *STOP, sizeof *STOP, by_text);
  root = open(argv[1], O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (root < 0) return fail(BAD, "cannot open TREE");
  s = load(argv[2], PATHS_CAP, &paths, "cannot open PATHS", "PATHS is over 32 MiB");
  if (!s) s = load(argv[3], ISSUE_CAP, &issue, "cannot open ISSUE", "ISSUE is over 1 MiB");
  if (!s) s = index_paths(&r, &paths);
  text.data = issue.data;
  text.len = issue.len;
  if (!s) s = query(&r, text);
  if (!s) s = files(&r, root);
  if (!s) {
    score(&r);
    if (r.defs) qsort(r.def, r.defs, sizeof *r.def, by_rank);
    s = print(&r);
  }
  close(root);
  release(&r);
  free(paths.data);
  free(issue.data);
  return s;
}
