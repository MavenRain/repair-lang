/* BM25, declaration names, source embeddings and typed neighbors get
   separate scores. Use competition ranks, including at the seed cutoff. */
#include "m2/locate.h"
#include <math.h>
#include <string.h>

typedef struct {
  char word[M2_TERMS][M2_WORD];
  unsigned count[M2_TERMS], used;
} Query;

typedef struct { unsigned tf[M2_TERMS], length; } Bag;
typedef struct { Query query; Bag doc[M2_DEFS]; double weight[M2_TERMS]; } Statistics;

static int upper(unsigned c) { return c >= 'A' && c <= 'Z'; }
static int lower(unsigned c) { return c >= 'a' && c <= 'z'; }
static int alnum_ascii(unsigned c) { return upper(c) || lower(c) || (c >= '0' && c <= '9'); }

static int term(Query *q, Bag *bag, const unsigned char *s, size_t n) {
  static const char stop[] =
    " a an and are as at be by can do for from fn has have if in is it its let mut "
    " of on or pub return rs self should that the this to use was when with you ";
  char key[M2_WORD + 2];
  unsigned j;
  size_t i;
  int letters = 0;
  if (n < 2 || n >= M2_WORD) return 1;
  key[0] = ' ';
  for (i = 0; i < n; ++i) {
    unsigned c = s[i];
    if (upper(c)) c += 'a' - 'A';
    if (lower(c)) letters = 1;
    key[i + 1] = (char)c;
  }
  if (!letters) return 1;
  key[n + 1] = ' ';
  key[n + 2] = 0;
  if (strstr(stop, key)) return 1;
  key[n + 1] = 0;
  for (j = 0; j < q->used; ++j) if (!strcmp(q->word[j], key + 1)) break;
  if (bag) {
    ++bag->length;
    if (j < q->used) ++bag->tf[j];
    return 1;
  }
  if (j == q->used) {
    if (j == M2_TERMS) return 0;
    memcpy(q->word[j], key + 1, n + 1);
    ++q->used;
  }
  ++q->count[j];
  return 1;
}

static int tokenize(Query *q, Bag *bag, const unsigned char *s, size_t n) {
  size_t i = 0;
  while (i < n) {
    size_t begin, part, j;
    if (!alnum_ascii(s[i])) { ++i; continue; }
    begin = i;
    while (i < n && (alnum_ascii(s[i]) || s[i] == '_')) ++i;
    if (!term(q, bag, s + begin, i - begin)) return 0;
    part = begin;
    for (j = begin + 1; j < i; ++j) {
      if (s[j] == '_' || (j > part && upper(s[j]) &&
          (!upper(s[j - 1]) || (j + 1 < i && lower(s[j + 1]))))) {
        if (!term(q, bag, s + part, j - part)) return 0;
        part = j + (s[j] == '_');
      }
    }
    if (part != begin && !term(q, bag, s + part, i - part)) return 0;
  }
  return 1;
}

static double match(Statistics *st, const unsigned char *s, size_t n) {
  Bag bag;
  double score = 0;
  unsigned j;
  memset(&bag, 0, sizeof bag);
  /* Document mode cannot add a new term to the query. */
  if (!tokenize(&st->query, &bag, s, n)) return 0;
  for (j = 0; j < st->query.used; ++j) if (bag.tf[j]) score += st->weight[j];
  return score / sqrt(1.0 + bag.length / 20.0);
}

static uint32_t quantize(double x) {
  /* All contributions are nonnegative, finite and bounded by 128 terms. */
  return (uint32_t)(x * 10000.0 + 0.5);
}

static M2Status lexical(M2Index *ix) {
  Statistics st;
  unsigned i, j;
  double length = 0;
  memset(&st, 0, sizeof st);
  if (!tokenize(&st.query, NULL, (const unsigned char *)ix->query, strlen(ix->query)))
    return M2_LIMIT;
  for (i = 0; i < ix->defs; ++i) {
    const M2Definition *d = &ix->def[i];
    const M2File *f = &ix->file[d->file];
    if (!tokenize(&st.query, &st.doc[i], f->src.data + d->decl.start,
                  d->decl.end - d->decl.start) ||
        !tokenize(&st.query, &st.doc[i], (const unsigned char *)f->path, strlen(f->path)))
      return M2_LIMIT;
    length += st.doc[i].length;
  }
  if (!ix->defs) return M2_EMPTY;
  length = length ? length / ix->defs : 1;
  for (j = 0; j < st.query.used; ++j) {
    unsigned df = 0;
    double extra = 0.3 * log(st.query.count[j]);
    for (i = 0; i < ix->defs; ++i) if (st.doc[i].tf[j]) ++df;
    if (df) st.weight[j] = log(1.0 + (ix->defs - df + 0.5) / (df + 0.5)) *
      (1.0 + (extra < 0.8 ? extra : 0.8));
  }
  for (i = 0; i < ix->defs; ++i) {
    M2Definition *d = &ix->def[i];
    const M2File *f = &ix->file[d->file];
    double score = 0, norm = 1.4 * (0.35 + 0.65 * st.doc[i].length / length);
    double path = match(&st, (const unsigned char *)f->path, strlen(f->path));
    double symbol = match(&st, (const unsigned char *)d->symbol, strlen(d->symbol));
    for (j = 0; j < st.query.used; ++j) {
      double tf = st.doc[i].tf[j];
      score += st.weight[j] * 2.4 * tf / (tf + norm);
    }
    if (f->origin == M2_CITED) path += 125;
    d->score.lexical = quantize(score);
    d->score.name = quantize(path + 1.4 * symbol);
  }
  for (i = 0; i < ix->nodes; ++i) {
    M2Anchor *a = &ix->node[i];
    const M2File *file = &ix->file[ix->def[a->owner].file];
    a->local = quantize(match(&st, file->src.data + a->expression.start,
                              a->expression.end - a->expression.start));
  }
  return M2_OK;
}

static uint32_t reciprocal(uint32_t value, unsigned ahead) {
  return value ? 16000000u / (16u + ahead) : 0;
}

static uint32_t blend(const M2Index *ix, unsigned id, int linked) {
  const M2Score *s = &ix->def[id].score;
  unsigned lex = 0, vec = 0, name = 0, link = 0, j;
  for (j = 0; j < ix->defs; ++j) {
    const M2Score *t = &ix->def[j].score;
    lex += t->lexical > s->lexical;
    vec += t->cosine > s->cosine;
    name += t->name > s->name;
    link += t->link > s->link;
  }
  return (36u * reciprocal(s->lexical, lex) + 33u * reciprocal(s->cosine, vec) +
          20u * reciprocal(s->name, name) +
          (linked ? 11u * reciprocal(s->link, link) : 0u)) / 100u;
}

/* For one seed, retain its strongest path at each depth. Parallel edges
   and cycles cannot manufacture votes by revisiting the same endpoint. */
static void spread(M2Index *ix, unsigned seed, uint32_t strength) {
  uint32_t front[M2_DEFS] = {0}, best[M2_DEFS] = {0};
  unsigned depth, i;
  front[seed] = strength;
  for (depth = 0; depth < M2_HOPS; ++depth) {
    uint32_t next[M2_DEFS] = {0};
    for (i = 0; i < ix->edges; ++i) {
      const M2Edge *e = &ix->edge[i];
      uint32_t incoming, outgoing;
      if (e->kind == M2_UNKNOWN) continue;
      incoming = front[e->to] / (e->kind == M2_CALL ? 2u : 4u);
      outgoing = front[e->from] / (e->kind == M2_CALL ? 3u : 5u);
      if (incoming > next[e->from]) next[e->from] = incoming;
      if (outgoing > next[e->to]) next[e->to] = outgoing;
    }
    next[seed] = 0;
    for (i = 0; i < ix->defs; ++i) {
      if (next[i] > best[i]) best[i] = next[i];
      front[i] = next[i];
    }
  }
  for (i = 0; i < ix->defs; ++i) ix->def[i].score.link += best[i];
}

static void dependencies(M2Index *ix) {
  unsigned i, j;
  uint32_t seed[M2_DEFS] = {0};
  for (i = 0; i < ix->defs; ++i) {
    const M2Score *s = &ix->def[i].score;
    if (s->lexical || s->name || (ix->encoder == M2_CODERANK && s->cosine >= 400000))
      seed[i] = blend(ix, i, 0);
  }
  for (i = 0; i < ix->defs; ++i) {
    unsigned end = 0;
    if (!seed[i]) continue;
    for (j = 0; j < ix->defs; ++j) end += seed[j] >= seed[i];
    ix->def[i].score.seed = seed[i];
    ix->def[i].score.seed_end = end;
    if (end <= M2_SEEDS) spread(ix, i, seed[i]);
  }
}

static void order(M2Index *ix) {
  unsigned i, j;
  for (i = 0; i < ix->defs; ++i) {
    M2Definition *d = &ix->def[i];
    M2File *file = &ix->file[d->file];
    /* A subword collision or a low dense cosine alone is no evidence. */
    if (d->score.seed || d->score.link) d->score.total = blend(ix, i, 1);
    if (file->best < d->score.total) file->best = d->score.total;
  }
  for (i = 0; i < ix->nodes; ++i) {
    M2Anchor *a = &ix->node[i];
    const M2Score *s = &ix->def[a->owner].score;
    unsigned ahead = 0;
    for (j = 0; j < ix->nodes; ++j) ahead += ix->node[j].local > a->local;
    a->total = (9u * s->total + reciprocal(a->local, ahead)) / 10u;
    if (!s->total) a->total = 0;
    j = i;
    while (j && ix->node[ix->order[j - 1]].total < a->total) {
      ix->order[j] = ix->order[j - 1];
      --j;
    }
    ix->order[j] = i;
  }
  ix->ties = 0;
  ix->decision = M2_EMPTY;
  if (ix->nodes && ix->node[ix->order[0]].total) {
    uint32_t top = ix->node[ix->order[0]].total;
    while (ix->ties < ix->nodes && ix->node[ix->order[ix->ties]].total == top)
      ++ix->ties;
    ix->decision = ix->ties == 1 ? M2_OK : M2_AMBIGUOUS;
  }
}

M2Status m2_rank(M2Index *ix, M1Bytes vectors) {
  unsigned i;
  M2Status status;
  if (!ix || ix->phase < M2_PREPARED) return M2_INVALID;
  ix->phase = M2_PREPARED;
  if (!m2_revision(ix)) return M2_STALE;
  if (ix->dependencies != M2_JOINED) return M2_GRAPH;
  for (i = 0; i < ix->files; ++i) ix->file[i].best = 0;
  for (i = 0; i < ix->defs; ++i) memset(&ix->def[i].score, 0, sizeof ix->def[i].score);
  status = lexical(ix);
  if (status != M2_OK) return status;
  status = m2_embed(ix, vectors);
  if (status != M2_OK) return status;
  dependencies(ix);
  order(ix);
  ix->phase = M2_RANKED;
  return M2_OK;
}
