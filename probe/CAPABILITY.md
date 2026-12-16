# S1 host, interval and store probes

TinyCC built the arithmetic kit and SQLite. The kit emitted valid
Wasm and still trapped on overflow. The chosen kernel needs changes
to Errand's interval, and portable copies of the store need an
explicit snapshot. Sections 11 and 12 give the checks behind those
decisions.

S1 ran on 2026-12-15 on AArch64 Darwin. TinyCC 0.9.28rc, revision
`2026-09-04 mob@0fb54300`, built a fresh driver from the S0 kit at
`dd751bdf96dee9d5a12d29e213c4d952bc6ee2e7`. WABT 1.0.39 inspected
and validated the module. Node v23.10.0 ran its exports.

The separate S1 evidence bundle contains the commands and hashes in
`s1/C-PROBES.md` and the probe sources and logs in `s1/c-probes/`.
The kit commands in section 1 can run directly from this repository.
Other work ran concurrently. Wall times include contention and guard
overhead.

The checked Errand `suite.lang` runs the command matrix in order. Its
source records every command and expected status. Build it with the
Errand checkout's `build/langc build suite.lang main -o suite`, then run
that executable below the existing `probe/guard.py`. Use `runner.lang`
to repeat one command. Both scripts were checked in guest mode, without
`--kit`. Each child has a 30-second guard, a 3072 MiB resident limit,
and two 64 KiB output caps. The outer suite has a 120-second guard.
The separate TinyCC builds used 120-second guards and the same memory
limit. The original 38-case matrix peaked at 63.4 MiB in
`suite-initial.log`. The final run in `suite-final.log` matched all
49 expected exit statuses, including six format checks, and peaked
at 63.0 MiB. The store and copy probes ran separately.

## 1. Commands

Run `make build` first. These commands exercise the arithmetic kit.

| Job | Command from the kit root | Observed result |
|---|---|---|
| Check | `build/langc check examples/entries.lang` | Exit 0, `ok`. |
| Print a normal form | `build/langc eval examples/entries.lang addPrice 19 23` | Exit 0, `42`. |
| Build | `build/langc build examples/entries.lang -o OUT.wasm` | Exit 0. |
| Validate | `wasm-validate OUT.wasm` | Exit 0. |
| Inspect | `wasm-objdump -x OUT.wasm` | Ten exported entries and one bounded memory. |
| Run | `node test/run-wasm.mjs OUT.wasm addPrice 19 23` | Exit 0, `42`. |

The matrix used the fresh driver in a temporary workspace. See
[validation](../docs/VALIDATION.md) for the separate `make check` gate.

## 2. Several files

`check FILE FILE` exited 2 with `USAGE: too many arguments`.
`import other` exited 1 with `PARSE_EXPECT`. The driver takes one source
file. A driver joining definitions must put dependencies before their
users. The embedded domain enters at build time.

## 3. Recursion and totality

The kit refused `loop n` in the body of `loop` with exit 1 and
`REFUSE_REC`. A definition can use only earlier definitions. The
bounded `fold` in `kit-nat.lang` checked. The matrix did not exercise
arbitrary termination proofs or tree and closure lowering limits.

## 4. Host words and Nat

The following widths came from `words.c` compiled by TinyCC.

| Host quantity | Width |
|---|---|
| Byte | 8 bits |
| `int`, `uint32_t` | 4 bytes |
| `long`, `long long`, `size_t`, pointer, `uint64_t` | 8 bytes |

Runtime unsigned 64-bit multiplication gave
`4294967295 * 4294967297 = 18446744073709551615`. Division,
remainder, shifts, addition and unsigned wrap passed the source's
explicit comparisons. These are measurements of the C host.

The kit checked its Nat `fold`. Evaluation returned 0 for
`natSub 0 1`, the maximum 64-bit Nat for the product above and the
maximum literal, and `trap` plus `EVAL_OVERFLOW` for maximum plus 1.
That trap still exits 0. A literal of 18446744073709551616 was refused
with `LEX_NAT_RANGE`. The kit has `natAdd`, `natSub`, `natMul`, `natEq`
and `natLe`. The guest arithmetic checks are independent of the
unsigned C wrap test.

## 5. Results, Wasm and memory

`eval` prints a normal form. `build` writes Wasm directly. The exported
arithmetic functions use `i64` arguments and results. The probe
exercised scalar exports.

The measured Wasm module declares initial memory of one page and a
maximum of 16384 pages (1 GiB). Source inspection confirms a 1 GiB
native arena (`src/main.c`), a 1 MiB source cap (`src/front/front.h`),
parser depth 1000, checker and evaluator depth 2000, and evaluator
fuel 20000000. These are configured limits. This probe did not
approach the 1 GiB allocation limit.

Source inspection of seed `src/wasm.c` also shows two gaps for S2 and
S7. First, `src/wasm.c` has no `SECTION_IMPORT` (needed for S7 explicit
host imports) and emits `OP_UNREACHABLE` traps not only for
`IR_STMT_TRAP` (lazy Nat overflow) but also on `memory.grow` failure,
`Flag` arguments larger than 1 (asserted as `trap` by `test/gate.sh`),
switch defaults and trailing entry exit. Second, Errand `4c93b48`
removed its Wasm writer and `test/notraptool.c` in favor of C99
(`src/c99.c`, `src/native.c`) and changed `src/ir.h` and `src/target.h`
(`target_write` dropped `TargetPart`; `IR_OP_MUL_CARRY`, `IR_OP_OR` and
`IR_STMT_TRAP` were removed; `IR_OP_DIV`, `IR_OP_MOD` and `heap_words`
were added). S2 must adapt or rewrite `src/wasm.c` and add a Wasm
no-trap scanner for the ported IR and target interface.

## 6. Cost

Each generated file has N independent arithmetic entries. Run calls
the last entry on 1, yielding 100 or 1000. Memory is the larger of
the guard's polled and child high-water observations, in MiB. Wall
time is in seconds and includes the guard.

| Step | N = 100 | N = 1000 |
|---|---|---|
| Check | 0.026 s, 2.4 MiB | 0.045 s, 9.2 MiB |
| Build | 0.025 s, 2.9 MiB | 0.049 s, 13.7 MiB |
| Run in Node | 0.072 s, 41.5 MiB | 0.068 s, 42.5 MiB |

Each cell represents a single run. Fast children can finish between
guard polls. The logs retain both raw memory fields.

## 7. Parametric and indexed families

In the separate `make check` gate ([validation](../docs/VALIDATION.md)),
`examples/formers.lang` checked the built-in product, option and list
constructors. The fresh `suite.lang` matrix exercised `Prod` via
`kit-boundary.lang` and `List` and the embedded indexed `Lot size`
family via `examples/inventory.lang`, with no `Option` case. Guest
declaration of `Cell A` was refused with `REFUSE_DATA`. Only the
embedded domain can declare a family. The probe kept that domain
unchanged.

## 8. Sigma projection and eta

`examples/sigma.lang` checked `witness`, `payload` and `pack`.
The open parametric `kit-sigma-eta.lang` checked
`pack (witness u) (payload u) = u` at its dependent Sigma type.
The product eta law in `kit-boundary.lang` also checked. Both laws
keep the whole precise pair type. Sigma pattern syntax was not probed.

## 9. Equality

The kit's `examples/equality.lang` checked `Eq`, `refl`, `symm`,
`trans`, `transport` and `cong`, including a family indexed by Nat.
This is the seed equality checker. The kit refused the Errand interval
source at `@` with `LEX_CHAR` before checking any cubical law.

## 10. Axioms

A file without an axiom checked with `ok`. `axiom assumed : Nat`
was refused with exit 1 and `REFUSE_AXIOM`. The current driver has
no axiom-list command. Refusal does not supply a dependency report.

## 11. Ruled interval and the Errand boundary

The ruling is a Dedekind equality interval with meet and join and
no equality reversal. Inversion uses filling. Directed dimensions
use two independent coordinates with twisted meet and join. Reversal
swaps those coordinates. A dimension has its own sort.

The checked examples use arbitrary fibers and observations, with
outer `Path` on a precise compound type when the assumptions match.
No law is stated as equality of raw dimension values.

| Checker | Observation | Result |
|---|---|---|
| Errand | Endpoints, meet and join bounds, and commutativity with open dimensions | Accepted |
| Errand | Direct equality reversal `p @ ~i` with its endpoint law, and `sym p` | Accepted |
| Errand | Directed sort `D` | `NAME_UNKNOWN` |
| Errand | Explicit inverse and composite by `hcomp` with De Morgan faces | Accepted both endpoint laws |
| Errand | Vigil spellings `hcom` and `is0` | `NAME_UNKNOWN` |
| Vigil | Bundled endpoints, bounds and a filled inverse | Accepted |
| Vigil | Directed endpoint swaps, involution, mixed substitution in both orders and one filled composite | Accepted |
| Vigil | Idempotence, commutativity, associativity, absorption and both distributive laws | Accepted one bundled `Path` |
| Vigil | Reversing equality or passing D to equality meet | `DIM_KIND` |
| Vigil | Incompatible starting cap | `FACE_CAP` |
| Vigil | Unbound dimension name (unknown identifier `i`) | `NAME_UNKNOWN` |
| Vigil | False open meet equals join law | `PATH_REFL` |

Vigil uses `hcom` with endpoint faces for inverse and composition.
Errand supplies `hcomp`, transport and composition. Its tested fillers
use `~i` in face syntax, and its evaluator uses internal `ival_neg`
inside `transp` and `Glue` as well as De Morgan `~i` faces in `ua`,
`isoToEquiv` and `Trunc1`. S2 must audit and replace those internal
`ival_neg` dependencies and provide filling without equality reversal.
Directed endpoint tests retain `neither` and `both`. The mixed test
substitutes equality meet and a directed join through nested I-then-D
binders, and the expanded twisted result through D-then-I binders. It
checks the results at an arbitrary observer with all input dimensions
open. The `NAME_UNKNOWN` scope control (`refuse-vigil-scope.lang`)
referenced an identifier `i` that was never bound anywhere in the file,
so it tested undeclared-name lookup rather than binder escape; S2 must
add real binder-escape controls (referencing an inner bound `i : I`
after its scope closes and rejecting a dimension returned or used as
data). The checks cover these examples only.

The initial laws were refused before their helper definitions existed.
The logs retain those failures and the later checks. The first matrix
attempt exhausted an undersized Errand aggregate process budget after
one child. Its log is retained. Raising that budget made the earlier
38 expected statuses match. The final 49-case rerun checks the revised
sources and retains all original assertions and quantifiers.

Vigil is a reference checker for the missing rules. Its acceptance
does not discharge a repair-lang kernel obligation. S2 must adapt
the existing Errand interval and Kan operations to the ruled equality
discipline, add the separate directed sort with scope and substitution
rules, and test that equality reversal is absent.
Glue, univalence, local truncation, transport (`transp`/`coe`),
dependent composition (the probes exercised only homogeneous
`hcomp`/`hcom` at a fixed type `A`), finite observational quotients and
the repair domain were not validated here.

## 12. SQLite and portable snapshots

The store must export a complete single-file snapshot for copying.
TinyCC built the unmodified SQLite 3.54.1 amalgamation from the
read-only Errand vendor source. The saved hashes identify both files.
The build used `SQLITE_THREADSAFE=0`, `SQLITE_OMIT_LOAD_EXTENSION`,
`SQLITE_DQS=0`, `SQLITE_DEFAULT_MEMSTATUS=0` and
`SQLITE_DISABLE_INTRINSIC`, matching the existing reference probe.
The compiled SQLite object was linked before the saved, unchanged
Vigil `snapshot.c`. That program uses one thread and two connections.

It enabled WAL, disabled automatic checkpoints, checkpointed two
rows at revision 1, then changed both rows in one transaction.

| Observation | Writer | Reader |
|---|---|---|
| After first update | 2,1 | 1,1 on a fresh read |
| Before commit | 2,2 | 1,1 in a read transaction |
| After commit | not queried (committed 2,2) | 1,1 in the same transaction |
| After ending that read | not queried (committed 2,2) | 2,2 on a fresh read |
| Later partial change and rollback | 3,2 before rollback (not queried after; reopened file is 2,2) | 2,2 before and after rollback |

The live WAL held 4152 bytes. With writes paused and the writer still
open, copying only the main file through its existing VFS handle
reopened at 1,1. Its integrity check passed despite the missing commit.

The SQLite backup API copied committed pages to a destination. The
probe required completion, set DELETE journal mode, closed it, required
no WAL, SHM or journal sidecar, and reopened it read-only at 2,2 with
integrity `ok`. The original also reopened at 2,2. The probe exited 0
with `PASS`. Resident observations were 4.0 MiB polled and 5.6 MiB
child high-water. Copying that closed snapshot alone into another
directory also returned 2,2 using the separately identified system
SQLite reader.

The test controlled the interleaving on two connections. It did not
exercise crash recovery or concurrent threads.

## Consequences for S2 and M0

1. Use the arithmetic kit only as a measured host. Its Eq checks and
   Wasm output do not validate the repair kernel (sections 1 and 9).
2. Start from Errand and add the ruled gaps. Audit internal `ival_neg`
   in `transp` and `Glue`, adapt or rewrite `src/wasm.c` (with a Wasm
   no-trap scanner) for Errand's R1 IR and target interface, and test
   real binder escape, sort scope, faces, mixed substitution and filling
   in repair-lang itself (sections 5 and 11).
3. Commit checked changes atomically. Export a closed SQLite
   snapshot for copying (section 12).
4. Keep resource bounds explicit and separate measured peaks from
   configured limits (sections 5 and 6).
