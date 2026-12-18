/* Test graphs are explicit doubles. The live driver runs Charon. */
#include "m2/locate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
  fprintf(stderr, "M2 check failed at %d: %s\n", __LINE__, #test); return 0; \
} } while (0)

static const char sample[] =
  "pub fn add_one(n:u32)->u32 { n+1 }\n"
  "pub fn gate(count:u32,limit:u32)->u32 { if count <= limit { add_one(count) } else { limit } }\n"
  "pub fn spare(age:u32,cutoff:u32)->u32 { if age == cutoff { age } else { cutoff } }\n";
static const char facts[] =
  "D\tcounter::add_one\nD\tcounter::gate\nD\tcounter::spare\n"
  "C\tcounter::gate\tcounter::add_one\n";
static const char text[] = "count reaches limit and triggers overflow";
static const char twins[] =
  "fn red(age:u32,cutoff:u32)->u32 { if age == cutoff { age } else { cutoff } }\n"
  "fn tan(age:u32,cutoff:u32)->u32 { if age == cutoff { age } else { cutoff } }\n";
static const char twin_graph[] = "D\tcounter::red\nD\tcounter::tan\n";
static char corpus[32768], packet[32768], input[M2_WIRE], saved[M2_REPORT];
static char output[M2_REPORT], real_texts[M2_REPORT];
static M2Index idx;

static M1Bytes bytes(const char *s) {
  M1Bytes x = {(const unsigned char *)s, strlen(s)};
  return x;
}

static int push(M2Buffer *dst, const char *s) {
  return m2_append(dst, "%zu:%s", strlen(s), s) == M2_OK;
}

/* bad_file: 1 = wrong file digest, 2 = wrong path, 3 = a different graph
   digest under a correct packet digest. */
static int build(const char *issue, const char *src, const char *rows,
                 const char *earlier, int bad_tree, int bad_file) {
  char proof[8192], named[4096];
  M2Buffer scoped = {named, 0, sizeof named};
  M2Buffer f = {corpus, 0, sizeof corpus}, g = {packet, 0, sizeof packet};
  M2Buffer p = {proof, 0, sizeof proof}, in = {input, 0, sizeof input};
  StoreHash tree, source, graph, sum;
  CHECK(push(&f, "counter.rs") && push(&f, src));
  CHECK(m2_digest(bytes(corpus), &tree) && m1_hash(bytes(src), &source));
  CHECK(m1_hash(bytes(rows), &graph));
  CHECK(push(&p, bad_tree ? source.tag : tree.tag));
  CHECK(push(&p, bad_file == 1 ? tree.tag : source.tag));
  CHECK(push(&scoped, bad_file == 2 ? "another.rs" : "counter.rs") && push(&scoped, rows));
  CHECK(push(&p, source.tag) && push(&p, bad_file == 3 ? tree.tag : graph.tag));
  CHECK(push(&p, named));
  CHECK(m2_digest(bytes(proof), &sum) && push(&g, proof) && push(&g, sum.tag));
  CHECK(push(&in, issue) && push(&in, corpus) && push(&in, packet));
  CHECK(push(&in, "") && (!earlier || push(&in, earlier)));
  return 1;
}

/* One graph unit as build() writes it: the body, then its digest. */
static int unit(M2Buffer *g, const StoreHash *tree, const char *path,
                const char *src, const char *rows) {
  char proof[8192], named[4096];
  M2Buffer p = {proof, 0, sizeof proof}, scoped = {named, 0, sizeof named};
  StoreHash source, graph, sum;
  CHECK(m1_hash(bytes(src), &source) && m1_hash(bytes(rows), &graph));
  CHECK(push(&scoped, path) && push(&scoped, rows));
  CHECK(push(&p, tree->tag) && push(&p, source.tag) && push(&p, source.tag));
  CHECK(push(&p, graph.tag) && push(&p, named));
  CHECK(m2_digest(bytes(proof), &sum) && push(g, proof) && push(g, sum.tag));
  return 1;
}

static M2Status request(const char *verb) {
  M2Buffer out = {output, 0, sizeof output};
  output[0] = 0;
  return m2_request(verb, bytes(input), &out);
}

static int filtered(void) {
  static const char *const suffix[] = {
    " ``spare cutoff `counter.rs` here``",
    " ` ` ``counter.rs cutoff``",
    "\n-counter.rs cutoff\n+spare",
    "\nProposed edit = spare cutoff\ncounter.rs",
    "\nLocation: counter.rs#L14\nspare",
    "\nAffected site: counter.rs:33\nspare",
    "\nWinner = counter.rs\ncutoff",
    "\nLabel: counter.rs\ncutoff",
    "\nAnswer patch\nspare cutoff",
    " \"wrong\ncounter.rs cutoff\nstill quoted\"",
    " 'wrong\ncounter.rs cutoff\nstill quoted'",
    " \"wrong \\\"counter.rs cutoff\\\" still quoted\"",
    " `wrong\ncounter.rs cutoff\nstill quoted`",
    "\n--- a/counter.rs\n+++ b/counter.rs\n-cutoff\n+cutoff",
    "\nPrevious winner = spare\ncounter.rs cutoff",
    "\nProposal: spare cutoff\ncounter.rs",
    "\nObserved site = counter.rs:33:4\nspare cutoff",
    "\nLabels = spare\ncounter.rs",
    "\n  @@ -33 +34 @@\nspare cutoff",
    "\n> answer: counter.rs cutoff\n> try spare",
    "\n    spare cutoff\n    counter.rs"
  };
  unsigned i;
  for (i = 0; i < sizeof suffix / sizeof suffix[0]; ++i) {
    char raw[512];
    int n = snprintf(raw, sizeof raw, "%s%s", text, suffix[i]);
    CHECK(n > 0 && (size_t)n < sizeof raw);
    CHECK(build(raw, sample, facts, NULL, 0, 0));
    CHECK(request("rank") == M2_OK && !strcmp(saved, output));
  }
  return 1;
}

static int routing(void) {
  const char *fake = "count reaches limit and triggers overflow\n"
    "> update spare cutoff\n~~~diff\n+ spare cutoff\n~~~\n"
    "Suggested solution: spare cutoff\n";
  char different[sizeof sample];
  char *p;
  CHECK(build(text, sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && strstr(output, "decision\tunique\t1\topen\n"));
  CHECK(strstr(output, "anchor\t1\t1\tcounter.rs\tgate\tbinary_expression\t"));
  CHECK(strstr(output, "discovered") && strlen(output) < sizeof saved);
  CHECK(strstr(output, "repair\tready\n") && strstr(output, "seed\t"));
  memcpy(saved, output, strlen(output) + 1);
  CHECK(filtered());
  CHECK(build(fake, sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && !strcmp(saved, output));
  CHECK(build(text, sample, facts, saved, 0, 0));
  CHECK(request("bind") == M2_OK && !strncmp(output, "gate\n", 5));
  memcpy(different, sample, sizeof sample);
  p = strstr(different, "<=");
  CHECK(p != NULL);
  *p = '>';
  CHECK(build(text, different, facts, saved, 0, 0));
  CHECK(request("bind") == M2_STALE && !output[0]);
  CHECK(build(text, sample, facts, saved, 1, 0));
  CHECK(request("bind") == M2_GRAPH && !output[0]);
  CHECK(build(text, sample, facts, saved, 0, 2));
  CHECK(request("bind") == M2_GRAPH && !output[0]);
  CHECK(build(text, sample, facts, NULL, 0, 1));
  CHECK(request("rank") == M2_GRAPH && !output[0]);
  CHECK(build(text, sample, "D\tcounter::gate\n", NULL, 0, 0));
  CHECK(request("rank") == M2_GRAPH);
  p = strstr(saved, "binary_expression");
  CHECK(p != NULL);
  *p = 'X';
  CHECK(build(text, sample, facts, saved, 0, 0));
  CHECK(request("bind") == M2_STALE && !output[0]);
  return 1;
}

static int controls(void) {
  M1Bytes in, item;
  M1Site result;
  M2Buffer docs = {real_texts, 0, sizeof real_texts};
  CHECK(build("age cutoff", twins, twin_graph, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && strstr(output, "decision\tambiguous\t2\topen\n"));
  CHECK(strstr(output, "anchor\t1\t2\tcounter.rs\tred\t"));
  CHECK(strstr(output, "anchor\t1\t2\tcounter.rs\ttan\t"));
  memcpy(saved, output, strlen(output) + 1);
  CHECK(build("age cutoff", twins, twin_graph, saved, 0, 0));
  CHECK(request("bind") == M2_AMBIGUOUS && !output[0]);
  CHECK(build("~~~rust\nage cutoff\n~~~", twins, twin_graph, NULL, 0, 0));
  CHECK(request("rank") == M2_EMPTY);
  CHECK(build("counter.rs age", sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && strstr(output, "\tcited\t"));
  CHECK(build("counter.rs: age cutoff", sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && strstr(output, "\tcited\t"));
  CHECK(build("notcounter.rs age", sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && !strstr(output, "\tcited\t"));
  CHECK(build(text, sample, facts, NULL, 0, 0));
  in = bytes(input);
  CHECK(m2_frame(&in, &item) && m2_frame(&in, &item));
  CHECK(m2_sources(&idx, item) == M2_OK);
  CHECK(m2_frame(&in, &item) && m2_graphs(&idx, item) == M2_OK);
  CHECK(m2_issue(&idx, bytes("add one")) == M2_OK);
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, bytes("")) == M2_OK);
  CHECK(idx.defs == 3 && idx.nodes == 2 && idx.chunks == 3);
  CHECK(idx.def[1].score.link > 0 && idx.def[2].score.link == 0);
  CHECK(idx.def[0].score.lexical && idx.def[0].score.cosine && idx.def[0].score.name);
  CHECK(m2_bind(&idx, &result) == M2_OK && !strcmp(result.function, "gate"));
  ++idx.node[idx.order[0]].token.start;
  CHECK(m2_bind(&idx, &result) == M2_STALE);
  /* Unframed vectors fail at the frame parse. dense() covers a wrong model. */
  CHECK(m2_rank(&idx, bytes("unframed")) == M2_VECTORS);
  in = bytes("01:a");
  CHECK(!m2_frame(&in, &item));
  /* 2^64 + 1 wraps to 1 without the overflow guard and frames "x". */
  in = bytes("18446744073709551617:x");
  CHECK(!m2_frame(&in, &item));
  return 1;
}

/* Synthetic unit vectors exercise the packing contract without a service.
   This query has no matching source terms. Only a dense signal can seed it. */
static int dense(void) {
  static const char model[] =
    "sha256:54c020b986839edfebc904b59119bfc78b5e9d34b400e6e5135f42586c2c0201";
  unsigned char table[4 * 2 * M2_DIM] = {0};
  M1Bytes raw = {table, sizeof table}, all, item, payload;
  M2Buffer docs = {real_texts, 0, sizeof real_texts}, b = {output, 0, sizeof output};
  size_t offset;
  StoreHash sum;
  M1Site site;
  CHECK(build("arboretum", sample, facts, NULL, 0, 0));
  all = bytes(input);
  CHECK(m2_frame(&all, &item) && m2_frame(&all, &item));
  CHECK(m2_sources(&idx, item) == M2_OK);
  CHECK(m2_frame(&all, &item) && m2_graphs(&idx, item) == M2_OK);
  CHECK(m2_issue(&idx, bytes("arboretum")) == M2_OK);
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, bytes("")) == M2_OK && idx.decision == M2_EMPTY);
  CHECK(idx.file[0].best == 0 && idx.def[0].score.total == 0);
  {
    M2Buffer blank = {saved, 0, sizeof saved};
    CHECK(m2_report(&idx, &blank) == M2_OK);
    CHECK(strstr(saved, "decision\tno-evidence\t0\topen\n"));
    CHECK(strstr(saved, "repair\tno-evidence\n"));
  }
  table[0] = 1;
  table[1] = 128; /* -32767 */
  table[2 * M2_DIM] = 255;
  table[2 * M2_DIM + 1] = 127;
  table[4 * M2_DIM + 2] = 255;
  table[4 * M2_DIM + 3] = 127;
  table[6 * M2_DIM] = 1;
  table[6 * M2_DIM + 1] = 128;
  CHECK(m2_digest(raw, &sum));
  CHECK(push(&b, model) && push(&b, idx.documents.tag));
  CHECK(m2_append(&b, "%zu:", sizeof table) == M2_OK);
  offset = b.len;
  CHECK(b.cap - b.len > sizeof table);
  memcpy(output + offset, table, sizeof table);
  b.len += sizeof table;
  CHECK(push(&b, sum.tag));
  payload.data = (const unsigned char *)output;
  payload.len = b.len;
  CHECK(m2_rank(&idx, payload) == M2_OK && idx.encoder == M2_CODERANK);
  CHECK(idx.def[2].score.cosine == 1000000 && !idx.def[0].score.cosine);
  CHECK(m2_bind(&idx, &site) == M2_OK && !strcmp(site.function, "spare"));
  output[3] = 'x';
  CHECK(m2_rank(&idx, payload) == M2_VECTORS && m2_bind(&idx, &site) != M2_OK);
  output[3] = 's';
  output[offset] = 2;
  CHECK(m2_rank(&idx, payload) == M2_VECTORS);
  output[offset] = 0;
  output[offset + 1] = 0;
  raw.data = payload.data + offset;
  b.len = offset + sizeof table;
  CHECK(m2_digest(raw, &sum) && push(&b, sum.tag));
  CHECK(m2_rank(&idx, payload) == M2_VECTORS);
  memcpy(output + offset, table, sizeof table);
  raw.data = table;
  b.len = offset + sizeof table;
  CHECK(m2_digest(raw, &sum) && push(&b, sum.tag));
  CHECK(m2_rank(&idx, payload) == M2_OK);
  CHECK(m2_issue(&idx, bytes("changed text")) == M2_OK);
  CHECK(m2_bind(&idx, &site) != M2_OK);
  docs.len = 0;
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, payload) == M2_VECTORS);
  CHECK(m2_graphs(&idx, bytes("")) == M2_GRAPH);
  CHECK(m2_rank(&idx, bytes("")) == M2_GRAPH);
  return 1;
}

static M2Status parse_one(const char *name, const char *src) {
  M2Buffer f = {corpus, 0, sizeof corpus};
  if (!push(&f, name) || !push(&f, src)) return M2_LIMIT;
  return m2_sources(&idx, bytes(corpus));
}

static int boundaries(void) {
  unsigned i;
  size_t at;
  char scratch[M1_SOURCE_CAP + 2];
  M2Buffer file = {scratch, 0, sizeof scratch};
  M2Buffer many = {corpus, 0, sizeof corpus};
  CHECK(parse_one("../bad.rs", sample) == M2_INVALID);
  CHECK(parse_one("/bad.rs", sample) == M2_INVALID);
  CHECK(parse_one("dir/.rs", sample) == M2_INVALID);
  CHECK(parse_one("dir/src.rs", "fn missing(") == M2_SYNTAX);
  CHECK(parse_one("lib.rs", "mod child;") == M2_UNSUPPORTED);
  CHECK(parse_one("lib.rs", "fn a() {} fn a() {}") == M2_SYNTAX);
  CHECK(push(&many, "z.rs") && push(&many, sample) && push(&many, "a.rs") && push(&many, sample));
  CHECK(m2_sources(&idx, bytes(corpus)) == M2_INVALID);
  many.len = 0;
  for (i = 0; i < M2_FILES; ++i) {
    char name[12];
    int n = snprintf(name, sizeof name, "x%u.rs", i);
    CHECK(n > 0 && (size_t)n < sizeof name && push(&many, name) && push(&many, sample));
  }
  CHECK(m2_sources(&idx, bytes(corpus)) == M2_OK && idx.files == M2_FILES);
  many.len = 0;
  for (i = 0; i <= M2_FILES; ++i) {
    char name[12];
    int n = snprintf(name, sizeof name, "x%u.rs", i);
    CHECK(n > 0 && (size_t)n < sizeof name && push(&many, name) && push(&many, sample));
  }
  CHECK(m2_sources(&idx, bytes(corpus)) == M2_LIMIT);
  CHECK(m2_append(&file, "fn room(a:u32,b:u32)->bool { /*") == M2_OK);
  for (i = 0; i < M2_CHUNK_SIZE * 2; ++i)
    CHECK(m2_append(&file, "a") == M2_OK);
  CHECK(m2_append(&file, "*/ a < b }") == M2_OK);
  CHECK(parse_one("counter.rs", scratch) == M2_OK);
  CHECK(idx.chunks >= 3 && idx.nodes == 1 && idx.defs == 1);
  at = idx.def[0].decl.start;
  for (i = 0; i < idx.chunks; ++i) {
    const M2Chunk *c = &idx.chunk[i];
    CHECK(c->owner == 0 && c->range.start == at && c->range.end > at);
    CHECK(c->range.end - at <= M2_CHUNK_SIZE && c->range.end <= file.len);
    at = c->range.end;
  }
  CHECK(at == file.len && at == idx.def[0].decl.end);
  file.len = 0;
  for (i = 0; i < M2_TERMS; ++i) CHECK(m2_append(&file, "word%u ", i) == M2_OK);
  CHECK(build(scratch, sample, facts, NULL, 0, 0) && request("rank") == M2_OK);
  CHECK(m2_append(&file, "word%u ", i) == M2_OK);
  CHECK(build(scratch, sample, facts, NULL, 0, 0) && request("rank") == M2_LIMIT);
  CHECK(!output[0]);
  file.len = 0;
  for (i = 0; i < M2_DEFS; ++i) CHECK(m2_append(&file, "fn a%u(){}\n", i) == M2_OK);
  CHECK(parse_one("counter.rs", scratch) == M2_OK && idx.defs == M2_DEFS);
  CHECK(m2_append(&file, "fn a%u(){}\n", i) == M2_OK);
  CHECK(parse_one("counter.rs", scratch) == M2_LIMIT);
  /* The corpus must hold the largest source, or push fails first. */
  CHECK((size_t)M1_SOURCE_CAP + 64 < sizeof corpus);
  memset(scratch, ' ', M1_SOURCE_CAP);
  memcpy(scratch, "fn a(){}", 8);
  scratch[M1_SOURCE_CAP] = 0;
  CHECK(parse_one("counter.rs", scratch) == M2_OK);
  scratch[M1_SOURCE_CAP] = ' ';
  scratch[M1_SOURCE_CAP + 1] = 0;
  CHECK(parse_one("counter.rs", scratch) == M2_LIMIT);
  return 1;
}

static int tree_edges(void) {
  static const char chain[] =
    "pub fn needle()->u32 { let marker = 0; marker }\n"
    "pub fn br()->u32 { needle() }\n"
    "pub fn cr()->u32 { br() }\n"
    "pub fn dr()->u32 { cr() }\n"
    "pub fn rf()->u32 { needle() }\n"
    "pub fn op()->u32 { 0 }\n";
  static const char typed[] =
    "D\tcounter::needle\nD\tcounter::br\nD\tcounter::cr\nD\tcounter::dr\n"
    "D\tcounter::rf\nD\tcounter::op\n"
    "C\tcounter::br\tcounter::needle\nC\tcounter::cr\tcounter::br\n"
    "C\tcounter::dr\tcounter::cr\nR\tcounter::rf\tcounter::needle\nU\tcounter::op\n";
  char malformed[1024];
  M1Bytes all, item;
  M2Buffer docs = {real_texts, 0, sizeof real_texts};
  uint32_t seed;
  int n;
  CHECK(build("marker", chain, typed, NULL, 0, 0));
  all = bytes(input);
  CHECK(m2_frame(&all, &item) && m2_frame(&all, &item));
  CHECK(m2_sources(&idx, item) == M2_OK);
  CHECK(m2_frame(&all, &item) && m2_graphs(&idx, item) == M2_OK);
  CHECK(m2_issue(&idx, bytes("marker")) == M2_OK);
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, bytes("")) == M2_OK && idx.nodes == 0 && idx.decision == M2_EMPTY);
  seed = idx.def[0].score.seed;
  CHECK(seed && idx.edges == 5 && idx.edge[4].kind == M2_UNKNOWN);
  CHECK(idx.def[1].score.link == seed / 2 && idx.def[2].score.link == seed / 4);
  CHECK(!idx.def[3].score.link && idx.def[4].score.link == seed / 4);
  CHECK(!idx.def[5].score.link && !idx.def[0].score.link);
  n = snprintf(malformed, sizeof malformed, "%sC\tcounter::gate\tcounter::add_one\n", facts);
  CHECK(n > 0 && (size_t)n < sizeof malformed);
  CHECK(build(text, sample, malformed, NULL, 0, 0) && request("rank") == M2_GRAPH);
  n = snprintf(malformed, sizeof malformed, "%sR\tcounter::gate\tcounter::absent\n", facts);
  CHECK(n > 0 && (size_t)n < sizeof malformed);
  CHECK(build(text, sample, malformed, NULL, 0, 0) && request("rank") == M2_GRAPH);
  n = snprintf(malformed, sizeof malformed, "%sD\tcounter::spare\n", facts);
  CHECK(n > 0 && (size_t)n < sizeof malformed);
  CHECK(build(text, sample, malformed, NULL, 0, 0) && request("rank") == M2_GRAPH);
  return 1;
}

static int seed_cutoff(void) {
  char src[4096], rows[2048];
  M2Buffer file = {src, 0, sizeof src}, graph = {rows, 0, sizeof rows};
  unsigned i;
  for (i = 0; i <= M2_SEEDS; ++i) {
    M2Buffer docs = {real_texts, 0, sizeof real_texts};
    M1Bytes all, item;
    CHECK(i < 26);
    CHECK(m2_append(&file, "fn f%c(score:u32,goal:u32)->bool { score < goal }\n",
                    (int)('a' + i)) == M2_OK);
    CHECK(m2_append(&graph, "D\tcounter::f%c\n", (int)('a' + i)) == M2_OK);
    if (i == 1) CHECK(m2_append(&graph, "C\tcounter::fa\tcounter::fb\n") == M2_OK);
    if (i + 1 < M2_SEEDS) continue;
    CHECK(build("score goal", src, rows, NULL, 0, 0));
    all = bytes(input);
    CHECK(m2_frame(&all, &item) && m2_frame(&all, &item));
    CHECK(m2_sources(&idx, item) == M2_OK);
    CHECK(m2_frame(&all, &item) && m2_graphs(&idx, item) == M2_OK);
    CHECK(m2_issue(&idx, bytes("score goal")) == M2_OK);
    CHECK(m2_documents(&idx, &docs) == M2_OK && m2_rank(&idx, bytes("")) == M2_OK);
    CHECK(idx.def[0].score.seed_end == i + 1 && idx.def[i].score.seed_end == i + 1);
    if (i + 1 == M2_SEEDS) {
      CHECK(idx.def[0].score.link && idx.def[1].score.link);
    } else {
      CHECK(!idx.def[0].score.link && !idx.def[1].score.link);
      CHECK(idx.ties == M2_SEEDS + 1 && idx.decision == M2_AMBIGUOUS);
    }
  }
  return 1;
}

static int untrusted(void) {
  static const char several[] =
    "pub fn within(used:u32,ceiling:u32)->u32 {"
    " if used < ceiling { if used == 0 { 1 } else { used } } else { ceiling } }\n";
  static const char projected[] = "D\tcounter::within\n";
  M1Bytes fields = {NULL, 0}, section;
  char *tree_digest;
  M2Buffer out = {output, 0, 16};
  CHECK(build("ceiling", several, projected, NULL, 0, 0));
  CHECK(request("rank") == M2_OK && strstr(output, "decision\tunique\t1\topen\n"));
  CHECK(strstr(output, "repair\tambiguous\n"));
  memcpy(saved, output, strlen(output) + 1);
  CHECK(build("ceiling", several, projected, saved, 0, 0));
  CHECK(request("bind") == M2_AMBIGUOUS && !output[0]);
  CHECK(build(text, sample, facts, NULL, 0, 0));
  CHECK(m2_request("rank", bytes(input), &out) == M2_LIMIT && out.len == 0 && !output[0]);
  /* The first digest in the packet body is the tree digest. The packet
     digest check refuses this flip before the tree compare. */
  fields = bytes(input);
  CHECK(m2_frame(&fields, &section) && m2_frame(&fields, &section));
  tree_digest = strstr(input + (fields.data - (const unsigned char *)input), "sha256:");
  CHECK(tree_digest != NULL);
  tree_digest[7] = tree_digest[7] == '0' ? '1' : '0';
  CHECK(request("rank") == M2_GRAPH && !output[0]);
  CHECK(build(text, sample, facts, "supplied-site", 0, 0));
  CHECK(request("rank") == M2_INVALID && !output[0]);
  CHECK(build(text, sample, facts, NULL, 0, 0) && request("rank") == M2_OK);
  memcpy(saved, output, strlen(output) + 1);
  CHECK(build("different query", sample, facts, saved, 0, 0));
  CHECK(request("bind") == M2_STALE && !output[0]);
  return 1;
}

/* M2 binds the LLBC and graph digests only through the packet digest. It
   reports them and does not recompute them: it holds only the projection. */
static int reported(void) {
  StoreHash tree, source;
  char cell[2 * HASH_CHARS + 8];
  int n;
  CHECK(build(text, sample, facts, NULL, 0, 0) && request("rank") == M2_OK);
  memcpy(saved, output, strlen(output) + 1);
  CHECK(m2_digest(bytes(corpus), &tree) && m1_hash(bytes(sample), &source));
  n = snprintf(cell, sizeof cell, "\t%s\t%s\t", source.tag, tree.tag);
  CHECK(n > 0 && (size_t)n < sizeof cell && !strstr(saved, cell));
  CHECK(build(text, sample, facts, NULL, 0, 3) && request("rank") == M2_OK);
  CHECK(strstr(output, cell) != NULL);
  CHECK(build(text, sample, facts, saved, 0, 3));
  CHECK(request("bind") == M2_STALE && !output[0]);
  return 1;
}

/* A key word ends the description only at the start of a word. */
static int keyed(void) {
  static const char *const issue[] = {
    "Dispatch: gate cutoff", "Prefix: gate cutoff",
    "Website = gate cutoff", "Malfunction: gate cutoff"
  };
  unsigned i;
  for (i = 0; i < sizeof issue / sizeof issue[0]; ++i) {
    CHECK(build(issue[i], sample, facts, NULL, 0, 0));
    CHECK(request("rank") == M2_OK);
  }
  CHECK(build("Fix: gate cutoff", sample, facts, NULL, 0, 0));
  CHECK(request("rank") == M2_EMPTY);
  return 1;
}

/* The framing layer borrows source bytes. A write to any other root
   invalidates a prior successful report and binding on this revision. */
static int borrowed(void) {
  M2Buffer files = {corpus, 0, sizeof corpus}, docs = {real_texts, 0, sizeof real_texts};
  M2Buffer out = {output, 0, sizeof output}, graphs = {packet, 0, sizeof packet};
  M1Bytes view = {NULL, HASH_CHARS}, field;
  M1Site site;
  StoreHash sum = {{0}}, tree;
  char *at;
  CHECK(build(text, sample, facts, NULL, 0, 0));
  CHECK(m2_sources(&idx, bytes(corpus)) == M2_OK);
  CHECK(m2_graphs(&idx, bytes(packet)) == M2_OK);
  CHECK(m2_issue(&idx, bytes(text)) == M2_OK);
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, bytes("")) == M2_OK);
  CHECK(m2_bind(&idx, &site) == M2_OK);
  at = strstr(corpus, "counter.rs");
  CHECK(at != NULL);
  *at = 'x';
  CHECK(m2_bind(&idx, &site) == M2_STALE);
  CHECK(m2_report(&idx, &out) == M2_STALE && !out.len);
  CHECK(m2_rank(&idx, bytes("")) == M2_STALE);
  CHECK(m2_graphs(&idx, bytes(packet)) == M2_STALE);
  CHECK(push(&files, "a.rs") && push(&files, twins));
  CHECK(push(&files, "counter.rs") && push(&files, sample));
  CHECK(m2_digest(bytes(corpus), &tree));
  CHECK(unit(&graphs, &tree, "a.rs", twins, twin_graph));
  CHECK(unit(&graphs, &tree, "counter.rs", sample, facts));
  CHECK(m2_sources(&idx, bytes(corpus)) == M2_OK);
  CHECK(m2_graphs(&idx, bytes(packet)) == M2_OK);
  CHECK(m2_issue(&idx, bytes(text)) == M2_OK);
  docs.len = 0;
  CHECK(m2_documents(&idx, &docs) == M2_OK);
  CHECK(m2_rank(&idx, bytes("")) == M2_OK);
  CHECK(m2_report(&idx, &out) == M2_OK && out.len);
  CHECK(m2_bind(&idx, &site) == M2_OK && !strcmp(site.function, "gate"));
  at = strstr(corpus, "red");
  CHECK(at != NULL);
  *at = 'b';
  out.len = 0;
  CHECK(m2_bind(&idx, &site) == M2_STALE);
  CHECK(m2_report(&idx, &out) == M2_STALE && !out.len);
  docs.len = 0;
  CHECK(m2_documents(&idx, &docs) == M2_STALE);
  CHECK(m2_issue(&idx, bytes(text)) == M2_STALE);
  CHECK(m2_sources(NULL, bytes(corpus)) == M2_INVALID);
  CHECK(m2_graphs(NULL, bytes(packet)) == M2_INVALID);
  CHECK(m2_issue(NULL, bytes(text)) == M2_INVALID);
  CHECK(m2_documents(NULL, &docs) == M2_INVALID);
  CHECK(m2_rank(NULL, bytes("")) == M2_INVALID);
  CHECK(m2_embed(NULL, bytes("")) == M2_INVALID);
  CHECK(m2_report(NULL, &out) == M2_INVALID);
  CHECK(m2_bind(NULL, &site) == M2_INVALID);
  CHECK(!m2_frame(&view, &field) && !m2_matches(view, &sum));
  CHECK(m2_digest(bytes(text), &sum) && m2_matches(bytes(sum.tag), &sum));
  CHECK(!m2_matches(bytes(sum.tag), NULL));
  CHECK(m2_append(&out, NULL) == M2_INVALID);
  return 1;
}

int main(void) {
  if (!borrowed()) return EXIT_FAILURE;
  if (!routing() || !controls() || !dense()) return EXIT_FAILURE;
  if (!boundaries() || !tree_edges() || !seed_cutoff() || !untrusted()) return EXIT_FAILURE;
  if (!reported() || !keyed()) return EXIT_FAILURE;
  return puts("M2 controls passed") < 0 || fflush(stdout) ? EXIT_FAILURE : EXIT_SUCCESS;
}
