/* Connect the checked role traces in order. The index fixes the values
   read from the external records. It never evaluates Rust or the tools. */
#include "proof/bundle.h"

typedef struct {
  Wire anchor, context[(M1_SOURCE_CAP+2)/3+1];
  size_t prefix, suffix;
} Source;
typedef struct { Wire stopped, votes[ALTERNATIVES], pick; } Decisions;

/* Three bytes fit exactly in F. Keep both sides of the token separate,
   since a replacement can change its length. */
static F pack(const unsigned char *bytes, size_t n) {
  F x = 0;
  unsigned i;
  for (i = 0; i < 3 && i < n; ++i) x |= (F)bytes[i] << (8*i);
  return x;
}

static int context(Builder *b, Source *s, FileData f, M1Span span, int init) {
  size_t len[2], offset[2], i, j, slot = 0;
  if (span.start >= span.end || span.end > f.body.n || f.body.n > M1_SOURCE_CAP) return 0;
  len[0] = span.start;
  len[1] = f.body.n-span.end;
  offset[0] = 0;
  offset[1] = span.end;
  if (init) {
    s->prefix = len[0];
    s->suffix = len[1];
  } else if (s->prefix != len[0] || s->suffix != len[1]) return 0;
  for (i = 0; i < 2; ++i)
    for (j = 0; j < len[i]; j += 3) {
      F x = pack(f.body.p+offset[i]+j, len[i]-j);
      if (slot >= sizeof s->context/sizeof *s->context) return 0;
      if (init) s->context[slot] = fixed_wire(b, x);
      else assert_value(b, s->context[slot], x);
      ++slot;
    }
  return b->ok;
}

static int token(Builder *b, Wire tag, FileData f, M1Span span) {
  static const char *const grammar[ALTERNATIVES] = {"<", "<=", ">", ">=", "==", "!="};
  Wire code = b->zero, count = b->zero;
  unsigned i;
  if (span.start >= span.end || span.end > f.body.n || span.end-span.start > 2 ||
      f.body.p[span.end-1] == 0) return 0;
  for (i = 0; i < ALTERNATIVES; ++i) {
    Wire hit = is_value(b, tag, i);
    F word = pack((const unsigned char *)grammar[i], strlen(grammar[i]));
    count = linear(b, count, 1, hit, 1, 0);
    code = linear(b, code, 1, hit, word, 0);
  }
  assert_value(b, count, 1);
  assert_value(b, code, pack(f.body.p+span.start, span.end-span.start));
  return b->ok;
}

static Wire readings(Builder *b, const Pass *p, const Attempt *a) {
  unsigned i;
  Wire all = b->one;
  for (i = 0; i < CHECKS; ++i) {
    const Observation *o = a->observed+i;
    uint32_t want = p->point[i].required;
    Wire lo = fixed_wire(b, o->word & 65535u);
    Wire hi = fixed_wire(b, o->word >> 16);
    Wire returned = fixed_wire(b, !o->panic);
    Wire same_lo = is_value(b, lo, want & 65535u);
    Wire same_hi = is_value(b, hi, want >> 16);
    Wire same = multiply(b, same_lo, same_hi);
    Wire pass = multiply(b, same, returned);
    all = multiply(b, all, pass);
  }
  assert_value(b, all, !a->pending);
  return all;
}

static int applied(Builder *b, Source *s, Wire authorized, const Attempt *a) {
  assert_value(b, s->anchor, a->from);
  assert_value(b, authorized, a->to);
  return context(b, s, a->applied, a->destination.token, 0) &&
         token(b, authorized, a->applied, a->destination.token);
}

static int attempt(Recorder *r, Source *s, Pass *p, unsigned i, Decisions *d) {
  Builder *b = &r->b;
  Call *op = p->auth+i, *check = p->check+i;
  Attempt *a = p->row+i;
  Wire event, pass, pending;
  if (!call_role(r, ROLE_APPLY, op)) return 0;
  assert_value(b, op->input[0], i);
  assert_wire(b, op->input[1], p->search[i].result);
  assert_value(b, op->input[2], 6);
  assert_value(b, op->input[3], 1);
  assert_value(b, op->input[4], 6);
  assert_value(b, op->input[5], 6);
  assert_value(b, op->input[6], 1);
  assert_value(b, op->input[7], 0);
  assert_wire(b, op->result, p->search[i].result);
  if (!applied(b, s, op->result, a) || !call_role(r, ROLE_APPLY, check)) return 0;
  pass = readings(b, p, a);
  event = linear(b, pass, 1, b->zero, 0, 8);
  pending = linear(b, pass, P-1, b->zero, 0, 1);
  assert_wire(b, check->input[0], op->input[0]);
  assert_wire(b, check->input[1], op->input[1]);
  assert_value(b, check->input[2], a->to);
  assert_value(b, check->input[3], 1);
  assert_wire(b, check->input[4], event);
  assert_value(b, check->input[5], a->direct);
  assert_wire(b, check->input[6], pending);
  assert_value(b, check->input[7], 1);
  assert_wire(b, check->result, event);
  d->votes[i] = check->result;
  return b->ok;
}

static int decide(Recorder *r, Call *selection, const Decisions *p, const Decisions *q) {
  Builder *b = &r->b;
  unsigned i;
  if (!call_role(r, ROLE_REPLAY, selection)) return 0;
  assert_value(b, selection->input[0], ALTERNATIVES);
  assert_value(b, selection->input[1], 8);
  assert_wire(b, selection->input[2], p->stopped);
  assert_wire(b, p->stopped, q->stopped);
  assert_value(b, selection->input[3], 1);
  for (i = 0; i < ALTERNATIVES; ++i) {
    assert_wire(b, selection->input[4+i], p->votes[i]);
    assert_wire(b, selection->input[4+ALTERNATIVES+i], q->votes[i]);
  }
  return b->ok;
}

static int run_pass(Recorder *r, Pass *p, Source *s, Decisions *d) {
  Builder *b = &r->b;
  Wire unchanged = b->zero, slot = b->zero;
  unsigned i, j;
  for (i = 0; i <= ALTERNATIVES; ++i) {
    Call *step = p->search+i;
    if (!call_role(r, ROLE_SEARCH, step)) return 0;
    assert_wire(b, step->input[0], slot);
    assert_value(b, step->input[1], ALTERNATIVES);
    assert_value(b, step->input[2], ALTERNATIVES);
    assert_value(b, step->input[3], 1);
    assert_wire(b, step->input[4], s->anchor);
    assert_value(b, step->input[5], 1);
    for (j = 0; j < ALTERNATIVES; ++j) assert_value(b, step->input[6+j], j);
    if (i < ALTERNATIVES) {
      Wire same = equal_wire(b, step->result, s->anchor);
      assert_wire(b, step->result, step->input[6+i]);
      unchanged = linear(b, unchanged, 1, same, 1, 0);
      slot = linear(b, slot, 1, b->one, 1, 0);
    } else {
      assert_wire(b, slot, step->input[2]);
      assert_wire(b, step->result, slot);
      d->stopped = step->result;
    }
  }
  assert_value(b, unchanged, 1);
  for (i = 0; i < ALTERNATIVES; ++i) if (!attempt(r, s, p, i, d)) return 0;
  if (!decide(r, &p->select, d, d)) return 0;
  d->pick = p->select.result;
  if (!applied(b, s, d->pick, &p->patch)) return 0;
  assert_value(b, readings(b, p, &p->patch), 1);
  return b->ok;
}

int run_constraints(Bundle *bundle) {
  Recorder *r = bundle->rec;
  Builder *b = &r->b;
  Source source;
  Pass *p = bundle->pass;
  Decisions d[2];
  Wire agreed, verdict;
  unsigned i;
  source.anchor = fixed_wire(b, p->row[0].from);
  if (!context(b, &source, p->source, p->site.token, 1) ||
      !token(b, source.anchor, p->source, p->site.token) ||
      !run_pass(r, p, &source, d) || !run_pass(r, p+1, &source, d+1) ||
      !decide(r, &bundle->combined, d, d+1) || !decide(r, &bundle->review, d, d+1)) return 0;
  for (i = 0; i < ALTERNATIVES; ++i) assert_wire(b, d[0].votes[i], d[1].votes[i]);
  assert_wire(b, d[0].pick, bundle->combined.result);
  assert_wire(b, d[1].pick, bundle->review.result);
  agreed = equal_wire(b, bundle->combined.result, bundle->review.result);
  assert_value(b, agreed, 1);
  verdict = linear(b, agreed, REPLAYED, b->zero, 0, 0);
  return finish(b, verdict);
}
