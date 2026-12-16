/* The repair-lang command line.
   Exit 0: ok. Exit 1: the program is refused. Exit 2: usage or IO. */
#include <stdio.h>
#include <string.h>

#include "front/check.h"
#include "front/front.h"
#include "front/lower.h"
#include "target.h"
#include "driver.h"
#include "store.h"

#define ARENA_LIMIT_BYTES ((size_t)1 << 30)

typedef enum {
  CMD_CHECK,
  CMD_EVAL,
  CMD_IR,
  CMD_ABI,
  CMD_BUILD
} Command;

typedef struct {
  Command command;
  const char *prog_path;
  const char *entry;
  char **args;
  int arg_count;
  const char *out_path;
  int runtime;
} Options;

static const struct {
  const char *word;
  Command command;
} COMMANDS[] = {
  {"check", CMD_CHECK},
  {"eval", CMD_EVAL},
  {"ir", CMD_IR},
  {"abi", CMD_ABI},
  {"build", CMD_BUILD},
};

static int usage(FILE *err) {
  fputs("usage: langc check PROG\n"
        "       langc eval PROG NAME [ARGS...]\n"
        "       langc ir PROG\n"
        "       langc abi PROG\n"
        "       langc build PROG -o OUT [--runtime]\n"
        "       langc --db DB update|rename|query|verify|snapshot ...\n", err);
  return 2;
}

static int find_command(const char *word, Command *out) {
  for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
    if (strcmp(COMMANDS[i].word, word) == 0) {
      *out = COMMANDS[i].command;
      return 1;
    }
  }
  return 0;
}

static int parse_build_options(int argc, char **argv, Options *opt, Diag *diag) {
  for (int i = 3; i < argc; i++) {
    if (strcmp(argv[i], "-o") == 0) {
      if (opt->out_path != NULL) {
        return diag_fail(diag, "USAGE", NULL, "duplicate -o option");
      }
      if (i + 1 >= argc || argv[i + 1][0] == '\0' ||
          strcmp(argv[i + 1], "-o") == 0 || strcmp(argv[i + 1], "--runtime") == 0) {
        return diag_fail(diag, "USAGE", NULL, "-o needs an output path");
      }
      opt->out_path = argv[++i];
    } else if (strcmp(argv[i], "--runtime") == 0) {
      opt->runtime = 1;
    } else {
      return diag_fail(diag, "USAGE", NULL, "unknown build argument '%s'", argv[i]);
    }
  }
  return opt->out_path != NULL ? 1 : diag_fail(diag, "USAGE", NULL, "build needs -o OUT");
}

static int parse_options(int argc, char **argv, Options *opt, Diag *diag) {
  memset(opt, 0, sizeof *opt);
  if (argc < 3 || !find_command(argv[1], &opt->command)) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  opt->prog_path = argv[2];
  switch (opt->command) {
    case CMD_CHECK:
    case CMD_IR:
    case CMD_ABI:
      return argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
    case CMD_EVAL:
      if (argc < 4) return diag_fail(diag, "USAGE", NULL, "eval needs a definition name");
      opt->entry = argv[3];
      opt->args = argv + 4;
      opt->arg_count = argc - 4;
      return 1;
    case CMD_BUILD:
      return parse_build_options(argc, argv, opt, diag);
  }
  return 0;
}

int read_source(Arena *arena, const char *path, char **out, size_t *len, Diag *diag) {
  FILE *file = fopen(path, "rb");
  if (file == NULL) return diag_fail(diag, "IO", NULL, "cannot open %s", path);
  char *buf = arena_alloc(arena, SOURCE_MAX_BYTES + 1);
  size_t count = buf == NULL ? 0 : fread(buf, 1, SOURCE_MAX_BYTES + 1, file);
  int read_error = ferror(file);
  if (fclose(file) != 0) read_error = 1;
  if (buf == NULL) return diag_fail(diag, "OOM", NULL, "no memory for %s", path);
  if (read_error) return diag_fail(diag, "IO", NULL, "cannot read %s", path);
  if (count > SOURCE_MAX_BYTES) return diag_fail(diag, "IO_SIZE", NULL, "%s is larger than %zu bytes", path, SOURCE_MAX_BYTES);
  *out = buf;
  *len = count;
  return 1;
}

/* Delay opening the destination until the exact bytes have passed
   verification. A checker or target refusal preserves the destination. */
static int write_build(const Options *opt, const WasmModule *image, Diag *diag) {
  FILE *out = fopen(opt->out_path, "wb");
  int ok;
  if (out == NULL) {
    diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path);
    return 2;
  }
  ok = fwrite(image->bytes, 1, image->size, out) == image->size && !ferror(out);
  if (fclose(out) != 0 || !ok) {
    diag_fail(diag, "IO", NULL, "could not finish '%s'", opt->out_path);
    return 2;
  }
  return 0;
}

/* A scalar entry must pass the same static checks in every command. */
static int run_target(const Options *opt, Machine *machine, Diag *diag, FILE *out, FILE *err) {
  IrProgram prog;
  WasmModule image;
  size_t i;
  int status = 0;
  if (!lower_program(machine, &prog)) return 1;
  if (!target_encode(&prog, &image)) {
    diag_fail(diag, "REFUSE_WASM", NULL, "module outside the certified scalar profile");
    return 1;
  }
  switch (opt->command) {
    case CMD_IR:
      if (!ir_print(&prog, out)) status = 2;
      break;
    case CMD_ABI:
      for (i = 0; i < prog.func_count && status == 0; i++) {
        if (!target_abi_line(&prog.funcs[i], out)) {
          diag_fail(diag, "IO", NULL, "cannot write ABI");
          status = 2;
        }
      }
      break;
    case CMD_CHECK:
      status = fputs("ok\n", out) == EOF ? 2 : 0;
      break;
    case CMD_EVAL:
      status = eval_command(machine, opt->entry, opt->args, opt->arg_count, out, err);
      break;
    case CMD_BUILD:
      status = write_build(opt, &image, diag);
      break;
  }
  target_release(&image);
  if (status == 0 && fflush(out) != 0) status = 2;
  if (status == 2 && !diag->set) diag_fail(diag, "IO", NULL, "output failed");
  return status;
}

static int run(const Options *opt, Arena *arena, Diag *diag, FILE *out, FILE *err) {
  char *text = NULL;
  size_t len = 0;
  if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  DeclList decls;
  if (!front_load(arena, opt->prog_path, text, len, &decls, diag)) return 1;
  Machine machine;
  if (!check_program(arena, &decls, &machine, diag)) return 1;
  return run_target(opt, &machine, diag, out, err);
}

int langc_run(int argc, char **argv, FILE *out, FILE *err) {
  if (argc >= 2 && strcmp(argv[1], "--db") == 0)
    return store_command(argc - 2, argv + 2, out, err);
  Diag diag;
  diag_init(&diag);
  Options opt;
  if (!parse_options(argc, argv, &opt, &diag)) {
    diag_print(&diag, err);
    return usage(err);
  }
  Arena arena;
  arena_init(&arena, ARENA_LIMIT_BYTES);
  int status = run(&opt, &arena, &diag, out, err);
  arena_release(&arena);
  if (status != 0 && diag.set) diag_print(&diag, err);
  return status;
}
