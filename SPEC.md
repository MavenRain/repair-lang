# repair-lang specification

S1 contract, 2026-12-15. The [validation record](docs/VALIDATION.md)
distinguishes the checked probes from the language specified here.

## 1. Purpose and authority

Given a repository revision, an issue and an embedding model, a
repair program describes edits and the claims to check. A run returns
a typed edit plan, a unified diff and a result for every obligation.
An unmet obligation stays visible with its cause.

The [design][contract] defines the core types and operations. The
[adoption brief](design/ADOPTION.md) defines the agent-facing compiler
interface, discovery and funding criteria. The
[S1 rulings](docs/PLAN.md#12-s1-rulings) fix the implementation
choices. TinyCC builds the compiler. Port the Errand kernel, checker
and syntax with the changes in section 3, keeping the repair domain
separate from Errand's shared scripting domain.

Under the [architecture][arch], Errand handles files, processes,
network calls and other effects. The repair language checks edits,
interprets typed grammars, enumerates candidates and tracks evidence.
A model may propose claims before the inputs are frozen. Search and
validation then proceed without generative inference.

## 2. Programs and refusals

Definitions use the inherited form `def NAME : TYPE := TERM`. Each
definition can use earlier definitions and the closed repair domain.
Exclude Errand's effectful host forms (`Script`, `Entry`, `Serve`, and
filesystem, process or HTTP builtins) from repair-lang guest programs.
The checker must reject guest data-type declarations (both inductive
`family` and coinductive `cofamily`), axioms, general recursion, raw
target fragments and definitions that shadow core types, core
operations, domain names, reserved prelude names or prior top-level
definitions. See the [kit rules](formers/FORMERS.md#2-programs-and-refusal-rules).

Accept a program only if every function is total. Recursion must be
structural or bounded by a checked value. Require bounds on stack,
memory, arithmetic and indices. Rule out overflow, division by zero,
lossy conversions, out-of-range access and every reachable Wasm trap.
If the checker cannot establish a bound or discharge a safety
condition, it must refuse compilation.

A valid program may still receive a stale revision, a tool refusal,
failed extraction, unsupported semantics or an exhausted budget.
Represent each as a distinct outcome and handle it explicitly.
A failure in a candidate under repair is evidence about that candidate.
It must never trap the repair program.

## 3. Type formers and equality

The only data type formers are first-class finite observational
quotients of cell monads and their duals. A cell monad presents
operations with arities and equations. Its dual is the matching
comonad. These rules also apply to naturals, lists, byte strings and
syntax trees supplied by adapters.

Each quotient specifies a finite set of observers. Identify two
representatives exactly when every admitted observation agrees.
A computing eliminator must respect this relation. Keep the indices
and witnesses needed to distinguish revisions, scopes, types and
evidence. A quotient cannot make an invalid edit valid. Products and
dependent sums below denote precise observations subject to the same
formation rules. S3 must check positive and negative examples for
each former and rule out other formation routes.

The target Dedekind kernel retains Glue, univalence, computational paths
and local truncation. Errand's C kernel currently uses a free De Morgan
interval (`~i` and internal `ival_neg`) inside `transp` and `Glue`, and
defines `ua`, `isoToEquiv` and `Trunc1` with De Morgan `~i` faces (with
kernel `fold`/`elim` on `Trunc1` and closed-value `uaBeta`). Porting
Errand in S2 therefore requires auditing and replacing internal
`ival_neg` in `transp` and `Glue` with reversal-free Dedekind coercion
and composition rules (not only square filling for path inversion),
rewriting De Morgan `~i` faces across `hcomp`, `Glue`, `ua`, `Trunc1`
and HITs to Dedekind endpoint faces, verifying full univalence and a
computing local truncation eliminator under the Dedekind interval, and
rejecting equality reversal with a negative refusal test. Use two sorts
of dimension.

- **Equality (`I`).** The Dedekind interval has endpoints 0 and 1, meet
  and join, with the laws of a bounded distributive lattice. It has no
  primitive reversal. To invert a path from `x` to `y`, fill a square
  with constant cap `x`, that path as the left wall and constant
  right wall `x`. The opposite edge runs from `y` to `x`.
- **Directed steps (`D`).** A directed dimension carries two independent
  coordinates yielding four constants: `(0, 1)`, `(1, 0)`, `(0, 0)`
  (neither) and `(1, 1)` (both). Twisted meet and twisted join apply
  meet on the first coordinate with join on the second (and dual),
  satisfying De Morgan reversal (the reverse of a join equals the meet
  of the reverses). Reversal is an involution that swaps the two
  endpoints `(0, 1)` and `(1, 0)` while fixing neither and both.
  Directed boundary tests inspect both coordinates. Substitute the
  entire twisted pair before projecting either side. Enforce strict sort
  separation between `I` and `D`, rejecting mixed operations while
  preserving both sorts under mixed `I`-then-`D` and `D`-then-`I`
  substitution. Concrete surface spellings remain open under O4.
- **Twisted finite monoids.** A twisted finite monoid presents a finite
  carrier through an admitted former from this section, with associative
  multiplication, an identity element and a twist involution relating
  forward and backward observations so reversing a product reverses the
  factor order and each factor. Reversal alone cannot justify an inverse
  source edit.

Use `Path A a b` at a fixed type. Use `PathP (fun i => A_i) a0 a1`
only for a checked family with `a0 : A_0` and `a1 : A_1`. A change
of representation needs a justified relation. A directed transformation
does not give an equality path between programs.

The [kit matrix](formers/tcc-wasm.md) describes the starting compiler.
F6 and F9 can refuse a runtime tree or closure. F10 documents dependent
functions over `Type 0` and `Nat`. F12 and F13 provide `Eq`. The
cubical rules remain due in S2. F15 permits families in the domain
file with partial coverage. A future lowering must still refuse a
tree or closure it cannot represent safely.

## 4. Structures and typed grammar data

Under the [language contract][contract] and [M3][m3], a grammar is
typed data. Loading a new pattern needs no compiler change. A rule
constructs an edit. It carries typed variables, repeated bindings,
scope and type constraints, applicability conditions, edit cost and
originating commits. Every carrier must meet section 3.

In [M0][m0] each operator replaces one comparison at a typed site.
For [M1][m1], enumerate `<`, `<=`, `>`, `>=`, `==`, `!=` in that
order. Count the unchanged baseline once. For every search (M1 to M6),
pin and freeze the source revision, compiler configuration, harness,
observation bindings, laws, allowed assumptions, model digest, retrieval
order, grammar and budgets before search starts. Exclude the laws and
the test harness from writable edit sites, and reject vacuous claims and
mismatched artifacts. Apply scope and type checks before deduplication.
For the general [search][bounds], rank by edit cost, historical support
and canonical edit bytes. Start with inexpensive checks, retain concrete
counterexamples and distinguish a complete search from one stopped by
its budget.

## 5. Core types

These are contract signatures. Base surface syntax is ported from Errand
(ruling 2); concrete surface forms for repair-domain extensions and
universe levels remain open under O4. Fix a target language `L`. The
design writes `T` for a target type. Write `Ty L` for the domain of that
index. The first table lists the eight base contract types from the
[language contract][contract]. The second table names derived and
supporting domain types required by the design and S1 rulings; they add
no independent formation rules. The kernel supplies a closed set of
repair types.

### Base contract types

| Type | Meaning | Design |
|---|---|---|
| `Program L` | A program in `L` at its exact `Revision L`, observed via `revision : Program L -> Revision L`. Distinct revisions remain distinguishable. | [Contract][contract] |
| `Context P` | A scope and its valid bindings in program `P`. | [Contract][contract] |
| `Location P Gamma T` | A writable edit site in `P` with scope `Gamma : Context P` and type `T`, excluding frozen laws and the test harness. | [Contract][contract], [Laws][laws], [Source binding][bounds] |
| `Expression Gamma T` | An expression of type `T` using only bindings from `Gamma`. | [Contract][contract] |
| `Edit P` | A proposal tied to the exact source program. | [Contract][contract], [M0][m0] |
| `Transformation P Q` | A checked edit from `P` to its validated destination `Q`. | [Contract][contract] |
| `Specification L` | Frozen observations, quantifiers and allowed assumptions. | [Contract][contract], [Laws][laws] |
| `Satisfies Q S` | Evidence from the appropriate checker that the actual `Q` meets `S` in the stated scope. | [Contract][contract], [Laws][laws] |

### Supporting domain types

| Type | Meaning | Design |
|---|---|---|
| `Ty L` | Target type used to check operands and replacements. | [Contract][contract], [M0][m0] |
| `Revision L` | Exact source revision linked to `Program L` via `revision : Program L -> Revision L` and pinned in adapter bindings. | [Contract][contract], [Source binding][bounds] |
| `Budget` | Checked budget value bounding search and recursion for totality (ruling 5). | [Architecture][arch], [Search][bounds] |
| `Obligation L S` | A pre-synthesis or open claim under specification `S` in language `L`, carrying its source, observations, assumptions, quantifiers and checking method without fixing a destination `Q`. Candidate-bound discharge is recorded separately against `Q`. | [M0][m0], [M4][m4] |
| `Outcome P S` | A run result with typed failures, candidate evidence and any remaining open `Obligation L S` items. | [Architecture][arch], [Laws][laws] |
| `Grammar L`, `Rule L` | Typed generative rules with the guards and provenance in section 4. | [Contract][contract], [M3][m3] |

The [full synthesis goal][contract] for `P` and `S` is
`Sigma (Q : Program L). Prod (Transformation P Q) (Satisfies Q S)`.
An incomplete outcome retains its open obligations. Label each result
as a native test, a checked observation on specified inputs, a general
proof, a counterexample or an unresolved obligation. Record the
checker, scope, artifacts and assumptions. A proof about a model
needs a checked connection to the actual candidate.

For correction, compare the candidate with the required result. For
preservation, compare the old and new observations on the stated
domain. A correction can intentionally change behavior. Reject
vacuous claims and mismatched artifacts.

## 6. Core operations, laws and adapter boundary

The [language contract][contract] gives three core operations. The
checker infers any omitted indices and checks that they agree.

| Operation | Contract signature | Design reference |
|---|---|---|
| `identity` | `(P : Program L) -> Transformation P P` | Leave the program unchanged. [Contract][contract], [M0][m0] |
| `compose` | `Transformation P Q -> Transformation Q R -> Transformation P R` | Follow the first checked edit by the second at the same intermediate revision. [Contract][contract], [M0][m0] |
| `replace` | `Location P Gamma T -> Expression Gamma T -> Edit P` | Propose a replacement in the exact scope and type of the site. [Contract][contract], [M0][m0] |

Turning a proposal into a `Transformation P Q` requires application
to the exact revision and validation of the destination. Establishing
`Satisfies Q S` requires separate evidence for the specification.

### M0 law schemas

These [M0][m0] schemas state the obligations for S5. Each `L` ranges
over supported target languages. `pair` and `pack` introduce products
and dependent sums. The following observations describe deterministic
application at the adapter boundary. They add no guest operations.

**Identity.** Observe the result `Apply_P(t) : Program L` by applying
`t` to `P`. Compare the actual revision and bytes. Reading the
destination index off `t` would make the test vacuous.

```text
forall L, P : Program L.
  Path (Program L) (Apply_P(identity P)) P
```

**Left and right units.** Both observations use the same checked edit.

```text
forall L, P Q : Program L, t : Transformation P Q.
  Path (Prod (Transformation P Q) (Transformation P Q))
    (pair (compose (identity P) t) (compose t (identity Q)))
    (pair t t)
```

**Associativity.** The indices require the intermediate programs to
agree at both composition sites.

```text
forall L, P Q R U : Program L,
       a : Transformation P Q,
       b : Transformation Q R,
       c : Transformation R U.
  Path (Transformation P U)
    (compose (compose a b) c)
    (compose a (compose b c))
```

**Type preservation.** Write
`TypedExpr Gamma = Sigma (V : Ty L). Expression Gamma V` and
`ExtractOutcome Gamma = Result ExtractErr (TypedExpr Gamma)`, where
`ExtractErr` has distinct constructors for extraction failure, missing
or invalid site, and failed rebinding.
`Accepted(P, replace loc expr, Q, t)` records that applying this
proposal produced the checked transformation `t` to `Q`. Independently
extract the destination expression and its inferred type from fresh
artifacts for `Q`, then rebind it to `Gamma` using a checked
correspondence of unchanged operand bindings. This total
[source binding][bounds] observer gives
`Extract_loc loc t : ExtractOutcome Gamma`. Never copy this observation
from the proposal or a stale graph.

```text
forall L, P Q : Program L, Gamma : Context P, T : Ty L,
       loc : Location P Gamma T, expr : Expression Gamma T,
       t : Transformation P Q.
  Accepted(P, replace loc expr, Q, t) implies
  Path (ExtractOutcome Gamma) (Extract_loc loc t) (ok (pack T expr))
```

The success branch retains the inferred type and scoped expression in
one dependent sum. Thus this law checks both the preserved target type
and the actual replacement. M0 comparison replacement keeps the operand
bindings fixed. Because `Extract_loc` is total, extraction failure, an
invalid site or failed rebinding returns an explicit `ExtractErr` value
that refutes the `Path` cleanly at `PATH_END` without trapping or
fabricating a dummy expression. A future edit that changes scope needs
its own justified relation or an explicit `PathP` family.

The unit and associativity paths must respect the admitted observations
of the transformation quotient, including deterministic application.
They must not be manufactured by erasing the source binding. Inverses
and commutation are deferred until reversibility or independence has a
witness, as the design requires.

Write executable laws first and confirm the intended refusal. Then
implement and rerun the matching checker until the laws pass. Use this
checkout's `build/langc check FILE` for repair-lang (until S15 adds
`--json`) and the Errand checkout's `build/langc check --json` for
Errand scripts. Never weaken a law. Keep separate laws for distinct
quantifiers, assumptions or independent diagnostics. Keep `Path`
outermost for related observations.

### Trusted adapter boundary

The language checks the indexed edit plan. The adapter binds that plan
to actual source, enforces target-language constraints, applies the edit
and extracts fresh semantic artifacts. Exclude frozen laws and the test
harness from writable edit sites. Pin revision, file hash,
declaration, node kind, byte range, subtree hash, rule ID and bindings.
Reject stale or overlapping edits, anchor insertions to an existing
parent, and preserve unrelated bytes. Reparse and re-extract after every
candidate, even if the dependency graph stays byte-identical.

Rust starts with Tree-sitter and rust-llbc-graph/Charon. The selected
fragment covers Boolean and u32 operations, some local references and
direct calls. General aggregates, loops and dynamic calls remain
unsupported by that interpreter. Keep unknown dispatch targets explicit.
Respect the documented 4 MiB extraction limit and smaller proof-assembly
limits. Lean later requires native re-elaboration and kernel checking.
These boundaries come from the design's
[implementation boundaries](design/DESIGN.md#implementation-boundaries).

Execution proofs establish the repair-lang run over committed tool
inputs and outputs. They do not establish that Tree-sitter, Charon, a
compiler or another outside tool is correct. Evidence about a target
program must state that trust boundary and its supported semantics.

## 7. Store, targets and execution evidence

### Checked updates and snapshots

SQLite stores typed, resolved and checked terms. The hash of a
resolved, checked term identifies its definition. S4 fixes and versions
the store content hash algorithm independently of the S8 and S9
commitment and proof hash benchmarks, tagging digests by algorithm so
public proof claims can either bind store hashes directly or re-hash
under the benchmarked proof hash without invalidating stored
definitions. Callers refer to the hash. Names are metadata. A rename
changes the name row in constant time with respect to the number of
callers. Text is input. Each operation has one canonical form, and
`langc fmt` prints that canonical text view. Pin laws, the harness and
mined grammars by hash in the store.

An update is one transaction. Locate dependents by hash. Reuse typing
for unchanged types, check changed bodies and run every affected test,
contract and proof. Any failure rejects the whole update. Identify
the failed check and the definition it concerns. A reader sees a
complete version. Provide queries for types, callers, dependents,
definitions by signature and obligations by status.

Export an explicit, consistent SQLite snapshot at a committed
revision. The snapshot must open on its own and contain the complete
codebase. The [store probe](docs/VALIDATION.md#sqlite) found that
a copy of the live main file alone could pass an integrity check
while missing a committed update in its write-ahead log.

### Compilation targets

Emit three Wasm modules. Search enumerates candidates. Apply-and-check
handles application and checks. Replay reproduces the run. Each module
must declare its host imports and have no reachable trap.

The second target is an Errand verification program. The Errand checker
must accept it. It replays the whole search, including every candidate,
its order, filters, baseline counting, deduplication, applications,
checks, stopping reason, selection and verdicts. Keep external calls
bounded and handle all outcomes.

Compare the targets on the same inputs, including refusals and tool
failures. Their encodings must preserve domain tags, indices, bounds,
source bindings and evidence scope. Erase proof terms only after
checking and retain every required guard and evidence link. The
[plan, diff and evidence trace][bounds] are output data.

### Private execution proofs

Every compiled run must admit a post-quantum zero-knowledge proof.
Trace the repair program on committed tool inputs and outputs. Use
a hash-based STARK with FRI first, then Ligero over the same trace.
The permitted cryptographic assumption is a hash function. Exclude
lattice, pairing and discrete-log assumptions. Measure proving and
verification costs before choosing hash functions for commitments and
proofs.

Keep source and candidates private. Reveal only hashes, law digests
and verdicts in the public claim. Retain complete private inputs for
whole-search replay. Each evidence record states the scope of the run
and its reliance on external tools.

### Compiler interface and adoption (R9)

Under the [adoption brief](design/ADOPTION.md), S15 provides one
canonical form per operation with `langc fmt`, `langc check --json`
emitting fix hints and progress counts (`parsed`, `typed`,
`laws_discharged`), a `SKILL.md` with 3 to 5 graded examples, a
TinyCC-built `langc mcp` server, and a measured token comparison with
Python and Rust. S16 decides discovery entries, funding files, pricing
and one paid endpoint with the price in the 402 response.

## 8. Host, validation and current evidence

TinyCC builds this checkout's `build/langc`. See [PIN](PIN) and
the [host probe](probe/CAPABILITY.md). The arithmetic sample can
trap on overflow. Its gate compares results, including matching
traps. The [S1 results](docs/VALIDATION.md) document separate checks
with the kit, the sibling checkers and the external Rust driver.

For [M0][m0], require a checked example expressing all six operators.
Refuse an incompatible operand type, an out-of-scope variable and
composition across mismatched revisions.

For [M1][m1], use the [planted input and frozen law](test/fixtures/m1/README.md).
Pin the source revision, compiler configuration, harness, observation
bindings, laws and assumptions before search. Supply the broken file,
the function name, the laws and the seed grammar. Withhold the original
solution, the edit location and the solution diff.

First confirm failure at `lawBounded`. Locate comparisons in the
function's source tree. Check each alternative in isolation through
fresh parsing, Charon extraction, graph generation and the unchanged
proof driver. Require `<` to pass and the other five to fail at the
same law. Emit the selected edit, diff and evidence. Apply the diff to
a fresh broken copy, check again and replay. Require identical edits
and verdicts. Report only the three checked inputs, including the
maximum u32 value. Exclude the planted case from benchmark scores.

## 9. S1 decisions and remaining work

The [14 decisions of 2026-12-15](docs/PLAN.md#12-s1-rulings) settle
the S1 questions. The remaining choices have explicit checks.

- O1. S2 must check both dimension sorts (including mixed-sort and
  twisted-interval checks), refuse equality reversal with a negative
  test, audit and replace internal `ival_neg` in `transp` and `Glue`,
  rewrite De Morgan `~i` faces across `hcomp`, `Glue`, `ua`, `Trunc1`
  and HITs to Dedekind endpoint faces, verify full univalence and a
  computing local truncation eliminator under the Dedekind interval,
  establish the safety conditions in section 2, and adapt or rewrite
  `src/wasm.c` (with a Wasm no-trap scanner) for Errand's R1 IR and
  target interface (Errand `4c93b48` removed `src/wasm.c` and
  `test/notraptool.c`).
- O2. S3 must exhibit observer sets and computing eliminators for
  every admitted data type, including base data, and check positive and
  negative examples for each admitted former and for twisted finite
  monoids.
- O3. S4 must fix and version the store content hash independently of
  S8 and S9 proof hash benchmarks, and validate complete snapshots and
  atomic updates of checked definitions, including rejection when an
  obligation fails.
- O4. Base surface syntax is ported from Errand (ruling 2); fix
  concrete surface forms for repair-domain extensions and universe
  levels with checked examples. Fix the target encodings by comparing
  the outputs on shared fixtures.
- O5. Measure proving and verification costs before choosing hash
  functions for commitments and proofs. The proposed USD 0.01 to 0.20
  price range stays provisional until S16 decides prices and endpoints.

## 10. Slices and design milestones

S1 specifies the contract. The [slice order](docs/PLAN.md#10-slices)
puts the kernel, formers and store at S2, S3 and S4. The two compilation
targets follow M1 at S7. Execution proofs follow at S8 and S9. Agent
tooling and adoption follow M6 at S15 and S16.

| Milestone or track | Slice | Acceptance |
|---|---|---|
| [M0][m0] | S5 | Check the comparison grammar, deterministic application, laws and three refusal cases. |
| [M1][m1] | S6 | Repair the planted Rust input and replay the emitted diff and verdicts. |
| [M2](design/DESIGN.md#m2-locate-edits-from-the-issue) | S10 | Rank sites from an issue, measure recall and decline stale or ambiguous edits. |
| [M3][m3] | S11 | Mine deterministic typed rules and apply one to a new file. |
| [M4][m4] | S12 | Freeze reviewed claims that distinguish valid repairs and expose conflicting requirements. |
| [M5](design/DESIGN.md#m5-evaluate-on-held-out-telcoin-changes) | S13 | Evaluate held-out changes with time cutoffs, independent tests and separate issue reporting. |
| [M6](design/DESIGN.md#m6-extend-the-languages-and-targets) | S14 | Re-elaborate Lean repairs, check them natively and compare supported backends. |
| [Adoption (R9)](design/ADOPTION.md) | S15 | Ship `langc fmt`, `langc check --json`, `SKILL.md`, TinyCC-built `langc mcp` and a measured token comparison with Python and Rust. |
| [Discovery and funding (R9)](design/ADOPTION.md) | S16 | Finalize discovery entries, funding files, pricing, one paid endpoint and usage measurement. |

[arch]: design/DESIGN.md#architecture
[contract]: design/DESIGN.md#the-language-contract
[laws]: design/DESIGN.md#laws-and-evidence
[bounds]: design/DESIGN.md#implementation-boundaries
[m0]: design/DESIGN.md#m0-define-the-minimal-repair-domain
[m1]: design/DESIGN.md#m1-close-the-proof-loop-on-rust
[m3]: design/DESIGN.md#m3-generate-the-grammar-from-history
[m4]: design/DESIGN.md#m4-compile-issue-requirements-into-laws
