#include "proof/word.h"

uint64_t reading(const Builder *b, ScalarWord w) {
  unsigned i;
  uint64_t x = 0;
  for (i = 8; i; --i) x = (x << 8) | value(b, w.digit[i-1]);
  return x;
}

ScalarWord constant_word(Builder *b, uint64_t x) {
  unsigned i;
  ScalarWord w;
  for (i = 0; i < 8; ++i) w.digit[i] = fixed_wire(b, (F)(x >> (8*i)) & 255u);
  return w;
}

ScalarWord flag_word(Builder *b, Wire bit) {
  ScalarWord w = {{bit}};
  unsigned i;
  for (i = 1; i < 8; ++i) w.digit[i] = b->zero;
  return w;
}

Wire word_equal(Builder *b, ScalarWord x, ScalarWord y) {
  Wire yes = b->one;
  unsigned i;
  for (i = 0; i < 8; ++i) {
    Wire eq = equal_wire(b, x.digit[i], y.digit[i]);
    yes = multiply(b, eq, yes);
  }
  return yes;
}

ScalarWord mux_word(Builder *b, Wire pass, ScalarWord x, ScalarWord y) {
  unsigned i;
  ScalarWord r;
  for (i = 0; i < 8; ++i) r.digit[i] = choose(b, pass, x.digit[i], y.digit[i]);
  return r;
}

/* Recompose fresh bits. No range argument relies on reducing modulo P. */
static Wire bounded(Builder *b, F x, unsigned bits) {
  Wire v = b->zero;
  unsigned i;
  if (bits > 11 || x >= (1u << bits)) {
    b->ok = 0;
    return v;
  }
  for (i = bits; i; --i) {
    Wire bit = bit_wire(b, (x >> (i-1)) & 1u);
    v = linear(b, v, 2, bit, 1, 0);
  }
  return v;
}

static ScalarWord witness_word(Builder *b, uint64_t x) {
  unsigned i;
  ScalarWord w;
  for (i = 0; i < 8; ++i) w.digit[i] = bounded(b, (F)(x >> (8*i)) & 255u, 8);
  return w;
}

static Wire split_digit(Builder *b, Wire z, Wire *lo, unsigned high_bits) {
  F n = value(b, z);
  Wire high, joined;
  *lo = bounded(b, n & 255u, 8);
  high = bounded(b, n >> 8, high_bits);
  joined = linear(b, high, 256, *lo, 1, 0);
  assert_wire(b, z, joined);
  return high;
}

static Wire sum(Builder *b, ScalarWord x, ScalarWord y, int subtract, ScalarWord *z) {
  unsigned i;
  Wire carry = subtract ? b->one : b->zero;
  for (i = 0; i < 8; ++i) {
    Wire a = linear(b, x.digit[i], 1, y.digit[i], subtract ? P-1 : 1, subtract ? 255 : 0);
    Wire t = linear(b, a, 1, carry, 1, 0);
    carry = split_digit(b, t, z->digit+i, 1);
  }
  return carry;
}

/* Compute x*y + addend. Each column is at most
   8*255^2 + 255 + 2047, less than 2^19. Division checks all
   sixteen digits. An unselected Wasm multiply still wraps at 64 bits. */
static ScalarWord schoolbook(Builder *b, ScalarWord x, ScalarWord y,
                             ScalarWord addend, int exact) {
  ScalarWord out;
  Wire carry = b->zero;
  unsigned i, j;
  for (i = 0; i < (exact ? 16u : 8u); ++i) {
    Wire col = carry, low;
    if (i < 8) col = linear(b, col, 1, addend.digit[i], 1, 0);
    for (j = 0; j < 8 && j <= i; ++j) {
      if (i-j < 8) {
        Wire p = multiply(b, x.digit[j], y.digit[i-j]);
        col = linear(b, col, 1, p, 1, 0);
      }
    }
    carry = split_digit(b, col, &low, 11);
    if (i < 8) out.digit[i] = low;
    else assert_value(b, low, 0);
  }
  if (exact) assert_value(b, carry, 0);
  return out;
}

static ScalarWord division(Builder *b, ScalarWord x, ScalarWord y, int remainder) {
  ScalarWord zero = flag_word(b, b->zero), one = flag_word(b, b->one);
  Wire missing = word_equal(b, y, zero);
  ScalarWord d = mux_word(b, missing, one, y), scratch;
  uint64_t a = reading(b, x), n = reading(b, d);
  ScalarWord q, r, restored;
  Wire ge;
  if (!n) {
    b->ok = 0;
    return zero;
  }
  q = witness_word(b, a/n);
  r = witness_word(b, a%n);
  restored = schoolbook(b, q, d, r, 1);
  assert_value(b, word_equal(b, restored, x), 1);
  ge = sum(b, r, d, 1, &scratch);
  assert_value(b, ge, 0);
  return remainder ? r : q;
}

ScalarWord arithmetic(Builder *b, IrOp op, ScalarWord x, ScalarWord y) {
  ScalarWord z, zero = flag_word(b, b->zero);
  Wire bit;
  switch (op) {
    case IR_OP_ADD:
      sum(b, x, y, 0, &z);
      return z;
    case IR_OP_ADD_CARRY:
      bit = sum(b, x, y, 0, &z);
      return flag_word(b, bit);
    case IR_OP_SUB:
      bit = sum(b, x, y, 1, &z);
      return mux_word(b, bit, z, zero);
    case IR_OP_MUL: return schoolbook(b, x, y, zero, 0);
    case IR_OP_LE:
      bit = sum(b, y, x, 1, &z);
      return flag_word(b, bit);
    case IR_OP_EQ: return flag_word(b, word_equal(b, x, y));
    case IR_OP_DIV:
    case IR_OP_MOD: return division(b, x, y, op == IR_OP_MOD);
  }
  b->ok = 0;
  return zero;
}
