/* The report is canonical. It contains no evaluation labels. Rank intervals
   are inclusive. Equal scores share both endpoints, even at a cutoff. */
#include "m2/locate.h"
#include <string.h>

#define WRITE(...) do { M2Status written = m2_append(out, __VA_ARGS__); \
  if (written != M2_OK) return written; } while (0)

typedef struct { uint32_t score; unsigned id; } Row;

static void insert(Row *rows, unsigned i, uint32_t value) {
  unsigned id = i;
  while (i && rows[i - 1].score < value) {
    rows[i] = rows[i - 1];
    --i;
  }
  rows[i].id = id;
  rows[i].score = value;
}

static void interval(const Row *rows, unsigned n, unsigned i, unsigned *lo, unsigned *hi) {
  unsigned a = i, b = i + 1;
  while (a && rows[a - 1].score == rows[i].score) --a;
  while (b < n && rows[b].score == rows[i].score) ++b;
  *lo = a + 1;
  *hi = b;
}

static const char *origin(const M2File *file) {
  return file->origin == M2_CITED ? "cited" : "discovered";
}

static M2Status rankings(const M2Index *ix, M2Buffer *out) {
  Row rows[M2_NODES];
  unsigned i, a, b;
  for (i = 0; i < ix->files; ++i) insert(rows, i, ix->file[i].best);
  for (i = 0; i < ix->files; ++i) {
    const M2File *f = &ix->file[rows[i].id];
    interval(rows, ix->files, i, &a, &b);
    WRITE("file\t%u\t%u\t%s\t%s\t%u\t%s\t%s\t%s\t%s\n", a, b, f->path,
          origin(f), f->best, f->hash.tag, f->llbc.tag, f->graph.tag, f->projection.tag);
  }
  for (i = 0; i < ix->defs; ++i) insert(rows, i, ix->def[i].score.total);
  for (i = 0; i < ix->defs; ++i) {
    const M2Definition *d = &ix->def[rows[i].id];
    const M2Score *s = &d->score;
    const M2File *f = &ix->file[d->file];
    interval(rows, ix->defs, i, &a, &b);
    WRITE("definition\t%u\t%u\t%s\t%s\tfunction_item\t%zu\t%zu\t%s\t%u"
          "\t%u\t%u\t%u\t%u\t%s\t%u\n",
          a, b, f->path, d->symbol, d->decl.start, d->decl.end, origin(f),
          s->total, s->lexical, s->name, s->cosine, s->link, d->hash.tag, rows[i].id);
  }
  for (i = 0; i < ix->nodes; ++i) {
    rows[i].id = ix->order[i];
    rows[i].score = ix->node[rows[i].id].total;
  }
  for (i = 0; i < ix->nodes; ++i) {
    const M2Anchor *x = &ix->node[rows[i].id];
    const M2Definition *d = &ix->def[x->owner];
    const M2File *f = &ix->file[d->file];
    interval(rows, ix->nodes, i, &a, &b);
    WRITE("anchor\t%u\t%u\t%s\t%s\tbinary_expression\t%zu\t%zu\t%s\t%u"
          "\t%u\t%zu\t%zu\t%zu\t%zu\t%s\t%s\n",
          a, b, f->path, d->symbol, x->expression.start, x->expression.end,
          origin(f), x->total, x->local, d->decl.start, d->decl.end,
          x->token.start, x->token.end, f->hash.tag, x->hash.tag);
  }
  return M2_OK;
}

M2Status m2_report(const M2Index *ix, M2Buffer *out) {
  unsigned i;
  M2Status s;
  M1Site check;
  if (!ix || !out) return M2_INVALID;
  if (ix->phase != M2_RANKED || !m2_revision(ix)) return M2_STALE;
  WRITE("repair-m2\t1\t%s\nissue\t%s\n", ix->tree.tag, ix->query);
  WRITE("model\t%s\t%s\t%d\t%s\t%s\n",
        ix->encoder == M2_CODERANK ? "CodeRankEmbed-Q8" : "subword-v1",
        ix->model.tag, M2_DIM, ix->documents.tag, ix->vectors.tag);
  WRITE("bounds\tfiles=%d\tbytes=%d\tdefs=%d\tnodes=%d\tchunks=%d\tchunk-bytes=%d"
        "\tedges=%d\tseeds=%d\thops=%d\tissue=%d\tterms=%d\n",
        M2_FILES, M1_SOURCE_CAP, M2_DEFS, M2_NODES, M2_CHUNKS, M2_CHUNK_SIZE,
        M2_EDGES, M2_SEEDS, M2_HOPS, M2_ISSUE, M2_TERMS);
  WRITE("policy\tbm25=1.4,0.65\trrf=15\tlexical=36\tcosine=33\tname=20\tlink=11"
        "\tlocal=10\tdense-min=400000\tties=abstain\torder=path,byte\n");
  WRITE("limits\tdepth=%d\tvisits=%d\tparse-ticks=%d\tterm-bytes=%d\tpath-bytes=%d"
        "\tsymbol-bytes=%d\tinput=%d\treport=%d\n", M2_DEPTH, M2_VISITS,
        M2_PARSE_TICKS, M2_WORD - 1, M2_PATH - 1, M1_IDENT_CAP - 1, M2_WIRE, M2_REPORT);
  for (i = 0; i < ix->defs; ++i) {
    const M2Score *score = &ix->def[i].score;
    if (score->seed)
      WRITE("seed\t%u\t%u\t%u\t%s\n", i, score->seed, score->seed_end,
            score->seed_end <= M2_SEEDS ? "used" : "outside");
  }
  for (i = 0; i < ix->chunks; ++i) {
    const M2Chunk *c = &ix->chunk[i];
    WRITE("chunk\t%u\t%u\t%zu\t%zu\t%s\t%u\n", i, c->owner,
          c->range.start, c->range.end, c->hash.tag, c->cosine);
  }
  for (i = 0; i < ix->edges; ++i) {
    const M2Edge *e = &ix->edge[i];
    if (e->kind == M2_UNKNOWN) {
      WRITE("edge\tunknown\t%u\t?\n", e->from);
    } else {
      WRITE("edge\t%s\t%u\t%u\n", e->kind == M2_CALL ? "call" : "reference",
            e->from, e->to);
    }
  }
  s = rankings(ix, out);
  if (s != M2_OK) return s;
  WRITE("decision\t%s\t%u\topen\n", m2_status(ix->decision), ix->ties);
  s = m2_bind(ix, &check);
  if (s == M2_TOOL || s == M2_LIMIT) return s;
  WRITE("repair\t%s\n", s == M2_OK ? "ready" : m2_status(s));
  return M2_OK;
}
