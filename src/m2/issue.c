/* Only prose enters retrieval. Neither offsets nor quoted code are a
   ranking channel. Preserve an exact inline filename as a path citation. */
#include "m2/locate.h"
#include <string.h>

static int path_char(unsigned c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_' || c == '/' || c == '.' || c == '-';
}

static int cited(const char *text, const char *path) {
  size_t n = strlen(path);
  const char *p = text;
  while ((p = strstr(p, path)) != NULL) {
    const char *end = p + n;
    if ((p == text || !path_char((unsigned char)p[-1])) &&
        (!path_char((unsigned char)*end) ||
         (*end == '.' && !path_char((unsigned char)end[1])))) return 1;
    ++p;
  }
  return 0;
}

static int exact_file(const M2Index *ix, const char *s, size_t n) {
  unsigned i;
  for (i = 0; i < ix->files; ++i)
    if (strlen(ix->file[i].path) == n && !memcmp(s, ix->file[i].path, n)) return 1;
  return 0;
}

/* The text is already lower case. */
static int word(int c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

/* Only the issue has a channel. Stop before a marked answer, supplied site
   or diff. Leave the original bytes in the private replay record. */
static int solution(const char *s) {
  static const char *const marks[] = {
    "solution", "suggested fix", "proposed fix", "previous winner",
    "replace ", "change to ", "diff --git", "+++", "---", "@@",
    "=>", "->", "<=", ">=", "==", "!=", " < ", " > ",
    ".rs#l", "supplied site", "answer patch", "correct answer"
  };
  static const char *const keys[] = {
    "fix", "patch", "answer", "winner", "site", "labels", "label", "function",
    "edit", "proposal", "target", "anchor", "gold", "expected patch"
  };
  char lower[M2_ISSUE + 1];
  size_t i;
  for (i = 0; s[i]; ++i)
    lower[i] = (char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + ('a' - 'A') : s[i]);
  lower[i] = 0;
  for (i = 0; lower[i]; ++i) {
    if (!strncmp(lower + i, ".rs:", 4) && lower[i + 4] >= '0' && lower[i + 4] <= '9')
      return 1;
  }
  for (i = 0; i < sizeof marks / sizeof marks[0]; ++i)
    if (strstr(lower, marks[i])) return 1;
  for (i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
    const char *p = lower;
    while ((p = strstr(p, keys[i])) != NULL) {
      /* A key counts only at the start of a word. */
      int start = p == lower || !word((unsigned char)p[-1]);
      p += strlen(keys[i]);
      while (*p == ' ') ++p;
      if (start && (*p == ':' || *p == '=')) return 1;
    }
  }
  return 0;
}

typedef struct { char mark; size_t width; } Quote;

/* In an inline code span, only an equal run of backticks can close it.
   Single backticks around just a known relative path are a citation. */
static void prose(M2Index *ix, char *s, Quote *q) {
  size_t i = 0;
  while (s[i]) {
    char c = s[i];
    size_t count = 1;
    if (c == 96) while (s[i + count] == c) ++count;
    if (q->mark) {
      if (c == '\\' && q->mark != 96 && s[i + 1]) ++count;
      else if (c == q->mark && count == q->width) q->mark = 0;
      memset(s + i, ' ', count);
    } else if (c == '"' || c == 96 ||
               (c == '\'' && (!i || !path_char((unsigned char)s[i - 1])))) {
      const char *end = c == 96 && count == 1 ? strchr(s + i + 1, c) : NULL;
      if (end && end[1] != c && exact_file(ix, s + i + 1, (size_t)(end - (s + i + 1)))) {
        s[i] = ' ';
        i = (size_t)(end - s);
        s[i] = ' ';
      } else {
        q->mark = c;
        q->width = count;
        memset(s + i, ' ', count);
      }
    } else if (c == '\t') s[i] = ' ';
    i += count;
  }
}

/* A solution heading or diff ends the usable description. Unclosed fences
   hide the remainder. Query normalization happens before every score. */
M2Status m2_issue(M2Index *ix, M1Bytes raw) {
  size_t i = 0, used = 0, fence_len = 0;
  char fence = 0;
  Quote quote = {0};
  unsigned f;
  if (!ix || ix->phase == M2_NEW) return M2_INVALID;
  ix->phase = M2_PARSED;
  if (!m2_revision(ix)) return M2_STALE;
  if (raw.len > M2_ISSUE) return M2_LIMIT;
  if (!raw.data || !raw.len) return M2_EMPTY;
  while (i < raw.len) {
    char line[M2_ISSUE + 1];
    size_t n = 0, skip = 0, run = 0;
    char *s;
    while (i < raw.len && raw.data[i] != '\n' && raw.data[i] != '\r') {
      unsigned c = raw.data[i++];
      if (c > 126 || (c < 32 && c != '\r' && c != '\t')) return M2_INVALID;
      line[n++] = (char)c;
    }
    if (i < raw.len) ++i;
    line[n] = 0;
    while (skip < n && line[skip] == ' ') ++skip;
    s = line + skip;
    if (!quote.mark && (*s == 96 || *s == '~')) {
      while (s[run] == *s) ++run;
      if (run >= 3) {
        if (!fence) {
          fence = *s;
          fence_len = run;
        } else if (fence == *s && run >= fence_len &&
                   strspn(s + run, " \r\t") == strlen(s + run)) fence = 0;
        continue;
      }
    }
    if (fence || !*s || skip >= 4 || *s == '\t' || *s == '>' ||
        *s == '+' || (*s == '-' && s[1] != '-')) continue;
    prose(ix, s, &quote);
    if (solution(s)) break;
    while (*s) {
      if (*s == ' ') {
        ++s;
        continue;
      }
      if (used) ix->query[used++] = ' ';
      while (*s && *s != ' ') ix->query[used++] = *s++;
    }
  }
  ix->query[used] = 0;
  if (!used) return M2_EMPTY;
  ix->phase = M2_CLEANED;
  for (f = 0; f < ix->files; ++f)
    ix->file[f].origin = cited(ix->query, ix->file[f].path) ? M2_CITED : M2_DISCOVERED;
  return M2_OK;
}

static M2Status escaped(M2Buffer *out, const unsigned char *s, size_t n) {
  size_t i;
  for (i = 0; i < n; ++i) {
    unsigned c = s[i];
    switch (c) {
      case '\r': c = 'r'; break;
      case '\n': c = 'n'; break;
      case '\t': c = 't'; break;
      case '"': case '\\': break;
      default:
        if (out->len + 1 >= out->cap) return M2_LIMIT;
        out->data[out->len++] = (char)c;
        continue;
    }
    if (out->len + 2 >= out->cap) return M2_LIMIT;
    out->data[out->len++] = '\\';
    out->data[out->len++] = (char)c;
  }
  out->data[out->len] = 0;
  return M2_OK;
}

M2Status m2_documents(M2Index *ix, M2Buffer *out) {
  unsigned i;
  M1Bytes json;
  M2Status s;
  if (!ix || ix->phase < M2_CLEANED) return M2_INVALID;
  ix->phase = M2_CLEANED;
  if (!m2_revision(ix)) return M2_STALE;
  if (!out || out->len) return M2_INVALID;
  s = m2_append(out, "[\"Represent this query for searching relevant code: ");
  if (s != M2_OK) return s;
  s = escaped(out, (const unsigned char *)ix->query, strlen(ix->query));
  if (s != M2_OK) return s;
  for (i = 0; i < ix->chunks; ++i) {
    const M2Chunk *chunk = &ix->chunk[i];
    const M2File *file = &ix->file[ix->def[chunk->owner].file];
    M1Span r = chunk->range;
    s = m2_append(out, "\",\"%s\\n", file->path);
    if (s != M2_OK) return s;
    s = escaped(out, file->src.data + r.start, r.end - r.start);
    if (s != M2_OK) return s;
  }
  s = m2_append(out, "\"]\n");
  if (s != M2_OK) return s;
  json.data = (const unsigned char *)out->data;
  json.len = out->len;
  if (!m2_digest(json, &ix->documents)) return M2_TOOL;
  ix->phase = M2_PREPARED;
  return M2_OK;
}
