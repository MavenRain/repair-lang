/* Replay Git observations from a closed packet. The recorder determines
   membership in the parent chain. Hash both blobs again here. */
#include "m3/internal.h"
#include <stdio.h>
#include <string.h>

static int source(M1Bytes bytes, const StoreHash *expected) {
  StoreHash actual;
  return m1_hash(bytes, &actual) && !strcmp(actual.tag, expected->tag);
}

M3Status m3_file(M3Grammar *g, size_t i, M1Bytes a, M1Bytes b, M1Bytes diff) {
  M3Tree old, changed;
  M3Hunks hunks;
  M3Status s;
  const M3File *file;
  if (!g || i >= M3_FILES || i >= g->history.count || !diff.data) return M3_INVALID;
  if (a.len > M3_BLOB || b.len > M3_BLOB || diff.len > M3_PACKET) return M3_BUDGET;
  file = &g->history.file[i];
  if (!source(a, &file->before) || !source(b, &file->after)) return M3_STALE;
  s = m3_parse(a, &old);
  if (s != M3_OK) return s;
  s = m3_parse(b, &changed);
  if (s == M3_OK) {
    s = m3_shapes(g, i, &old, &changed, diff, &hunks);
    if (s == M3_OK) s = m3_align(g, i, &old, &changed, &hunks);
    ts_tree_delete(changed.tree);
  }
  ts_tree_delete(old.tree);
  return s;
}

static int observed(M1Bytes *input, const char *expected) {
  M1Bytes frame, text = {(const unsigned char *)expected, strlen(expected)};
  return m3_frame(input, &frame) && m3_equal(frame, text);
}

M3Status m3_mine(M1Bytes packet, M3Grammar *g) {
  M1Bytes manifest;
  M3Status s;
  char header[128];
  size_t i;
  int n;
  if (!g || !packet.data) return M3_INVALID;
  if (packet.len > M3_PACKET) return M3_BUDGET;
  memset(g, 0, sizeof *g);
  if (!m1_hash(packet, &g->packet) || !m3_frame(&packet, &manifest)) return M3_INVALID;
  s = m3_manifest(manifest, &g->history);
  if (s != M3_OK) return s;
  n = snprintf(header, sizeof header, "%s %u\n", g->history.tip.hex,
               (unsigned)g->history.time);
  if (n < 0 || (size_t)n >= sizeof header || !observed(&packet, header))
    return M3_INVALID;
  for (i = 0; i < g->history.count; ++i) {
    const M3File *file = &g->history.file[i];
    M1Bytes a, b, patch;
    n = snprintf(header, sizeof header, "%s %s %u\n", file->commit.hex, file->parent.hex,
                 (unsigned)file->time);
    if (n < 0 || (size_t)n >= sizeof header || !observed(&packet, header) ||
        !observed(&packet, "100644 blob\n") || !observed(&packet, "100644 blob\n") ||
        !m3_frame(&packet, &a) || !m3_frame(&packet, &b) || !m3_frame(&packet, &patch))
      return M3_INVALID;
    s = m3_file(g, i, a, b, patch);
    if (s != M3_OK) return s;
  }
  if (packet.len) return M3_INVALID;
  return m3_group(g);
}
