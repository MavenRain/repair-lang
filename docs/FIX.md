# The fix command

The `fix` command reads a git repository, a revision and the text of an issue. It writes a unified diff.

## 1. What the command does

1. The command ranks the source files for the issue and writes a request.
2. A model reads the request and proposes edits as text.
3. The tools bind each edit to the source. They refuse an edit that does not agree with the source.
4. The tools apply the edits in a private clone. They do not change your repository.
5. Your gates run on the unpatched source and on the patched source. A gate is a command that you select.

Only step 2 uses a model. An answer from a model is never evidence.

A gate shows only what the gate checks. A gate that compiles the source does not show that the issue is solved.
The command does not prove that a patch is correct. Read each patch before you use it.

## 2. Use

You need `git`, `make` and a build of errand-lang's `langc` with the 2 GiB run arena (commit `06a93e2` or later). The S7 compiler in [PIN](../PIN) can check the driver but runs out of memory when it starts the driver.

Build the three tools with this command.

```
make fix-tools M1_VENDOR=VENDOR
```

`VENDOR` is the directory of the parser sources. The tools go to the directory `build`.
Run `make check-fix M1_VENDOR=VENDOR` to test the tools and the driver. Set `FIX_LANGC` to select the Errand compiler for the suite, including its gates. To keep the default test directory, set `FIX_E2E_WORK` to a fresh absolute path.

All paths are absolute. Run one of these entries from the top directory of this repository:

```
langc run fix/run.lang start TOOLS REPO REV ISSUE OUT GATES LIMIT
langc run fix/run.lang ask OUT K MODEL [ARG...]
langc run fix/run.lang take OUT K
langc run fix/run.lang solve TOOLS REPO REV ISSUE OUT GATES LIMIT MODEL [ARG...]
langc run fix/run.lang replay OUT NEW
```

| Entry | Work |
| --- | --- |
| `start` | Makes the output directory and writes the first request. |
| `ask` | Sends the request of round `K` to the model and saves the answer. |
| `take` | Checks the answer of round `K`, applies it and runs the gates. |
| `solve` | Does `start`, and then `ask` and `take` for each round. |
| `replay` | Runs the saved answers again in `NEW`. It compares each round's plan, gate verdicts and exit code, then the final patch if there is one. A missing completion marker counts as a difference. |

| Argument | Meaning |
| --- | --- |
| `TOOLS` | The directory of the three tools. |
| `REPO`, `REV` | The git repository, and the revision to repair, for example `HEAD`. |
| `ISSUE` | A file with the text of the issue. |
| `OUT`, `NEW` | The output directory. For `start`, `solve` and `replay`, it must not exist. |
| `GATES` | The gates file, or `-` for no gates. |
| `LIMIT` | The largest size of a request in bytes, from 1 to 1048576. The demo uses 60000. |
| `K` | The number of the round. The first round is 1. |

### The model program

`MODEL [ARG...]` is a command. For each round, the driver starts it one time.

- The command gets the request on standard input. There is no argument with the name of a file.
- The command writes the answer on standard output and exits with 0.
- The command has 1200 s. The answer has at most 1 MiB.
- An empty answer, a different exit code, a signal or the time limit ends the entry with exit 2.
- Each round can be a new conversation. The request holds all that the model needs.

You can also use files. Read `OUT/K/request.txt`, save the answer as `OUT/K/answer.txt`, and then run `take`.
`ask` does not replace an answer that exists.

### First run

This example uses `/bin/cat` in place of a model. It prints a saved answer. Copy the directory `test/fix/demo/crate` to `WORK/repo` and make a commit there. Then run:

```
langc run fix/run.lang solve TOOLS WORK/repo HEAD ROOT/test/fix/demo/issue.txt WORK/out - 60000 /bin/cat ROOT/test/fix/demo/answers/good.txt
```

`ROOT` is the top directory of this repository. The exit code is 4, because no gate ran. The patch is in `WORK/out/unverified.diff`.

Now write this row in `WORK/gates.txt`. Use `WORK/gates.txt` in place of `-` and a new output directory:

```
present 60 /bin/test -f src/lib.rs
```

The exit code is 0 and the patch is in `patch.diff`. But this gate only looks for a file. It says nothing about the issue.

### Exit codes

| Code | Meaning |
| --- | --- |
| 0 | `OUT/patch.diff` is written. For `ask`, the answer is saved. For `replay`, the two runs are equal. |
| 1 | The rounds are used up and there is no patch. For `replay`, the two runs are different. |
| 2 | Bad use, or a tool failure. |
| 3 | The next request is written and waits for an answer. |
| 4 | Only `OUT/unverified.diff` is written. Section 5 gives the causes. |

## 3. The gates file

Each row is one gate:

```
NAME SECONDS [fail=CODES] CMD [ARG...]
```

- `NAME` is the name of the gate. Two gates cannot have the same name. A name has no `/` and does not start with `.`.
- `SECONDS` is the time limit, from 1 to 14400.
- `CODES` are the exit codes that mean "the source fails". Each code is from 1 to 255. Put commas between them.
- Without `fail=`, the codes are 1 and 101.
- A gate runs in the top directory of a clone. `{tree}` in an argument is the path of this clone. `{out}` is the path of `OUT`.
- If an argument contains a space, use tabs between all fields. A row without a tab is split at spaces.
- An empty row and a row that starts with `#` have no effect.
- A file has at most 8 gates. If one row is wrong, `start` ends with exit 2.

`cargo` exits with 101 when a build or a test fails, so the usual codes are correct. `make` exits with 2 when a recipe fails:

```
build 900 /usr/bin/env cargo check --offline
test 900 /usr/bin/env cargo test --offline
check 900 fail=2 /usr/bin/make check
```

A gate that runs zero tests passes. Make sure that your gate runs the tests that you expect.

One run of a gate has one of three results:

- **pass**: exit 0.
- **fail**: an exit code of `CODES`.
- **none**: a different exit code, a signal, no start, the time limit, or more than 16 MiB of output.

The two runs of a gate give one row:

| Unpatched | Patched | Row |
| --- | --- | --- |
| pass | pass | kept |
| fail | pass | fixed |
| pass | fail | broken |
| fail | fail | unresolved |
| none | each result, or the reverse | unresolved |

`start` does not run a gate. The gates run on the unpatched source in the first `take` whose edits apply.
Later rounds use these results again. But if one of these results is none, all gates run again on the unpatched source in each later round.

If you use a wrapper for a gate, let the wrapper exit with a code that is not 0 and not in `CODES` when it stops the command. An example is 75.

## 4. The files of OUT

| File | Contents |
| --- | --- |
| `base`, `gate-base` | The clone at the revision `REV`, and the clone for the gates on the unpatched source. |
| `issue.txt`, `gates.txt` | Copies of the issue and of the gates file. |
| `paths.txt`, `submodules.txt` | The tracked paths and the submodules of the revision. |
| `rank.txt` | The definitions of the source, with the best match for the issue first. |
| `run.txt` | The facts of the run: the tools, the revision, the gates file, `LIMIT`, the repository, the number of rounds, and the stamp of the gate rows. |
| `gates-base.txt`, `gate-base-NAME.txt` | The result and the output of each gate on the unpatched source. |
| `K/request.txt`, `K/answer.txt` | The request and the answer of round `K`. |
| `K/grants.txt` | The lines and the texts that the model asked for, up to round `K`. |
| `K/feedback.txt` | The text about earlier rounds that goes into the request of round `K`. |
| `K/kept.txt`, `K/notes.txt` | The newest text about edits, and the newest `PLAN` lines. |
| `K/plan.txt` | The result of the check of the answer. |
| `K/tree`, `K/again` | The clone in which the edits are applied, and a second clone with the same patch for the gates. |
| `K/patch.diff` | The patch of round `K`. It is not a result of the run. |
| `K/gate-NAME.txt`, `K/verdicts.txt` | The output of each gate on the patched source, and the row of each gate. |
| `K/taken.txt` | The driver writes the exit code here last. Only exit 3 permits another round. |
| `evidence.txt` | The base revision, hashes of the issue, each request and answer, the final plan and patch, the resulting tree ID and the gate table. The rows `origin model` and `requirement unresolved` record that no tool checked that the patch does what the issue asks. |
| `patch.diff`, `unverified.diff` | The patch. A run has at most one of these files. |

### What a model can ask for

An answer with a patch has `EDIT`, `CREATE` and `WHY` lines. The request explains the form. The directory `test/fix/demo/answers` has examples.
An answer without edits can ask for more source:

```
PLAN The parser drops the last field. Find its callers.
READ src/parse.rs:120-260
FIND parse_field(
```

`READ` asks for a range of lines, or for the file if the line has no range. `FIND` looks for lines that contain the exact text. If the request omits lines or matches, ask for a narrower range or a more specific text. A `PLAN` line is a note for the next round.

## 5. Rules that refuse or lower a result

The exit code is 0 only if each row of the last round is `kept` or `fixed` and no case of this table applies to that round.

| Case | Result |
| --- | --- |
| The run has no gate, or a row is unresolved and no row is broken. | Exit 4. |
| A row is broken. | A new request with the last part of the gate output. |
| The patch changes a file that a gate runs (own script rule). | Exit 4. `evidence.txt` names the gate and the file. |
| The patch changes or removes an existing test (test rule). | Exit 4. The driver names the test files. A new test is permitted. |
| A gate changes a file of the patch and then passes. | The row is unresolved. Use the check mode of a formatter, not the write mode. |
| A gate changes the saved inputs, round records or patch and evidence files in `OUT`. | The driver restores the saved contents and removes newly created results. `take` ends with exit 2 and the round stays incomplete. This check excludes gate logs and scratch files. |
| One edit of an answer is refused. | No edit of the answer is applied. The next request gives the reason. |
| The saved gate rows do not agree with their stamp in `run.txt`. | Exit 2. |
| An older driver without this stamp made `OUT`. | The driver refuses `OUT`. Start a new run. |

**CI and build files.** An answer cannot edit or create these files: a path with a part `.git`, `.cargo`, `.config` or `.github`; `build.rs`, `Cargo.toml`, `Cargo.lock`, `rust-toolchain`, `rust-toolchain.toml`, `Makefile` and `.gitmodules`; and each file with a name that ends in `.sh`. Thus the command cannot repair an issue that needs such a change.

**Secret files.** A path with a part `.env`, `id_rsa` or `id_ed25519`, a part that starts with `.env.`, or a part that ends in `.pem` is left out of each clone. The model does not see these files. The gates run without them, and the driver names them at the end.

## 6. Safety

- A gate runs code that the model wrote, with your rights. Use a sandbox without network access and without secrets.
- This code can write each file of `OUT`. It can also read a left out file from the objects of the clone. Only a sandbox prevents that.
- Use one target directory for each run. Two runs must not use the same target directory at the same time.
- Give the command of a gate an inner time limit that is lower than `SECONDS`. At the time limit, the driver stops only the process group of the command. A process in a different group continues.
- The driver has no memory limit for a gate. Set the limit in the command of the gate.
- The request holds parts of your source. It goes to the model that you select.

## 7. Limits

- A run has at most 12 rounds. One answer can edit or create up to 64 files and use up to 200 `SEARCH` blocks in total.
- An answer has at most 12 `READ` lines and at most 20 `FIND` lines. A `FIND` text has 3 to 200 bytes. The request shows at most 40 places for one text.
- An answer keeps at most 60 `PLAN` lines and 8000 bytes. Lines that do not fit are left out.
- `READ`, `FIND` and an edit use only files of at most 1 MiB. The list of tracked paths has at most 16 MiB. A `SOURCE` section needs UTF-8 text with LF or CRLF line endings. Files with a zero byte, invalid UTF-8 or a bare carriage return cannot be shown as source.
- The instructions, the issue and the feedback must fit in `LIMIT`. If they do not fit, the command writes no request. It gives the number of bytes that they need and ends with exit 2.
- The demo needs a `LIMIT` of at least 6583. At 6583, the first request shows no source. At 10000, it shows all eight ranked definitions.
- If `start` refuses `LIMIT`, `OUT` stays. Use a new directory for the next `start`.

## 8. Known gaps

These problems are known and not repaired:

- **Letter case of secret names.** The driver leaves out only the exact names of section 5. The tools also refuse these names in other letter case. Thus a tracked file with a name such as `.Env` stays in the clone, and a gate can read it.
- **Line ends and attributes.** If a tracked file is not normalized for `.gitattributes`, the clean check can refuse the clone. The message then blames a gate or a person.
- **Shallow repository.** In a shallow `REPO`, a revision that is on no branch or tag can be absent from the clone. `start` then ends with exit 2 and leaves `OUT` behind.
- **Data with numbers and bars.** `CREATE` of a file with rows such as `1|alice` is refused. The tools read the numbers as copied line numbers.

If a gate makes a left out file again, the driver must not restore the real file. This repair has a law but no reproduced case.

The own script rule misses some files:

- A script that a script calls, a build file, a symbolic link, and a directory or a module that an interpreter gets.
- A file that a variable names, for example `BASH_ENV=./check` or `$t`, and a name that comes from the output of a command.
- A program that starts a command and is not in the list of the driver, a set such as `{check,x}`, and `timeout infinity ./check`.

The own script rule counts too much in some rows, so a good patch can get exit 4. In a shell row, each word counts. `cd src && cat lib.rs` counts `src/lib.rs`, and a `*` alone counts each file. An option of a program that starts a command makes all words of the row count.

The answer check has these gaps:

- A new path with a space, a quote, a backtick or a character that is not ASCII is refused.
- In a file with mixed line ends, a `SEARCH` part can fail to find its lines.
- Some copied line numbers in a `REPLACE` part are accepted. Look for them when you read the patch.

The test rule does not see each change to an existing test. Look for these changes when you read the patch: a `mod` item with a `path` attribute, a file that is declared in an inline `mod` of its parent, an indented doc test, a `doc` attribute with a text, a new `cfg` attribute on the item that holds a doc test, and an attribute on an `impl`, `trait` or `extern` block.

## 9. State of the evidence

On the demo crate, the command gives a checked patch.

We used the command on 14 issues of telcoin-network, a public Rust repository. Each patch compiles. For 13 patches, we ran the library tests of the changed packages: each test that failed with the patch passed when it ran alone, or also failed without the patch. These issues were used to develop the command, and tests that pass do not show that an issue is solved. Thus these results are not a success rate.
