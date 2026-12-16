/* Binary contract tests. A zero byte can belong to a LEB immediate,
   section length, or local index. Only an instruction can trap. */
#include "target.h"

#include <stdio.h>
#include <string.h>

static int expect(const char *name, int want, const unsigned char *bytes, size_t n) {
  WasmBounds b;
  int ok = wasm_certify(bytes, n, &b);
  if (ok != want) {
    fprintf(stderr, "scan %s expected %d, got %d\n", name, want, ok);
    return 0;
  }
  if (ok && (b.functions != 1 || b.max_stack == 0 || b.max_stack > WASM_STACK_MAX))
    return 0;
  return 1;
}

static int body(const char *name, int want, const unsigned char *code, size_t n) {
  static const unsigned char prefix[] = {
    0,97,115,109,1,0,0,0,
    1,6,1,96,1,126,1,126,
    3,2,1,0,
    7,5,1,1,120,0,0
  };
  unsigned char buf[256];
  size_t i = sizeof prefix;
  if (n > 120u)
    return 0;
  memcpy(buf, prefix, i);
  buf[i++] = 10;
  buf[i++] = (unsigned char)(n + 4u);
  buf[i++] = 1;
  buf[i++] = (unsigned char)(n + 2u);
  buf[i++] = 0;
  memcpy(buf + i, code, n);
  i += n;
  buf[i++] = 11;
  if (want) {
    size_t j;
    for (j = 0; j < i; j++)
      if (!expect("truncation", 0, buf, j))
        return 0;
    buf[i] = 0;
    if (!expect("trailer", 0, buf, i + 1u))
      return 0;
  }
  return expect(name, want, buf, i);
}

static int experiments(void) {
  static const unsigned char zero[] = {0x42,0};
  static const unsigned char identity[] = {0x20,0};
  static const unsigned char div[] = {0x20,0,0x42,2,0x80};
  static const unsigned char protected_div[] = {0x42,5,0x20,0,0x20,0,0x50,0xad,0x84,0x80};
  static const unsigned char trap[] = {0,0x42,0};
  static const unsigned char bad_div[] = {0x20,0,0x42,0,0x80};
  static const unsigned char bad_mod[] = {0x42,9,0x20,0,0x82};
  static const unsigned char bad_signed[] = {0x20,0,0x42,0x7f,0x7f};
  static const unsigned char no_guard[] = {0x42,5,0x20,0,0x42,1,0x50,0xad,0x84,0x80};
  static const unsigned char wrong_local[] = {0x20,1};
  static const unsigned char call[] = {0x20,0,0x10,0};
  static const unsigned char grow[] = {0x41,1,0x40,0,0xad};
  static const unsigned char read[] = {0x41,0,0x29,3,0};
  static const unsigned char unterminated[] = {0x42,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80};
  static const unsigned char wide[] = {0x42,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x01};
  static const unsigned char sign_min[] = {0x42,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x7f};
  static const unsigned char empty_stack[] = {0x7c};
  static const unsigned char extra[] = {0x42,1,0x42,0};
  static const unsigned char wrong_type[] = {0x20,0,0x50};
  static const unsigned char loop[] = {3,64,12,0,11,0x42,0};
  static const unsigned char branch_trap[] = {0x20,0,0x50,4,64,0,5,11,0x42,1};
  static const unsigned char bad_branch[] = {0x20,0,0x50,4,64,0x42,3,5,11,0x42,1};
  return body("zero", 1, zero, sizeof zero)
      && body("identity", 1, identity, sizeof identity)
      && body("division", 1, div, sizeof div)
      && body("safe divisor", 1, protected_div, sizeof protected_div)
      && body("high bit", 1, sign_min, sizeof sign_min)
      && body("unreachable", 0, trap, sizeof trap)
      && body("zero divisor", 0, bad_div, sizeof bad_div)
      && body("unguarded remainder", 0, bad_mod, sizeof bad_mod)
      && body("signed division", 0, bad_signed, sizeof bad_signed)
      && body("unrelated guard", 0, no_guard, sizeof no_guard)
      && body("local", 0, wrong_local, sizeof wrong_local)
      && body("call", 0, call, sizeof call)
      && body("grow", 0, grow, sizeof grow)
      && body("load", 0, read, sizeof read)
      && body("unterminated", 0, unterminated, sizeof unterminated)
      && body("wide", 0, wide, sizeof wide)
      && body("underflow", 0, empty_stack, sizeof empty_stack)
      && body("extra result", 0, extra, sizeof extra)
      && body("result type", 0, wrong_type, sizeof wrong_type)
      && body("loop", 0, loop, sizeof loop)
      && body("trap in branch", 0, branch_trap, sizeof branch_trap)
      && body("branch stack", 0, bad_branch, sizeof bad_branch);
}

/* Exercise the declared limits independently of the guest compiler.
   Each module has one i64 parameter. Code profiles use one local or more. */
static size_t put_size(unsigned char *p, uint32_t x) {
  size_t n = 0;
  do {
    unsigned digit = x & 127u;
    x >>= 7;
    p[n++] = (unsigned char)(digit | (x == 0 ? 0u : 128u));
  } while (x != 0);
  return n;
}

#define CODE_TEST_BYTES (WASM_STEPS_MAX * 2u + 256u)

static int profile(const char *name, int want, const unsigned char *code, size_t n,
                   uint32_t locals, uint32_t stack, uint32_t depth, uint32_t steps) {
  static const unsigned char start[] = {
    0,97,115,109,1,0,0,0,1,6,1,96,1,126,1,126,3,2,1,0,7,5,1,1,120,0,0,10
  };
  static unsigned char image[CODE_TEST_BYTES + 96u];
  unsigned char group[8], size[5];
  size_t at = sizeof start, ng = 1, ns;
  WasmBounds b = {0};
  int ok;
  if (n > CODE_TEST_BYTES || locals == 0)
    return 0;
  memcpy(image, start, at);
  group[0] = locals > 1u;
  if (locals > 1u) {
    ng += put_size(group + ng, locals - 1u);
    group[ng++] = 0x7e;
  }
  ns = put_size(size, (uint32_t)(ng + n));
  at += put_size(image + at, (uint32_t)(1u + ns + ng + n));
  image[at++] = 1;
  memcpy(image + at, size, ns);
  at += ns;
  memcpy(image + at, group, ng);
  at += ng;
  memcpy(image + at, code, n);
  ok = wasm_certify(image, at + n, &b);
  if (ok != want || (ok && (b.functions != 1u || b.max_locals != locals ||
      b.max_stack != stack || b.max_control != depth || b.max_steps != steps))) {
    fprintf(stderr, "wrong scanner decision or bounds for %s\n", name);
    return 0;
  }
  return 1;
}

static int limits(unsigned extra) {
  static unsigned char code[CODE_TEST_BYTES];
  static const unsigned char id[] = {0x20,0,11};
  static const unsigned char start_if[] = {0x20,0,0x50,4,64};
  static const unsigned char store[] = {0x20,0,0x21,0};
  uint32_t h = WASM_STACK_MAX + extra, d = WASM_CONTROL_MAX + extra;
  uint32_t t = WASM_STEPS_MAX + extra, i;
  size_t n = 0;
  int want = extra == 0;
  if (extra > 1u || h == 0 || h > sizeof code / 3u || d > (sizeof code - 3u) / 7u ||
      t < 7u || t > (sizeof code - 32u) / 2u)
    return 0;
  if (!profile("locals", want, id, sizeof id, WASM_LOCALS_MAX + extra, 1, 0, 2))
    return 0;
  for (i = 0; i < h; i++) {
    code[n++] = 0x42;
    code[n++] = 0;
  }
  for (i = 1; i < h; i++)
    code[n++] = 0x7c;
  code[n++] = 11;
  if (!profile("operand stack", want, code, n, 1, h, 0, h * 2u))
    return 0;
  n = 0;
  for (i = 0; i < d; i++) {
    memcpy(code + n, start_if, sizeof start_if);
    n += sizeof start_if;
  }
  for (i = 0; i < d; i++) {
    code[n++] = 5;
    code[n++] = 11;
  }
  memcpy(code + n, id, sizeof id);
  if (!profile("controls", want, code, n + sizeof id, 1, 1, d, d * 5u + 2u))
    return 0;
  n = 0;
  i = 2u;
  if (t % 2u != 0) {
    memcpy(code, start_if, sizeof start_if);
    n = sizeof start_if;
    code[n++] = 5;
    code[n++] = 11;
    i += 5u;
  }
  for (; i < t; i += 2u) {
    memcpy(code + n, store, sizeof store);
    n += sizeof store;
  }
  memcpy(code + n, id, sizeof id);
  return profile("steps", want, code, n + sizeof id, 1, 1, t % 2u, t);
}

static int provenance(void) {
  static const unsigned char mismatched[] = {0x42,5,0x20,1,0x20,0,0x50,0xad,0x84,0x80,11};
  static const unsigned char changed[] = {0x42,5,0x20,0,0x42,1,0x21,0,0x20,0,0x50,0xad,0x84,0x82,11};
  static const unsigned char dead[] = {0x42,1,0x50,4,64,0,5,11,0x42,0,11};
  static const unsigned char overlong[] = {0x42,0x80,0,11};
  static const unsigned char invalid_index[] = {0x20,0x80,0x80,0x80,0x80,0x10,11};
  return profile("unrelated locals", 0, mismatched, sizeof mismatched, 2, 0, 0, 0)
      && profile("changed local", 0, changed, sizeof changed, 1, 0, 0, 0)
      && profile("dead trap", 0, dead, sizeof dead, 1, 0, 0, 0)
      && profile("overlong immediate", 0, overlong, sizeof overlong, 1, 0, 0, 0)
      && profile("wide index", 0, invalid_index, sizeof invalid_index, 1, 0, 0, 0);
}

static int raw_expect(const char *name, int want, const unsigned char *bytes, size_t n, uint32_t funcs) {
  WasmBounds b = {0};
  int ok = wasm_certify(bytes, n, &b);
  if (ok != want || (ok && b.functions != funcs)) {
    fprintf(stderr, "raw scan %s expected %d (funcs=%u), got %d (funcs=%u)\n",
            name, want, (unsigned)funcs, ok, (unsigned)b.functions);
    return 0;
  }
  return 1;
}

static int raw_modules(void) {
  static const unsigned char empty_valid[] = {
    0,97,115,109,1,0,0,0, 1,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char bad_magic[] = {
    1,97,115,109,1,0,0,0, 1,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char bad_ver[] = {
    0,97,115,109,2,0,0,0, 1,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char custom_sec[] = {
    0,97,115,109,1,0,0,0, 0,2,1,'a', 1,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char import_sec[] = {
    0,97,115,109,1,0,0,0, 1,1,0, 2,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char mem_sec[] = {
    0,97,115,109,1,0,0,0, 1,1,0, 3,1,0, 5,3,1,0,1, 7,1,0, 10,1,0
  };
  static const unsigned char dup_type[] = {
    0,97,115,109,1,0,0,0, 1,1,0, 1,1,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char reordered[] = {
    0,97,115,109,1,0,0,0, 3,1,0, 1,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char count_mismatch[] = {
    0,97,115,109,1,0,0,0, 1,6,1,96,1,126,1,126, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char bad_form[] = {
    0,97,115,109,1,0,0,0, 1,6,1,0x5f,1,126,1,126, 3,2,1,0, 7,5,1,1,'x',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_param_ty[] = {
    0,97,115,109,1,0,0,0, 1,6,1,96,1,0x7f,1,126, 3,2,1,0, 7,5,1,1,'x',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_res_count[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,1,126,0, 3,2,1,0, 7,5,1,1,'x',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_res_ty[] = {
    0,97,115,109,1,0,0,0, 1,6,1,96,1,126,1,0x7f, 3,2,1,0, 7,5,1,1,'x',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_type_idx[] = {
    0,97,115,109,1,0,0,0, 1,6,1,96,1,126,1,126, 3,2,1,1, 7,5,1,1,'x',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char trail_type[] = {
    0,97,115,109,1,0,0,0, 1,2,0,0, 3,1,0, 7,1,0, 10,1,0
  };
  static const unsigned char empty_export[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,4,1,0,0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char space_export[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,' ',0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char nonascii_export[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,0x7f,0,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_exp_kind[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',1,0, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char bad_exp_idx[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,1, 10,6,1,4,0,0x42,0,11
  };
  static const unsigned char dup_export[] = {
    0,97,115,109,1,0,0,0,
    1,9,2, 96,0,1,126, 96,0,1,126,
    3,3,2, 0,1,
    7,9,2, 1,'a',0,0, 1,'a',0,1,
    10,11,2, 4,0,0x42,0,11, 4,0,0x42,0,11
  };
  static const unsigned char two_valid[] = {
    0,97,115,109,1,0,0,0,
    1,9,2, 96,0,1,126, 96,0,1,126,
    3,3,2, 0,1,
    7,9,2, 1,'a',0,0, 1,'b',0,1,
    10,11,2, 4,0,0x42,0,11, 4,0,0x42,1,11
  };
  static const unsigned char two_local_groups[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,0,
    10,10,1, 8,2, 1,0x7e, 1,0x7e, 0x42,0,11
  };
  static const unsigned char zero_extra_local[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,0,
    10,8,1, 6,1, 0,0x7e, 0x42,0,11
  };
  static const unsigned char bad_local_ty[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,0,
    10,8,1, 6,1, 1,0x7f, 0x42,0,11
  };
  static const unsigned char max_u32_local[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,0,
    10,12,1, 10,1, 0xff,0xff,0xff,0xff,0x0f, 0x7e, 0x42,0,11
  };
  static const unsigned char trail_code[] = {
    0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7,5,1,1,'x',0,0,
    10,7,1, 4,0,0x42,0,11, 0
  };
  unsigned char too_many_params[64];
  unsigned char long_name[320];
  WasmBounds b;
  size_t k = 0;
  /* > 16 params */
  {
    static const unsigned char hdr[] = {0,97,115,109,1,0,0,0, 1,22,1,96,17};
    memcpy(too_many_params, hdr, sizeof hdr);
    k = sizeof hdr;
    memset(too_many_params + k, 0x7e, 17);
    k += 17;
    too_many_params[k++] = 1;
    too_many_params[k++] = 0x7e;
    too_many_params[k++] = 3; too_many_params[k++] = 2; too_many_params[k++] = 1; too_many_params[k++] = 0;
    too_many_params[k++] = 7; too_many_params[k++] = 5; too_many_params[k++] = 1; too_many_params[k++] = 1;
    too_many_params[k++] = 'x'; too_many_params[k++] = 0; too_many_params[k++] = 0;
    too_many_params[k++] = 10; too_many_params[k++] = 6; too_many_params[k++] = 1; too_many_params[k++] = 4;
    too_many_params[k++] = 0; too_many_params[k++] = 0x42; too_many_params[k++] = 0; too_many_params[k++] = 11;
  }
  /* 256-byte export name (> WASM_NAME_MAX) */
  {
    static const unsigned char p1[] = {0,97,115,109,1,0,0,0, 1,5,1,96,0,1,126, 3,2,1,0, 7};
    size_t at = sizeof p1;
    memcpy(long_name, p1, at);
    at += put_size(long_name + at, 1u + 2u + 256u + 2u);
    long_name[at++] = 1;
    at += put_size(long_name + at, 256u);
    memset(long_name + at, 'a', 256u);
    at += 256u;
    long_name[at++] = 0;
    long_name[at++] = 0;
    long_name[at++] = 10; long_name[at++] = 6; long_name[at++] = 1; long_name[at++] = 4;
    long_name[at++] = 0; long_name[at++] = 0x42; long_name[at++] = 0; long_name[at++] = 11;
    if (!raw_expect("256-byte export", 0, long_name, at, 0))
      return 0;
  }
  /* > 512 functions in type section */
  {
    static const unsigned char too_many_funcs[] = {
      0,97,115,109,1,0,0,0, 1,2,0x81,0x04
    };
    if (!raw_expect(">512 funcs", 0, too_many_funcs, sizeof too_many_funcs, 0))
      return 0;
  }
  if (wasm_certify(NULL, sizeof empty_valid, &b) ||
      wasm_certify(empty_valid, sizeof empty_valid, NULL) ||
      wasm_certify(empty_valid, WASM_BYTES_MAX + 1u, &b))
    return 0;
  return raw_expect("empty valid", 1, empty_valid, sizeof empty_valid, 0)
      && raw_expect("two valid", 1, two_valid, sizeof two_valid, 2)
      && raw_expect("bad magic", 0, bad_magic, sizeof bad_magic, 0)
      && raw_expect("bad version", 0, bad_ver, sizeof bad_ver, 0)
      && raw_expect("custom section", 0, custom_sec, sizeof custom_sec, 0)
      && raw_expect("import section", 0, import_sec, sizeof import_sec, 0)
      && raw_expect("memory section", 0, mem_sec, sizeof mem_sec, 0)
      && raw_expect("dup type", 0, dup_type, sizeof dup_type, 0)
      && raw_expect("reordered sections", 0, reordered, sizeof reordered, 0)
      && raw_expect("count mismatch", 0, count_mismatch, sizeof count_mismatch, 0)
      && raw_expect("bad form", 0, bad_form, sizeof bad_form, 0)
      && raw_expect("bad param type", 0, bad_param_ty, sizeof bad_param_ty, 0)
      && raw_expect("bad result count", 0, bad_res_count, sizeof bad_res_count, 0)
      && raw_expect("bad result type", 0, bad_res_ty, sizeof bad_res_ty, 0)
      && raw_expect("bad type idx", 0, bad_type_idx, sizeof bad_type_idx, 0)
      && raw_expect("trailing type", 0, trail_type, sizeof trail_type, 0)
      && raw_expect("too many params", 0, too_many_params, k, 0)
      && raw_expect("empty export", 0, empty_export, sizeof empty_export, 0)
      && raw_expect("space export", 0, space_export, sizeof space_export, 0)
      && raw_expect("nonascii export", 0, nonascii_export, sizeof nonascii_export, 0)
      && raw_expect("bad export kind", 0, bad_exp_kind, sizeof bad_exp_kind, 0)
      && raw_expect("bad export idx", 0, bad_exp_idx, sizeof bad_exp_idx, 0)
      && raw_expect("dup export", 0, dup_export, sizeof dup_export, 0)
      && raw_expect("two local groups", 0, two_local_groups, sizeof two_local_groups, 0)
      && raw_expect("zero extra local", 0, zero_extra_local, sizeof zero_extra_local, 0)
      && raw_expect("bad local type", 0, bad_local_ty, sizeof bad_local_ty, 0)
      && raw_expect("u32 max local", 0, max_u32_local, sizeof max_u32_local, 0)
      && raw_expect("trailing code", 0, trail_code, sizeof trail_code, 0);
}

static int control_and_leb_cases(void) {
  static const unsigned char missing_else[] = {0x20,0,0x50, 4,64, 11, 0x42,0};
  static const unsigned char dup_else[] = {0x20,0,0x50, 4,64, 5, 5, 11, 0x42,0};
  static const unsigned char bare_else[] = {5, 0x42,0};
  static const unsigned char bad_blocktype[] = {0x20,0,0x50, 4,0x7e, 0x42,0, 5, 0x42,1, 11};
  static const unsigned char if_empty_stack[] = {4,64, 5, 11, 0x42,0};
  static const unsigned char if_two_stack[] = {0x42,0, 0x20,0,0x50, 4,64, 5, 11};
  static const unsigned char if_i64_cond[] = {0x20,0, 4,64, 5, 11, 0x42,0};
  static const unsigned char inner_end_nonempty[] = {0x20,0,0x50, 4,64, 5, 0x42,1, 11, 0x42,0};
  static const unsigned char select_ok[] = {0x42,1, 0x42,2, 0x20,0,0x50, 0x1b};
  static const unsigned char select_underflow[] = {0x42,1, 0x20,0,0x50, 0x1b};
  static const unsigned char select_bad_cond[] = {0x42,1, 0x42,2, 0x42,0, 0x1b};
  static const unsigned char select_bad_val[] = {0x20,0,0x50, 0x42,2, 0x20,0,0x50, 0x1b};
  static const unsigned char ten_byte_zero[] = {0x42,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x00};
  static const unsigned char ten_byte_zero_div[] = {0x20,0, 0x42,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x00, 0x80};
  static const unsigned char neg_overlong1[] = {0x42,0xc0,0x7f};
  static const unsigned char neg_overlong2[] = {0x42,0xff,0x7f};
  return body("select ok", 1, select_ok, sizeof select_ok)
      && body("missing else", 0, missing_else, sizeof missing_else)
      && body("dup else", 0, dup_else, sizeof dup_else)
      && body("bare else", 0, bare_else, sizeof bare_else)
      && body("bad blocktype", 0, bad_blocktype, sizeof bad_blocktype)
      && body("if empty stack", 0, if_empty_stack, sizeof if_empty_stack)
      && body("if two stack", 0, if_two_stack, sizeof if_two_stack)
      && body("if i64 cond", 0, if_i64_cond, sizeof if_i64_cond)
      && body("inner end nonempty", 0, inner_end_nonempty, sizeof inner_end_nonempty)
      && body("select underflow", 0, select_underflow, sizeof select_underflow)
      && body("select bad cond", 0, select_bad_cond, sizeof select_bad_cond)
      && body("select bad val", 0, select_bad_val, sizeof select_bad_val)
      && body("10-byte overlong zero", 0, ten_byte_zero, sizeof ten_byte_zero)
      && body("10-byte zero divisor", 0, ten_byte_zero_div, sizeof ten_byte_zero_div)
      && body("neg overlong 0xc0 0x7f", 0, neg_overlong1, sizeof neg_overlong1)
      && body("neg overlong 0xff 0x7f", 0, neg_overlong2, sizeof neg_overlong2);
}

/* A well-formed last return cannot justify dropping a preceding
   unsupported statement, even if the remaining bytes would pass. */
static int encoder_contract(void) {
  static const IrStmtKind refused[] = {
    IR_STMT_ALLOC, IR_STMT_SWITCH, IR_STMT_REPEAT, IR_STMT_WHILE,
    (IrStmtKind)255u
  };
  IrExpr literal = {.kind = IR_EXPR_CONST, .value = UINT64_MAX};
  IrExpr p0 = {.kind = IR_EXPR_LOCAL, .local = 0};
  IrExpr p1 = {.kind = IR_EXPR_LOCAL, .local = 1};
  IrExpr carry_expr = {.kind = IR_EXPR_BINARY, .op = IR_OP_ADD_CARRY, .left = &p0, .right = &p1};
  IrStmt first = {.kind = IR_STMT_SET, .local = 0, .expr = &literal};
  IrStmt last = {.kind = IR_STMT_RETURN, .expr = &literal};
  const IrStmt *items[] = {&first, &last};
  IrFunc fn = {.name = "scalar", .result = IR_SCALAR_NAT,
               .local_count = 1, .body = {items, 2}};
  IrProgram program = {&fn, 1};
  WasmModule image = {0};
  FILE *out, *err;
  size_t k;
  if (!target_encode(&program, &image))
    return 0;
  target_release(&image);
  /* Exercise IR_OP_ADD_CARRY encoding and certification. */
  {
    IrScalar params[2] = {IR_SCALAR_NAT, IR_SCALAR_NAT};
    IrStmt set_c = {.kind = IR_STMT_SET, .local = 2, .expr = &carry_expr};
    IrExpr r2 = {.kind = IR_EXPR_LOCAL, .local = 2};
    IrStmt ret_c = {.kind = IR_STMT_RETURN, .expr = &r2};
    const IrStmt *citems[] = {&set_c, &ret_c};
    IrFunc cfn = {.name = "carryTest", .params = params, .param_count = 2,
                  .result = IR_SCALAR_FLAG, .local_count = 3, .body = {citems, 2}};
    IrProgram cprog = {&cfn, 1};
    if (!target_encode(&cprog, &image))
      return 0;
    target_release(&image);
  }
  /* Exercise target_write on valid and refused IrPrograms. */
  out = tmpfile();
  err = tmpfile();
  if (out == NULL || err == NULL) {
    if (out != NULL) fclose(out);
    if (err != NULL) fclose(err);
    return 0;
  }
  if (!target_write(&program, out, err)) {
    fclose(out);
    fclose(err);
    return 0;
  }
  for (k = 0; k < sizeof refused / sizeof refused[0]; k++) {
    first.kind = refused[k];
    if (target_encode(&program, &image)) {
      target_release(&image);
      fclose(out);
      fclose(err);
      fprintf(stderr, "writer accepted unsupported statement %u\n", (unsigned)first.kind);
      return 0;
    }
  }
  if (target_write(&program, out, err)) {
    fclose(out);
    fclose(err);
    return 0;
  }
  fclose(out);
  fclose(err);
  first.kind = IR_STMT_SET;
  fn.heap_words = 1;
  if (target_encode(&program, &image)) {
    target_release(&image);
    return 0;
  }
  return 1;
}

int main(void) {
  if (!experiments() || !raw_modules() || !control_and_leb_cases() ||
      !limits(0u) || !limits(1u) || !provenance() || !encoder_contract())
    return 1;
  puts("Wasm scanner cases passed");
  return 0;
}
