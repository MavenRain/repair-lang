/* A snapshot is a sorted set of independent Rust library roots. Work only
   on immutable input bytes. Never open a path obtained from source text. */
#include "m2/locate.h"
#include <string.h>
#include <tree_sitter/api.h>

extern const TSLanguage *tree_sitter_rust(void);

/* Per-file budgets are also part of the report. */

static int alpha(unsigned c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int logical_path(M1Bytes key, char *out) {
  size_t i;
  if (key.len < 4 || key.len >= M2_PATH || memcmp(key.data + key.len - 3, ".rs", 3))
    return 0;
  for (i = 0; i < key.len - 3; ++i) {
    unsigned c = key.data[i];
    if ((!i || key.data[i - 1] == '/') && !alpha(c)) return 0;
    if (!alpha(c) && (c < '0' || c > '9') && c != '-' && c != '/') return 0;
  }
  if (key.data[i - 1] == '/') return 0;
  memcpy(out, key.data, key.len);
  out[key.len] = 0;
  return 1;
}

static int kind(TSNode n, const char *want) {
  return !ts_node_is_null(n) && !strcmp(ts_node_type(n), want);
}

static int bounds(TSNode n, M1Bytes src, M1Span *s) {
  if (ts_node_is_null(n) || ts_node_is_missing(n)) return 0;
  s->start = ts_node_start_byte(n);
  s->end = ts_node_end_byte(n);
  return s->start < s->end && s->end <= src.len;
}

static int hash_span(M1Bytes src, M1Span span, StoreHash *out) {
  M1Bytes x;
  if (span.start >= span.end || span.end > src.len) return 0;
  x.data = src.data + span.start;
  x.len = span.end - span.start;
  return m1_hash(x, out);
}

static M2Status emit(M2Index *ix, unsigned owner, size_t begin, size_t end) {
  M1Bytes src = ix->file[ix->def[owner].file].src;
  if (end < begin || end > src.len) return M2_SYNTAX;
  while (begin < end) {
    M2Chunk *chunk;
    if (ix->chunks == M2_CHUNKS) return M2_LIMIT;
    chunk = &ix->chunk[ix->chunks++];
    chunk->owner = owner;
    chunk->range.start = begin;
    chunk->range.end = end - begin > M2_CHUNK_SIZE ? begin + M2_CHUNK_SIZE : end;
    if (!hash_span(src, chunk->range, &chunk->hash)) return M2_TOOL;
    begin = chunk->range.end;
  }
  return M2_OK;
}

/* Keep consecutive named siblings together, including their leading space.
   Recurse only on oversized nodes. A long ASCII leaf can be split anywhere. */
static M2Status pack(M2Index *ix, unsigned owner, TSNode node, size_t begin,
                     size_t end, unsigned depth, unsigned *fuel) {
  uint32_t i, count;
  size_t group = begin, pos = begin;
  M2Status s;
  if (!depth || !*fuel) return M2_LIMIT;
  --*fuel;
  if (end - begin <= M2_CHUNK_SIZE) return emit(ix, owner, begin, end);
  count = ts_node_named_child_count(node);
  if (count > *fuel) return M2_LIMIT;
  *fuel -= count;
  for (i = 0; i < count; ++i) {
    TSNode child = ts_node_named_child(node, i);
    size_t next;
    if (ts_node_is_null(child)) return M2_SYNTAX;
    next = ts_node_end_byte(child);
    if (next < pos || next > end) return M2_SYNTAX;
    if (next - group > M2_CHUNK_SIZE) {
      s = emit(ix, owner, group, pos);
      if (s != M2_OK) return s;
      group = pos;
    }
    if (next - pos > M2_CHUNK_SIZE) {
      s = pack(ix, owner, child, pos, next, depth - 1, fuel);
      if (s != M2_OK) return s;
      group = next;
    }
    pos = next;
  }
  if (end - group > M2_CHUNK_SIZE) {
    s = emit(ix, owner, group, pos);
    if (s != M2_OK) return s;
    group = pos;
  }
  return emit(ix, owner, group, end);
}

static M2Status walk(M2Index *ix, unsigned owner, TSNode n, unsigned depth, unsigned *fuel) {
  uint32_t i, count;
  if (!depth || !*fuel) return M2_LIMIT;
  --*fuel;
  if (ts_node_is_null(n) || ts_node_is_missing(n)) return M2_SYNTAX;
  if (kind(n, "function_item") || kind(n, "macro_invocation") ||
      kind(n, "closure_expression") || kind(n, "attribute_item")) return M2_UNSUPPORTED;
  if (kind(n, "binary_expression")) {
    TSNode op = ts_node_child_by_field_name(n, "operator", 8);
    if (kind(op, "<") || kind(op, ">") || kind(op, "<=") || kind(op, ">=") ||
        kind(op, "==") || kind(op, "!=")) {
      M2Anchor *a;
      M1Bytes src = ix->file[ix->def[owner].file].src;
      if (ix->nodes == M2_NODES) return M2_LIMIT;
      a = &ix->node[ix->nodes++];
      a->owner = owner;
      if (!bounds(n, src, &a->expression) || !bounds(op, src, &a->token) ||
          a->token.start <= a->expression.start || a->token.end >= a->expression.end)
        return M2_SYNTAX;
      if (!hash_span(src, a->expression, &a->hash)) return M2_TOOL;
    }
  }
  count = ts_node_named_child_count(n);
  if (count > *fuel) return M2_LIMIT;
  for (i = 0; i < count; ++i) {
    M2Status s = walk(ix, owner, ts_node_named_child(n, i), depth - 1, fuel);
    if (s != M2_OK) return s;
  }
  return M2_OK;
}

static M2Status functions(M2Index *ix, unsigned file, TSNode root) {
  M1Bytes src = ix->file[file].src;
  uint32_t i, count;
  unsigned fuel = M2_VISITS, prior = ix->defs;
  if (!kind(root, "source_file") || ts_node_has_error(root) ||
      ts_node_end_byte(root) != src.len) return M2_SYNTAX;
  count = ts_node_named_child_count(root);
  if (count > M2_VISITS) return M2_LIMIT;
  for (i = 0; i < count; ++i) {
    TSNode fn = ts_node_named_child(root, i), name;
    M1Span range;
    M2Definition *d;
    M2Status s;
    size_t j, len;
    if (kind(fn, "line_comment") || kind(fn, "block_comment")) continue;
    if (!kind(fn, "function_item")) return M2_UNSUPPORTED;
    if (ix->defs >= M2_DEFS) return M2_LIMIT;
    d = &ix->def[ix->defs];
    d->file = file;
    name = ts_node_child_by_field_name(fn, "name", 4);
    if (!kind(name, "identifier") || !bounds(name, src, &range) ||
        !bounds(fn, src, &d->decl)) return M2_SYNTAX;
    len = range.end - range.start;
    if (len >= sizeof d->symbol) return M2_LIMIT;
    for (j = 0; j < len; ++j) {
      unsigned c = src.data[range.start + j];
      if (!alpha(c) && (!j || c < '0' || c > '9')) return M2_UNSUPPORTED;
    }
    memcpy(d->symbol, src.data + range.start, len);
    d->symbol[len] = 0;
    for (j = prior; j < ix->defs; ++j)
      if (!strcmp(d->symbol, ix->def[j].symbol)) return M2_SYNTAX;
    if (!hash_span(src, d->decl, &d->hash)) return M2_TOOL;
    s = pack(ix, ix->defs, fn, d->decl.start, d->decl.end, M2_DEPTH, &fuel);
    if (s != M2_OK) return s;
    s = walk(ix, ix->defs, ts_node_child_by_field_name(fn, "body", 4), M2_DEPTH, &fuel);
    if (s != M2_OK) return s;
    ++ix->defs;
  }
  return ix->defs > prior ? M2_OK : M2_UNSUPPORTED;
}

static bool stop(TSParseState *state) {
  unsigned *ticks = state->payload;
  if (!*ticks) return true;
  --*ticks;
  return false;
}

static const char *read_src(void *data, uint32_t pos, TSPoint point, uint32_t *len) {
  const M1Bytes *src = data;
  (void)point;
  *len = 0;
  if (pos >= src->len) return "";
  *len = (uint32_t)(src->len - pos);
  return (const char *)src->data + pos;
}

/* The reader owns the index and borrows the captured source frames.
   Revalidate the whole set, including paths, before using its offsets. */
int m2_revision(const M2Index *ix) {
  StoreHash current;
  return ix && ix->phase != M2_NEW && ix->files && ix->files <= M2_FILES &&
         ix->defs <= M2_DEFS && ix->nodes <= M2_NODES && ix->chunks <= M2_CHUNKS &&
         ix->edges <= M2_EDGES && m2_digest(ix->snapshot, &current) &&
         !memcmp(current.tag, ix->tree.tag, HASH_CHARS);
}

M2Status m2_sources(M2Index *ix, M1Bytes packet) {
  if (!ix) return M2_INVALID;
  memset(ix, 0, sizeof *ix);
  if (!packet.len || !m2_digest(packet, &ix->tree)) return M2_INVALID;
  ix->snapshot = packet;
  while (packet.len) {
    unsigned ticks = M2_PARSE_TICKS;
    TSParseOptions opts = {&ticks, stop};
    M1Bytes path;
    M2File *file;
    TSInput input;
    TSParser *parser;
    TSTree *tree;
    M2Status status;
    size_t i;
    if (ix->files == M2_FILES) return M2_LIMIT;
    file = &ix->file[ix->files];
    if (!m2_frame(&packet, &path) || !logical_path(path, file->path) ||
        (ix->files && strcmp(ix->file[ix->files - 1].path, file->path) >= 0) ||
        !m2_frame(&packet, &file->src) || !file->src.len) return M2_INVALID;
    if (file->src.len > M1_SOURCE_CAP) return M2_LIMIT;
    for (i = 0; i < file->src.len; ++i) {
      unsigned c = file->src.data[i];
      if (c > 126 || (c < 32 && c != '\n' && c != '\t' && c != '\r'))
        return M2_UNSUPPORTED;
    }
    if (!m1_hash(file->src, &file->hash)) return M2_TOOL;
    parser = ts_parser_new();
    if (!parser) return M2_TOOL;
    if (!ts_parser_set_language(parser, tree_sitter_rust())) {
      ts_parser_delete(parser);
      return M2_TOOL;
    }
    input.payload = &file->src;
    input.read = read_src;
    input.encoding = TSInputEncodingUTF8;
    input.decode = NULL;
    tree = ts_parser_parse_with_options(parser, NULL, input, opts);
    status = tree ? functions(ix, ix->files, ts_tree_root_node(tree))
                  : (ticks ? M2_TOOL : M2_LIMIT);
    if (tree) ts_tree_delete(tree);
    ts_parser_delete(parser);
    if (status != M2_OK) return status;
    ++ix->files;
  }
  ix->phase = M2_PARSED;
  return M2_OK;
}
