/* The repair-lang command line.
   Exit 0: ok. Exit 1: the program is refused. Exit 2: usage or IO. */
#include <stdio.h>
#include <string.h>

#include "guest.h"
#include "driver.h"
#include "mcp.h"
#include "store.h"

typedef enum {
  CMD_CHECK,
  CMD_JSON,
  CMD_FMT,
  CMD_FMT_CHECK,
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
  {"fmt", CMD_FMT},
  {"eval", CMD_EVAL},
  {"ir", CMD_IR},
  {"abi", CMD_ABI},
  {"build", CMD_BUILD},
};

static int usage(FILE *err) {
  fputs("usage: langc check [--json] PROG\n"
        "       langc fmt [--check] PROG\n"
        "       langc mcp\n"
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
  if (argc < 3 || !find_command(argv[1], &opt->command) || !argv[2][0]) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  opt->prog_path = argv[2];
  switch (opt->command) {
    case CMD_CHECK:
    case CMD_FMT: {
      int check = opt->command == CMD_CHECK;
      if (!strcmp(argv[2], check ? "--json" : "--check")) {
        if (argc != 4 || !argv[3][0] || !strncmp(argv[3], "--", 2))
          return diag_fail(diag, "USAGE", NULL, "expected one program path after %s", argv[2]);
        opt->command = check ? CMD_JSON : CMD_FMT_CHECK;
        opt->prog_path = argv[3];
        return 1;
      }
      if (!strncmp(argv[2], "--", 2) || argc != 3)
        return diag_fail(diag, "USAGE", NULL, "expected an optional flag and one program path");
      return 1;
    }
    case CMD_JSON:
    case CMD_FMT_CHECK:
      return diag_fail(diag, "USAGE", NULL, "unexpected command");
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

/* Each successful call owns one certified module. Refusals retain the
   parser and checker prefixes for the progress report. */
int compile_guest(Guest *g, Arena *arena, Diag *diag, const char *source,
                  const char *text, size_t len) {
  memset(g, 0, sizeof *g);
  if (len > SOURCE_MAX_BYTES)
    return diag_fail(diag, "IO_SIZE", NULL, "source exceeds %zu bytes", SOURCE_MAX_BYTES);
  if (text == NULL && len > 0)
    return diag_fail(diag, "IO", NULL, "%s: null source buffer", source);
  if (!front_load(arena, source, text, len, &g->decls, diag) ||
      !check_program(arena, &g->decls, &g->machine, diag) ||
      !lower_program(&g->machine, &g->program)) return 0;
  int oom = 0;
  if (!target_encode_checked(&g->program, &g->image, &oom)) {
    if (oom) {
      diag->host_oom = 1;
      return diag_fail(diag, "OOM", NULL, "no memory for Wasm module");
    }
    return diag_fail(diag, "REFUSE_WASM", NULL, "module outside the certified scalar profile");
  }
  return 1;
}

static int run_target(const Options *opt, Guest *g, Diag *diag,
                      const char *text, size_t len, FILE *out, FILE *err) {
  size_t i;
  int status = 0;
  switch (opt->command) {
    case CMD_IR:
      if (!ir_print(&g->program, out)) status = 2;
      break;
    case CMD_ABI:
      for (i = 0; i < g->program.func_count && status == 0; i++) {
        if (!target_abi_line(&g->program.funcs[i], out)) {
          diag_fail(diag, "IO", NULL, "cannot write ABI");
          status = 2;
        }
      }
      break;
    case CMD_CHECK:
      status = fputs("ok\n", out) == EOF ? 2 : 0;
      break;
    case CMD_JSON:
      break; /* Report both accepted and refused inputs in run(). */
    case CMD_FMT:
    case CMD_FMT_CHECK:
      target_release(&g->image);
      status = format_guest(g, diag, text, len, opt->command == CMD_FMT_CHECK, out);
      break;
    case CMD_EVAL:
      status = eval_command(&g->machine, opt->entry, opt->args, opt->arg_count, out, err);
      break;
    case CMD_BUILD:
      status = write_build(opt, &g->image, diag);
      break;
  }
  return status;
}

static int run(const Options *opt, const char *text, size_t len, Diag *diag, FILE *out, FILE *err) {
  Arena arena;
  Guest g = {0};
  int status = 0;
  arena_init(&arena, GUEST_ARENA_BYTES);
  if (opt->prog_path) {
    char *file = NULL;
    if (!read_source(&arena, opt->prog_path, &file, &len, diag)) {
      if (arena.host_oom) diag->host_oom = 1;
      status = 2;
    }
    text = file;
  }
  if (!status) {
    const char *name = opt->prog_path ? opt->prog_path : "input";
    if (!compile_guest(&g, &arena, diag, name, text, len)) {
      if (arena.host_oom) diag->host_oom = 1;
      status = (diag->host_oom || len > SOURCE_MAX_BYTES ||
                (diag->set && diag->code &&
                 (!strcmp(diag->code, "IO") || !strcmp(diag->code, "IO_SIZE")))) ? 2 : 1;
      if (!diag->set) diag_fail(diag, "REFUSE", NULL, "guest check failed");
    } else {
      status = run_target(opt, &g, diag, text, len, out, err);
      target_release(&g.image);
    }
  }
  if (opt->command == CMD_JSON) status = guest_report(&g, diag, status, out);
  if (fflush(out) || ferror(out)) status = 2;
  if (status == 2 && !diag->set) diag_fail(diag, "IO", NULL, "output failed");
  arena_release(&arena);
  return status;
}

int langc_source(SourceOperation op, const char *text, size_t len, FILE *out, Diag *diag) {
  Options opt = {0};
  diag_init(diag);
  switch (op) {
    case SOURCE_CHECK: opt.command = CMD_CHECK; break;
    case SOURCE_JSON: opt.command = CMD_JSON; break;
    case SOURCE_FORMAT: opt.command = CMD_FMT; break;
  }
  return run(&opt, text, len, diag, out, NULL);
}

int langc_run(int argc, char **argv, FILE *out, FILE *err) {
  if (argc == 2 && !strcmp(argv[1], "mcp")) return mcp_serve(stdin, out);
  if (argc >= 2 && strcmp(argv[1], "--db") == 0)
    return store_command(argc - 2, argv + 2, out, err);
  Diag diag;
  diag_init(&diag);
  Options opt;
  if (!parse_options(argc, argv, &opt, &diag)) {
    if (argc >= 3 && !strcmp(argv[1], "check") && !strcmp(argv[2], "--json")) {
      Guest empty = {0};
      guest_report(&empty, &diag, 2, out);
      (void)fflush(out);
    }
    diag_print(&diag, err);
    return usage(err);
  }
  int status = run(&opt, NULL, 0, &diag, out, err);
  if (status != 0 && diag.set) diag_print(&diag, err);
  return status;
}
