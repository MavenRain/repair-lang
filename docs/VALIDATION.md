# Validation

## S2 kernel and S3 data formers

Run `make check` at the repository root. TinyCC builds the driver,
the embedded [prelude](../domain/domain.lang) and the C tests. Clang
checks the C sources with warnings as errors. `make check-sanitize`
also runs the C checks with Clang's undefined behavior sanitizer.

| Check | Coverage |
|---|---|
| [S2 guests](../test/s2/), [S3 guests](../test/s3/) and two examples | 34 existing and 14 new accepted files |
| [S2 refusals](../test/s2/refuse/expect.txt) | 112 expected diagnostics checked in both `check` and `build` |
| [S3 refusals](../test/s3/refuse/expect.txt) | 69 expected diagnostics checked in both `check` and `build` |
| Previous tests | 9 parser, 19 checker and 14 legacy refusals |
| [Word arithmetic](../test/s2/word.lang) | 5,686 calls across 15 exports |
| [Checked operations](../test/s2/checked-ops.lang) | 3,950 calls across 7 exports |
| [Cell computations](../test/s3/scalar.lang) | 1,625 calls across 4 exports |
| Wasm | Eight guest modules (nine images including `--runtime`) validated with `wasm-validate` and `wasm-objdump -x`, plus runner checks |
| [Arena, lexer and fuel](../test/resourcetool.c) | Refusal below the working budget, stable cost at eight arena offsets, lexer bounds, DAG quote and `sym` fuel caps and `finAll` specialization cost |
| [Dash gate](../test/dashtool.c) | Repository scan refusing U+2013 and U+2014 |

The guest tests cover both dimension sorts, substitution in both
orders, filling, dependent paths and transport, open Glue, a
nontrivial loop in the universe, the fibers of univalence and local
truncation. The [guide](KERNEL.md) explains the computations. The
negative cases include escaped names, wrong sorts, a false equation,
inconsistent walls and caps, a false equivalence and invalid uses of
truncation. A rejection must give the expected diagnostic. The C
driver tests check that rejected builds preserve an existing output.

### S3 observations

The original seven positive files failed on missing names in the
entry checker. One negative file could bind the name `Quot`. The
same positive files now pass and the name is protected. The
[data guide](FORMERS.md) links the examples to the observer sets
and eliminators. The checks include open variables, both duals,
two distinct marks with one reading, disagreement at one field,
two twisted finite monoids and dependent transport of an edit.
A mark observer, missing witness, false twist, unchecked step and
reuse across revisions, scopes, types or specifications all fail.

The [C tests](../test/fronttool.c) check 14 data types and 17 points
through elaboration, evaluation, quotation and conversion. Direct
tests reject raw operations, bad arities, malformed or neutral-bound
indices, invalid marks, impossible arithmetic evidence, mismatched
family parameters or result indices, and `Trunc1` `hcomp` realizations,
and check face restriction of face-valued system environments. The
arena sweep includes quotient elimination at a neutral list and
transport of an indexed context. Non-dependent `map` inference over
`GlueBranchBox` (and nested face-restricted `Glue` types) passes in
[realize tests](../test/s3/realize-context.lang).

### Scalar target

The [arithmetic oracle](../test/vectors.c) computes expected words
independently. Both the evaluator and the generated Wasm must match
those words. For example, subtraction of 2 from 1 gives 0. The
overflow of the largest word plus 1 is a compile-time refusal.
A checked addition can instead take an explicit fallback. Raw Wasm
flags and maximum resource cases have separate expected outputs.
The three comparison grids cover 11,261 calls. In the S3 grid, both
marks preserve all 28 words. Every ordered pair exercises checked
addition and division, including the fallback cases. A tree fold
reads a byte from the left leaf. The four exports occupy 195 bytes
with at most 7 locals, 5 operands, 1 control and 29 instructions.

[Scanner tests](../test/notraptool.c) exercise malformed encodings,
truncated modules, type and index errors, stack and control limits,
unreachable instructions in a branch and unsafe divisors. Writer
tests reject unsupported statements and nonzero heap use. The
scanner covers the closed scalar instruction set. It does not
certify foreign imports or arbitrary Wasm. No search, repair replay
or SQLite kernel ran as part of this gate.

## S1 record

S1 ran on 2026-12-15 on AArch64 Darwin with the [pinned kit tools](../PIN).
All timings and memory figures are observations from this host.

## S1 kit gate

The gate ran `make clean` followed by `make check`. TinyCC built
`build/domain.c`, `build/langc` and `build/fronttool`. Clang checked
the C sources with warnings treated as errors. The review and domain
regressions passed.

| Check | Observed |
|---|---|
| Sample checks | 10 accepted, 0 failed |
| Expected refusals | 9 parser, 19 checker |
| Evaluations and lowering | 32 evaluations, 10 lowered |
| Wasm | 13 valid modules |
| Evaluator versus Wasm | 813 cases, 0 mismatches |
| Gate | 0 failures |

Matching overflow traps counted as agreement at S1. The kit lexer
refused the Errand interval source at `@` (`LEX_CHAR`) before checking
any cubical law. These observations describe the seed.
The [host report](../probe/CAPABILITY.md) records the separate TinyCC
build, 64-bit arithmetic, memory limits and Wasm measurements.

## Rust comparison fixture

The original six-candidate runner was not located. S1 independently
checked the six supplied comparisons with the existing driver. See
[fixture provenance](../test/fixtures/m1/README.md) for the exact
inputs, changes and digests. No sibling repository was modified.

Use a disposable `rust-llbc-graph` checkout at
`d060dd39b6a63d1069eb986d1e1945f192097b35`. For each operator,
start with a fresh copy of the planted source and replace only the
comparison in `bounded`. From the disposable checkout use the following
command. Substitute the Errand compiler for LANGC, Charon for CHARON,
the candidate path for SOURCE and the unchanged `counter.lang` for LAW.

```text
LANGC run theory/prove.lang rust LANGC CHARON counter SOURCE LAW
```

The fixture check used the installed Errand compiler with SHA-256
`d5efcc6c297462eeb50f0363b5b4957f225513e10c76c098cd0b70d20dcb631f`.
The driver ran Charon 0.1.225 on nightly-2026-06-01 with Rust 2021
and overflow checks on. Each invocation extracted fresh LLBC, rebuilt
the graph and checked the same claims against the candidate. MAX
stands for 4294967295. The law requires the row `5, 8, MAX`.

| Operator | (4, 8) | (9, 8) | (MAX, MAX) | Result at lawBounded |
|---|---|---|---|---|
| `<` | 5 | 8 | MAX | Accepted |
| `<=` | 5 | 8 | panic | PATH_END |
| `>` | 8 | 10 | MAX | PATH_END |
| `>=` | 8 | 10 | panic | PATH_END |
| `==` | 8 | 8 | panic | PATH_END |
| `!=` | 5 | 10 | MAX | PATH_END |

The passing check typed all 414 definitions and exited 0. Each
refusal exited 1 with the named endpoint diagnostic. The largest
sampled process tree used 253.4 MiB. Errand reports `counts.laws = 0`
because that counter tracks `law def` declarations. Here `lawBounded`
is an ordinary definition with an outer `Path`, checked when its
body is typed.

This evidence covers the three inputs in the supported LLBC fragment.
It relies on the extractor, graph builder, interpreter and checker.
The operator and site were supplied. Locating the site, emitting a diff,
applying it to a fresh copy and replaying the search remain M1 work.
The planted case is excluded from benchmark scores.

S1 also located the Lean source, compiled fixture and oracle in
`lean4-olean-graph` at `f60c9986cb2735803b620c53e749f3d2fc58b596`.
No Lean check ran in this slice.

## Interval

The [interval probes](../probe/CAPABILITY.md#11-ruled-interval-and-the-errand-boundary)
exercise endpoints, meet, join, filling, reversal of directed pairs,
mixed substitution and composition. The separate Errand checkout
at `4c93b48` checked open equality observations and explicit `hcomp`
fillings using De Morgan `~i` faces. Its internal `transp` and `Glue`
rules also depend on `ival_neg`. It accepted `p @ ~i` and refused the
separate sort `D`. Its surface syntax differs from Vigil's `hcom`. A
spelling refusal alone cannot show that filling is absent.

Vigil `2bf102b` checked the two sorts, a bundled lattice law, explicit
inverse and composition squares, and directed reversal. Substitution
under both orders of equality and directed binders passed. The negative
controls caught a wrong dimension sort, a bad cap, an unbound dimension
name and a false lattice equation. S2 checks the observations in
repair-lang. The new controls also use bound dimensions after their
scope closes and try to reverse an equality position.

## SQLite

TinyCC built the SQLite 3.54.1 amalgamation. Two connections on one
thread observed the following sequence.

| Point in the transaction | Writer | Reader |
|---|---|---|
| After one update | 2,1 | 1,1 |
| Before commit | 2,2 | 1,1 |
| After commit | not queried (committed 2,2) | 1,1 in the open read transaction |
| New read after commit | not queried (committed 2,2) | 2,2 |
| Later partial update and rollback | 3,2 before rollback (not queried after; reopened file is 2,2) | 2,2 before and after rollback |

With a 4152-byte live write-ahead log, a copy of the main file alone
passed the integrity check but reopened at 1,1. A completed backup
closed in DELETE journal mode opened at 2,2 without sidecars. A second
SQLite reader confirmed 2,2 from a copy of that snapshot alone.
The [store probe](../probe/CAPABILITY.md#12-sqlite-and-portable-snapshots)
covers this interleaving and rollback. Crash recovery, concurrency
under load and checked definition updates remain untested.

## S0 gate history

On 2026-12-15, `make check` exited with status 0 on AArch64 Darwin
using the [versions in PIN](../PIN). TinyCC built
`build/langc` and `build/fronttool`. Clang checked both with warnings
treated as errors. A first run reported one failure: an en dash in
[the adoption brief](../design/ADOPTION.md), at line 24. S0 replaced
that one character with an ASCII hyphen. The header of the file says
so. The second run reported no failure.

| Check | Result |
|---|---|
| Sample programs | 10 checked, 0 failures |
| Expected parser refusals | 9 checked |
| Expected checker refusals | 19 checked |
| Evaluations | 32 checked |
| Lowering | 10 cases |
| Wasm modules | 13 validated and inspected |
| Evaluator compared with Wasm | 813 cases, 0 mismatches |
| Dash check | 0 failures |

The first five [README commands](../README.md#try-the-sample) exited
with status 0 in this checkout. The checker printed `ok` and the
compiler wrote `build/entries.wasm`. The evaluator and the Wasm export
both printed `42` for `addPrice 19 23`.

The sample can trap on overflow, so the run-time safety requirement is
open. Matching traps count as agreement in this gate. These tests cover
the kit alone. They check no repair domain, no source adapter, no
search, no definition store, no proof and no repair of `bounded`.

S0 recorded the following SHA-256 digests and line counts for the
design text after its headers.

| File | First verbatim line | Lines | SHA-256 |
|---|---|---|---|
| [DESIGN.md](../design/DESIGN.md) | 14 | 132 | `4df7b3e779e78b5c46bc03c25c06e7fd91c04c33ff9be0c9d7d870ea589feae0` |
| [ADOPTION.md](../design/ADOPTION.md) | 10 | 32 | `1cf3a17a0d731a44cedd4a8b39b3a0156811153c9d5480b84ed07d902a37677a` |

The verbatim part of ADOPTION.md differs from the saved request in one
character: U+2013 at line 24 is now U+002D.

The S1 changes leave both design files untouched.
