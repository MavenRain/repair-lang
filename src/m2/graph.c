/* The trusted Errand driver validates the complete schema-one graph. This
   reader joins its projection to the exact source and declaration set. */
#include "m2/locate.h"
#include <string.h>

static int take_hash(M1Bytes *in, StoreHash *out) {
  M1Bytes field;
  if (!m2_frame(in, &field) || field.len != HASH_CHARS) return 0;
  memcpy(out->tag, field.data, HASH_CHARS);
  out->tag[HASH_CHARS] = 0;
  return valid_hash(out->tag);
}

static int take(M1Bytes *in, unsigned sep, M1Bytes *out) {
  const unsigned char *end;
  if (!in->len) return 0;
  end = memchr(in->data, (int)sep, in->len);
  if (!end) return 0;
  out->data = in->data;
  out->len = (size_t)(end - in->data);
  in->data = end + 1;
  in->len -= out->len + 1;
  return 1;
}

static int resolve(const M2Index *ix, unsigned file, M1Bytes key, unsigned *id) {
  unsigned i;
  /* M1 extracts each root separately under the same private crate name. */
  if (key.len <= 9 || memcmp(key.data, "counter::", 9)) return 0;
  for (i = 0; i < ix->defs; ++i) {
    const M2Definition *d = &ix->def[i];
    if (d->file == file && strlen(d->symbol) == key.len - 9 &&
        !memcmp(d->symbol, key.data + 9, key.len - 9)) {
      *id = i;
      return 1;
    }
  }
  return 0;
}

static M2Status rows(M2Index *ix, unsigned file, M1Bytes data) {
  unsigned char seen[M2_DEFS] = {0};
  unsigned i, first = ix->edges;
  while (data.len) {
    M1Bytes line, tag, left;
    M2Edge e;
    if (!take(&data, '\n', &line) || !take(&line, '\t', &tag) || tag.len != 1)
      return M2_GRAPH;
    if (tag.data[0] == 'D') {
      if (!resolve(ix, file, line, &i) || seen[i]) return M2_GRAPH;
      seen[i] = 1;
      continue;
    }
    if (tag.data[0] == 'U') {
      if (!resolve(ix, file, line, &e.from)) return M2_GRAPH;
      e.kind = M2_UNKNOWN;
      e.to = M2_DEFS;
    } else {
      if (tag.data[0] != 'C' && tag.data[0] != 'R') return M2_GRAPH;
      if (!take(&line, '\t', &left) || !resolve(ix, file, left, &e.from) ||
          !resolve(ix, file, line, &e.to)) return M2_GRAPH;
      e.kind = tag.data[0] == 'C' ? M2_CALL : M2_REFERENCE;
    }
    if (ix->edges == M2_EDGES) return M2_LIMIT;
    for (i = first; i < ix->edges; ++i) {
      const M2Edge *a = &ix->edge[i];
      if (e.kind != M2_UNKNOWN && a->from == e.from && a->to == e.to &&
          a->kind == e.kind) return M2_GRAPH;
    }
    ix->edge[ix->edges++] = e;
  }
  for (i = 0; i < ix->defs; ++i)
    if (ix->def[i].file == file && !seen[i]) return M2_GRAPH;
  return M2_OK;
}

M2Status m2_graphs(M2Index *ix, M1Bytes packet) {
  unsigned i;
  if (!ix || ix->phase == M2_NEW) return M2_INVALID;
  if (ix->phase == M2_RANKED) ix->phase = M2_PREPARED;
  ix->dependencies = M2_DETACHED;
  if (!m2_revision(ix)) return M2_STALE;
  ix->edges = 0;
  for (i = 0; i < ix->files; ++i) {
    M2File *f = &ix->file[i];
    M1Bytes body, digest, tree, file, projection, path, facts;
    M2Status s;
    if (!m2_frame(&packet, &body) || !m2_frame(&packet, &digest) ||
        !m2_digest(body, &f->projection) || !m2_matches(digest, &f->projection) ||
        !m2_frame(&body, &tree) || !m2_matches(tree, &ix->tree) ||
        !m2_frame(&body, &file) || !m2_matches(file, &f->hash) ||
        !take_hash(&body, &f->llbc) || !take_hash(&body, &f->graph) ||
        !m2_frame(&body, &projection) || body.len ||
        !m2_frame(&projection, &path) || path.len != strlen(f->path) ||
        memcmp(path.data, f->path, path.len) ||
        !m2_frame(&projection, &facts) || projection.len) return M2_GRAPH;
    s = rows(ix, i, facts);
    if (s != M2_OK) return s;
  }
  if (packet.len) return M2_GRAPH;
  ix->dependencies = M2_JOINED;
  return M2_OK;
}
