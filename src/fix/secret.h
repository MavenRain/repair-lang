/* The driver leaves files with these names out of each checkout, and a sandbox
   can refuse each look at them. This is the rule isSecret of fix/run.lang, but
   letter case has no effect here. */
#ifndef FIX_SECRET_H
#define FIX_SECRET_H

#include <stddef.h>

static int secret_letters(const char *part, const char *name, size_t size) {
  size_t i = 0;
  while (i < size &&
         (part[i] >= 'A' && part[i] <= 'Z' ? part[i] - 'A' + 'a' : part[i]) == name[i]) ++i;
  return i == size;
}

static int secret_part(const char *part, size_t size) {
  return (size == 4 && secret_letters(part, ".env", 4)) ||
         (size == 6 && secret_letters(part, "id_rsa", 6)) ||
         (size == 10 && secret_letters(part, "id_ed25519", 10)) ||
         (size >= 5 && secret_letters(part, ".env.", 5)) ||
         (size >= 4 && secret_letters(part + (size - 4), ".pem", 4));
}

/* Each part of the path counts, so a file below a folder with such a name is
   also one of these files. */
static int secret_path(const char *path, size_t size) {
  size_t from = 0, at;
  for (at = 0; at <= size; ++at) {
    if (at < size && path[at] != '/') continue;
    if (secret_part(path + from, at - from)) return 1;
    from = at + 1;
  }
  return 0;
}

#endif
