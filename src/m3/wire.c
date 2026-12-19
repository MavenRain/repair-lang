/* Mining accepts only the training packet. To load a grammar, replay
   that packet first and compare canonical terms before reading a site. */
#include "m3/internal.h"
#include <string.h>

static M3Status requests(M1Bytes in, M3Buffer *out) {
  M3History history;
  size_t i;
  M3Status s = m3_manifest(in, &history);
  if (s != M3_OK) return s;
  if (!m3_write(out, "%s\n", history.tip.hex)) return M3_BUDGET;
  for (i = 0; i < history.count; ++i) {
    const M3File *file = &history.file[i];
    if (!m3_write(out, "%s %s %s\n", file->parent.hex, file->commit.hex, file->path.text))
      return M3_BUDGET;
  }
  return M3_OK;
}

static int argument(M1Bytes *in, char *dst, size_t cap) {
  M1Bytes text;
  if (!m3_frame(in, &text) || !text.len || text.len >= cap || memchr(text.data, 0, text.len))
    return 0;
  memcpy(dst, text.data, text.len);
  dst[text.len] = 0;
  return 1;
}

static M1Bytes content(const M3Buffer *buf) {
  M1Bytes data = {buf->data, buf->len};
  return data;
}

static int exact(M1Bytes *in, const M3Buffer *buf) {
  M1Bytes field;
  return m3_frame(in, &field) && m3_equal(field, content(buf));
}

static M3Status load(const char *command, M1Bytes in, const M3Grammar *g, M3Buffer *out) {
  M1Bytes rules, hash, profile, src;
  char file[M3_PATH], name[M1_IDENT_CAP];
  StoreHash revision, config;
  M3Edit edit;
  M3Status s = m3_render(M3_TERMS, g, NULL, out);
  if (s != M3_OK) return s;
  if (!m3_frame(&in, &rules) || !m3_equal(rules, content(out))) return M3_STALE;
  if (!argument(&in, file, sizeof file) || !argument(&in, name, sizeof name) ||
      !m3_frame(&in, &hash) || !m3_hash_text(hash, &revision) ||
      !m3_frame(&in, &profile) || !m3_hash_text(profile, &config) ||
      !m3_frame(&in, &src)) return M3_INVALID;
  s = m3_propose(g, src, file, name, &revision, &edit);
  if (s != M3_OK) return s;
  edit.profile = config;
  s = m3_render(M3_PLAN, g, &edit, out);
  if (s != M3_OK) return s;
  if (!strcmp(command, "plan")) return in.len ? M3_INVALID : M3_OK;
  if (!exact(&in, out)) return M3_STALE;
  s = m3_render(M3_SELECTED, g, &edit, out);
  if (s != M3_OK) return s;
  if (!strcmp(command, "selected")) return in.len ? M3_INVALID : M3_OK;
  if (!exact(&in, out) || in.len) return M3_STALE;
  s = m3_check(rules, content(out));
  if (s != M3_OK) return s;
  out->len = 0;
  if (!strcmp(command, "operation")) {
    if (!edit.operation[0]) return M3_UNSUPPORTED;
    return m3_write(out, "{\"profile\":\"%s\",\"edit\":%s}", config.tag, edit.operation)
           ? M3_OK : M3_BUDGET;
  }
  if (edit.len > out->cap) return M3_BUDGET;
  memcpy(out->data, edit.output, edit.len);
  out->len = edit.len;
  return M3_OK;
}

/* Refuse an unknown command before mining, so that it never gets a
   mining status and never pays the mining cost. */
static M3Status dispatch(const char *command, M1Bytes in, M3Buffer *out) {
  M3Grammar g;
  M1Bytes history = in, none = {NULL, 0};
  M3Status s;
  int transfer;
  if (!strcmp(command, "requests")) return requests(in, out);
  transfer = !strcmp(command, "plan") || !strcmp(command, "selected") ||
             !strcmp(command, "apply") || !strcmp(command, "operation");
  if (!transfer && strcmp(command, "mine") && strcmp(command, "shapes") &&
      strcmp(command, "grammar")) return M3_INVALID;
  if (transfer && !m3_frame(&in, &history)) return M3_INVALID;
  s = m3_mine(history, &g);
  if (s != M3_OK) return s;
  if (transfer) return load(command, in, &g, out);
  if (!strcmp(command, "mine")) return m3_render(M3_LEDGER, &g, NULL, out);
  if (!strcmp(command, "shapes")) return m3_render(M3_BASELINE, &g, NULL, out);
  s = m3_render(M3_TERMS, &g, NULL, out);
  return s == M3_OK ? m3_check(content(out), none) : s;
}

M3Status m3_dispatch(const char *command, M1Bytes in, M3Buffer *out) {
  M3Status s;
  if (!command || !in.data || !out || !out->data) return M3_TOOL;
  out->len = 0;
  s = dispatch(command, in, out);
  if (s != M3_OK) out->len = 0;
  return s;
}
