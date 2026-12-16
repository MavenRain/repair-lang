/* Repository-wide gate refusing UTF-8 en dashes (U+2013) and em dashes
   (U+2014) in non-binary repository files, excluding .git and build. */
#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define DASH_MAX_HITS 16u

typedef struct {
  size_t line;
  unsigned char prev2;
  unsigned char prev1;
  int binary;
  size_t hit_count;
  size_t hit_lines[DASH_MAX_HITS];
  unsigned hit_codes[DASH_MAX_HITS];
} DashScan;

static void dash_init(DashScan *s) {
  memset(s, 0, sizeof *s);
  s->line = 1u;
}

static void dash_feed(DashScan *s, const unsigned char *buf, size_t n) {
  size_t i;
  if (s->binary)
    return;
  for (i = 0; i < n; i++) {
    if (buf[i] == 0u) {
      s->binary = 1;
      s->hit_count = 0;
      return;
    }
    if (buf[i] == '\n')
      s->line++;
    if (s->prev2 == 0xe2u && s->prev1 == 0x80u && (buf[i] == 0x93u || buf[i] == 0x94u)) {
      if (s->hit_count < DASH_MAX_HITS) {
        s->hit_lines[s->hit_count] = s->line;
        s->hit_codes[s->hit_count] = buf[i] == 0x93u ? 0x2013u : 0x2014u;
      }
      s->hit_count++;
    }
    s->prev2 = s->prev1;
    s->prev1 = buf[i];
  }
}

static int dash_finish(const DashScan *s, const char *path) {
  size_t i, shown;
  if (s->binary || s->hit_count == 0)
    return 0;
  if (path != NULL) {
    shown = s->hit_count < DASH_MAX_HITS ? s->hit_count : DASH_MAX_HITS;
    for (i = 0; i < shown; i++)
      fprintf(stderr, "FAIL dash U+%04X at %s:%zu\n", s->hit_codes[i], path, s->hit_lines[i]);
    if (s->hit_count > DASH_MAX_HITS)
      fprintf(stderr, "FAIL dash: %zu additional violation(s) in %s\n", s->hit_count - DASH_MAX_HITS, path);
  }
  return 1;
}

static int scan_file(const char *path) {
  FILE *f = fopen(path, "rb");
  unsigned char buf[65536];
  DashScan s;
  size_t n;
  if (f == NULL) {
    fprintf(stderr, "FAIL dashtool: cannot open %s\n", path);
    return 1;
  }
  dash_init(&s);
  while (!s.binary && (n = fread(buf, 1, sizeof buf, f)) > 0)
    dash_feed(&s, buf, n);
  if (ferror(f)) {
    fprintf(stderr, "FAIL dashtool: read error on %s\n", path);
    fclose(f);
    return 1;
  }
  if (fclose(f) != 0)
    return 1;
  return dash_finish(&s, path);
}

static int walk(const char *dir, size_t *files) {
  DIR *d = opendir(dir);
  struct dirent *ent;
  int bad = 0;
  if (d == NULL) {
    fprintf(stderr, "FAIL dashtool: cannot open directory %s\n", dir);
    return 1;
  }
  while ((ent = readdir(d)) != NULL) {
    char path[2048];
    struct stat st;
    int len;
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
      continue;
    if (strcmp(dir, ".") == 0 && (strcmp(ent->d_name, ".git") == 0 || strcmp(ent->d_name, "build") == 0))
      continue;
    len = strcmp(dir, ".") == 0
      ? snprintf(path, sizeof path, "%s", ent->d_name)
      : snprintf(path, sizeof path, "%s/%s", dir, ent->d_name);
    if (len < 0 || (size_t)len >= sizeof path) {
      fprintf(stderr, "FAIL dashtool: path too long under %s\n", dir);
      closedir(d);
      return 1;
    }
    if (lstat(path, &st) != 0) {
      fprintf(stderr, "FAIL dashtool: cannot stat %s\n", path);
      closedir(d);
      return 1;
    }
    if (S_ISDIR(st.st_mode)) {
      bad |= walk(path, files);
    } else if (S_ISREG(st.st_mode)) {
      (*files)++;
      bad |= scan_file(path);
    }
  }
  return closedir(d) != 0 ? 1 : bad;
}

static int test_stream(const unsigned char *buf, size_t n, size_t chunk) {
  DashScan s;
  size_t off = 0;
  dash_init(&s);
  while (off < n) {
    size_t step = n - off < chunk ? n - off : chunk;
    dash_feed(&s, buf + off, step);
    off += step;
  }
  return dash_finish(&s, NULL);
}

static int self_test(void) {
  static const unsigned char en_dash[] = {'a', 0xe2u, 0x80u, 0x93u, 'b'};
  static const unsigned char em_dash[] = {'a', 0xe2u, 0x80u, 0x94u, 'b'};
  static const unsigned char clean[] = {'a', '-', 'b', '\n'};
  static const unsigned char bin_after_dash[] = {0xe2u, 0x80u, 0x94u, 0x00u};
  return test_stream(en_dash, sizeof en_dash, sizeof en_dash) == 1 &&
         test_stream(em_dash, sizeof em_dash, sizeof em_dash) == 1 &&
         test_stream(em_dash, sizeof em_dash, 1u) == 1 &&
         test_stream(en_dash, sizeof en_dash, 2u) == 1 &&
         test_stream(clean, sizeof clean, sizeof clean) == 0 &&
         test_stream(bin_after_dash, sizeof bin_after_dash, sizeof bin_after_dash) == 0 &&
         test_stream(bin_after_dash, sizeof bin_after_dash, 1u) == 0;
}

int main(void) {
  size_t files = 0;
  if (!self_test()) {
    fprintf(stderr, "FAIL dashtool: self-test failed\n");
    return 1;
  }
  if (walk(".", &files) != 0 || files == 0)
    return 1;
  printf("dash gate: scanned %zu files, 0 violations\n", files);
  return 0;
}
