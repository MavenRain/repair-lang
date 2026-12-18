/* Rebind the operation and both operands. Each command and receipt
   belongs to one actual candidate, including the fresh patch check. */
#include "proof/bundle.h"
#include <stdio.h>

static const char *const tokens[] = {"<", "<=", ">", ">=", "==", "!="};

static int binding(Bundle *b, Pass *p, const char *dir, unsigned slot, Attempt *a) {
  char edit[M1_OPERATION_CAP], request[M1_OPERATION_CAP+128];
  unsigned char bytes[M1_SOURCE_CAP];
  size_t len;
  int n;
  if (slot >= ALTERNATIVES ||
      m1_bind(&p->site, tokens[slot], &a->edit) != M1_OK ||
      m1_operation(source_of(p->source), &a->edit, edit, sizeof edit) != M1_OK ||
      !file_data(b, dir, "operation.json", sizeof request, &a->request) ||
      !file_data(b, dir, "counter.rs", M1_SOURCE_CAP, &a->applied)) return 0;
  n = snprintf(request, sizeof request, "{\"profile\":\"%s\",\"edit\":%s}", b->profile.key.tag, edit);
  if (n < 0 || (size_t)n >= sizeof request || !matches(a->request, request) ||
      m1_apply(source_of(p->source), &a->edit, 1, bytes, sizeof bytes, &len) != M1_OK ||
      !same_data(a->applied.body, (View){bytes, len}) ||
      m1_readback(source_of(p->source), &a->edit, source_of(a->applied), &a->destination) != M1_OK)
    return 0;
  for (a->from = 0; a->from < ALTERNATIVES; ++a->from)
    if (!strcmp(p->site.op, tokens[a->from])) break;
  for (a->to = 0; a->to < ALTERNATIVES; ++a->to)
    if (!strcmp(a->destination.op, tokens[a->to])) break;
  return a->from < ALTERNATIVES && a->to == slot;
}

static int observed(const Pass *p, Attempt *a) {
  unsigned i;
  Cursor c = cursor_of(a->readings);
  a->verdict = 9;
  for (i = 0; i < CHECKS; ++i) {
    Observation *o = a->observed+i;
    uint64_t x, y, z;
    if (!decimal(&c, &x) || !skip(&c, ",") || !decimal(&c, &y) || !skip(&c, "\t") ||
        x != p->point[i].left || y != p->point[i].right) return 0;
    o->panic = skip(&c, "panic");
    if (!o->panic) {
      if (!decimal(&c, &z) || z > UINT32_MAX) return 0;
      o->word = (uint32_t)z;
    } else o->word = 0;
    if (!skip(&c, "\n")) return 0;
    if (o->panic || o->word != p->point[i].required) a->verdict = 8;
  }
  a->pending = a->verdict != 9;
  return !c.n;
}

static int receipt(Bundle *b, Pass *p, const char *dir, Attempt *a) {
  Invocation record;
  unsigned char joined[2*M1_SOURCE_CAP];
  char line[1024];
  int n;
  size_t cut = p->source.body.n, m = a->applied.body.n;
  if (cut > M1_SOURCE_CAP || m > M1_SOURCE_CAP) return 0;
  memcpy(joined, p->source.body.p, cut);
  memcpy(joined+cut, a->applied.body.p, m);
  if (!command_data(b, dir, "record", (View){joined,cut+m}, 0, &record) ||
      !file_data(b, dir, "receipt.json", sizeof line, &a->receipt) ||
      !same_data(record.output.body, a->receipt.body)) return 0;
  n = snprintf(line, sizeof line,
    "{\"candidate\":\"%s\",\"syntax\":\"%s\",\"profile\":\"%s\","
    "\"law\":\"%s\",\"harness\":\"%s\",\"record\":\"%s\","
    "\"observation\":\"%c\",\"pending\":%s,\"scope\":\"external\"}\n",
    a->applied.key.tag, a->destination.subtree.tag, b->profile.key.tag,
    p->specification.key.tag, p->harness.key.tag, a->evidence.key.tag,
    a->pending ? 'N' : 'Y', a->pending ? "true" : "false");
  return n > 0 && (size_t)n < sizeof line && matches(a->receipt, line);
}

int read_attempt(Bundle *b, Pass *p, const char *dir, unsigned slot, int patch, Attempt *a) {
  Invocation origin, rust, direct, charon, graph, readings;
  FileData llbc, extracted;
  View empty = bytes_of("");
  char expected[2048];
  int n;
  if (!binding(b, p, dir, slot, a) ||
      !command_data(b, dir, patch ? "patch" : "apply",
                    patch ? p->diff.body : p->source.body, 0, &origin) ||
      !same_data(origin.output.body, patch ? empty : a->applied.body) ||
      !command_data(b, dir, "charon", empty, 0, &charon) ||
      !file_data(b, dir, "input.llbc", 4194304, &llbc) || !llbc.body.n ||
      !command_data(b, dir, "graph", empty, 0, &graph) ||
      !file_data(b, dir, "graph.json", 1048576, &extracted) || !extracted.body.n ||
      !same_data(graph.output.body, extracted.body) ||
      !command_data(b, dir, "readings", empty, 0, &readings)) return 0;
  a->readings = readings.output;
  if (!observed(p, a) ||
      !command_data(b, dir, "rust", empty, a->pending, &rust) ||
      !command_data(b, dir, "direct", empty, a->pending, &direct) ||
      !proof_status(&rust, !a->pending) || !proof_status(&direct, !a->pending) ||
      !file_data(b, dir, "evidence.txt", sizeof expected, &a->evidence)) return 0;
  a->direct = direct.output.body.n ? 9 : 8;
  n = snprintf(expected, sizeof expected,
    "repair-m1-external-v1\nprofile %s\nsource %s\noperation %s\ncandidate %s\n"
    "claims %s\ndriver %s\norigin %s\nllbc %s\ngraph %s\nreadings %s\n"
    "rust %s\ndirect %s\ncharon %s\nextractor %s\nobserver %s\n"
    "verdict %c\nclaim lawBounded\nscope three fixed inputs only\npending %s\n",
    b->profile.key.tag, p->source.key.tag, a->request.key.tag, a->applied.key.tag,
    p->specification.key.tag, p->harness.key.tag, origin.record.key.tag, llbc.key.tag,
    extracted.key.tag, a->readings.key.tag, rust.record.key.tag, direct.record.key.tag,
    charon.record.key.tag, graph.record.key.tag, readings.record.key.tag,
    a->pending ? 'N' : 'Y', a->pending ? "lawBounded" : "none-in-scope");
  return n > 0 && (size_t)n < sizeof expected && matches(a->evidence, expected) &&
         receipt(b, p, dir, a);
}
