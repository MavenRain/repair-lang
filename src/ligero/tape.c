/* The private recorder interprets the tool records and builds the gates.
   Check the closed tape grammar again before binding an index. */
#include "ligero/tape.h"
#include "front/front.h"
#include <string.h>

static int text_is(View v, const char *name) {
  return v.n == strlen(name) && !memcmp(v.p, name, v.n);
}

int lg_item(View *tape, const char *name, View *item) {
  View tag;
  return next_note(tape, &tag, item) && text_is(tag, name);
}

static int source(View *tape, const char *name, View *v) {
  return lg_item(tape, name, v) && v->n && v->n <= SOURCE_MAX_BYTES &&
         !memchr(v->p, 0, v->n);
}

static int identity(Hasher *h, const Hash *want, const char *tag,
                    const View *input, size_t n) {
  Hash got;
  return digest(h, tag, input, n, &got) && !memcmp(got.b, want->b, PIN_SIZE);
}

static int scalar_call(View *tape, View guest, const Claim *claim, Hasher *h) {
  View laws[2], code, entry, frame;
  WasmCall call;
  laws[0] = guest;
  if (claim->verdict != RETURNED || !source(tape, "scalar domain", laws+1) ||
      !lg_item(tape, "scalar Wasm", &code) || !lg_item(tape, "entry", &entry) ||
      !lg_item(tape, "arguments and return", &frame) || !frame.n || frame.n%8 ||
      frame.n > 8u*(WASM_PARAMS_MAX+1u)) return 0;
  call = (WasmCall){entry.p, entry.n, (uint32_t)(frame.n/8-1)};
  return wasm_certify_call(code.p, code.n, call) &&
         identity(h, claim->field+LIBRARY, "closed domain", laws+1, 1) &&
         identity(h, claim->field+ARTIFACTS, "scalar Wasm", &code, 1) &&
         identity(h, claim->field+LAWS, "checked scalar declarations", laws, 2);
}

/* The role reader decodes the image independently of the arithmetic
   compiler. Never truncate the high words of a standalone frame. */
int lg_call(View *tape, const View *images, Role role, LgCall *out) {
  const RoleSpec *spec = role_spec(role);
  View frame;
  WasmBounds bounds;
  unsigned i;
  uint64_t result;
  if (!spec || spec->fields > ROLE_FIELDS || !lg_item(tape, spec->name, &frame) ||
      frame.n != (spec->fields+1u)*8u) return 0;
  for (i = 0; i <= spec->fields; ++i) {
    const unsigned char *p = frame.p+8*i;
    out->word[i] = get32(p) | ((uint64_t)get32(p+4) << 32);
  }
  out->answer = out->word[spec->fields];
  return role_eval(role, images[role].p, images[role].n, out->word, spec->fields,
                   &result, &bounds) && result == out->answer && result < ROLE_CODES;
}

/* The bundle commits all three modules. Scan the uncalled ones too.
   The scanner visits both branches for every frame. The dummy reply
   has no bearing on the recorded result. */
static int other_images(const View *images, Role used) {
  const uint64_t empty[ROLE_FIELDS] = {0};
  unsigned i;
  for (i = 0; i < ROLE_COUNT; ++i) {
    Role role = (Role)i;
    const RoleSpec *spec = role_spec(role);
    WasmBounds bounds;
    uint64_t ignored;
    if (role == used) continue;
    if (!spec || !role_eval(role, images[i].p, images[i].n, empty,
                            spec->fields, &ignored, &bounds)) return 0;
  }
  return 1;
}

static int single(View *tape, const View *images, Verdict verdict) {
  unsigned i;
  for (i = 0; i < ROLE_COUNT; ++i) {
    LgCall call;
    View rest = *tape;
    if (lg_call(&rest, images, (Role)i, &call)) {
      *tape = rest;
      return verdict == (call.answer < 6 ? PICKED : (Verdict)(call.answer-4)) &&
             other_images(images, (Role)i);
    }
  }
  return 0;
}

typedef enum { SCALAR_TAPE, ROLE_TAPE, SEARCH_TAPE, UNKNOWN_TAPE } TapeForm;

static TapeForm form_of(View kind) {
  if (text_is(kind, "scalar")) return SCALAR_TAPE;
  if (text_is(kind, "role")) return ROLE_TAPE;
  if (text_is(kind, "search")) return SEARCH_TAPE;
  return UNKNOWN_TAPE;
}

static int roles(View *tape, View guest, TapeForm form, const Claim *claim, Hasher *h) {
  View images[ROLE_COUNT+1], laws[4];
  Hash checked;
  laws[0] = guest;
  if (!lg_item(tape, "search.wasm", images+ROLE_SEARCH) ||
      !lg_item(tape, "apply_check.wasm", images+ROLE_APPLY) ||
      !lg_item(tape, "replay.wasm", images+ROLE_REPLAY) ||
      !source(tape, "verify.lang", images+ROLE_COUNT) ||
      !source(tape, "shared domain", laws+2) ||
      !source(tape, "compiler obligations", laws+3) ||
      !source(tape, "trace laws", laws+1) ||
      !identity(h, claim->field+LIBRARY, "shared", laws+2, 1) ||
      !identity(h, claim->field+ARTIFACTS, "roles and Errand", images, ROLE_COUNT+1) ||
      !digest(h, "checked role laws", laws, 4, &checked)) return 0;
  if (form == ROLE_TAPE)
    return !memcmp(checked.b, claim->field[LAWS].b, PIN_SIZE) &&
           single(tape, images, claim->verdict);
  return form == SEARCH_TAPE && claim->verdict == REPLAYED &&
         lg_search(tape, images, h, checked, claim->field+LAWS);
}

static int complete_body(View *tape, View guest, TapeForm form,
                         const Claim *claim, Hasher *h) {
  switch (form) {
    case SCALAR_TAPE: return scalar_call(tape, guest, claim, h);
    case ROLE_TAPE:
    case SEARCH_TAPE: return roles(tape, guest, form, claim, h);
    case UNKNOWN_TAPE: return 0;
  }
  return 0;
}

int lg_supported(const Trace *t) {
  Hasher h = {0};
  View tape, guest, kind;
  int ok;
  if (!t || !t->tape.p || !t->tape.n || t->tape.n > TAPE_LIMIT) return 0;
  tape = (View){t->tape.p, t->tape.n};
  ok = source(&tape, "guest", &guest) && lg_item(&tape, "kind", &kind) &&
       hash_init(&h, SHA2_512) && identity(&h, t->claim.field+GUEST, "guest", &guest, 1) &&
       complete_body(&tape, guest, form_of(kind), &t->claim, &h) && !tape.n;
  hash_clear(&h);
  return ok;
}
