#include "m5/forecast.h"

M5Status offer_shape(Patterns *p, unsigned d, const char *key) {
  unsigned i;
  size_t len;
  if (d >= DONORS || !key || !*key || p->count > HYPOTHESES) return M5_BAD;
  len = strlen(key);
  if (len >= NAME_LIMIT) return M5_LIMIT;
  for (i = 0; i < p->count && strcmp(key, p->items[i].name); ++i) {}
  if (i == HYPOTHESES) return M5_LIMIT;
  if (i == p->count) {
    memset(p->items[i].donor, 0, DONORS);
    memcpy(p->items[i].name, key, len + 1);
    ++p->count;
  }
  p->items[i].donor[d] = 1;
  return M5_OK;
}

M5Status top_shapes(const Patterns *p, const unsigned char *allow, Ranked *best) {
  unsigned i;
  const Ranked none = {"-", 0};
  if (p->count > HYPOTHESES) return M5_BAD;
  for (i = 0; i < TOP; ++i) best[i] = none;
  for (i = 0; i < p->count; ++i) {
    unsigned j;
    Ranked item = {p->items[i].name, 0};
    for (j = 0; j < DONORS; ++j)
      if (allow[j] && p->items[i].donor[j]) ++item.support;
    for (j = 0; j < TOP && item.support; ++j) {
      if (item.support > best[j].support ||
          (item.support == best[j].support && strcmp(item.name, best[j].name) < 0)) {
        Ranked displaced = best[j];
        best[j] = item;
        item = displaced;
      }
    }
  }
  return M5_OK;
}
