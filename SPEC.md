# repair-lang specification

S1 fixed the contract on 2026-12-15. S2 implements the kernel and
a bounded execution profile. S3 checks the [data formers](docs/FORMERS.md).
S4 adds the [checked SQLite store](docs/STORE.md). S5 checks
[M0 comparison replacement](docs/M0.md) at one supplied Rust site.
S6 [discovers the site and replays the Rust repair](docs/M1.md).
S7 [compiles the checked search to Wasm and Errand](docs/TARGETS.md).
The [validation record](docs/VALIDATION.md)
separates checks in this checkout from the S1 reference probes.

## 1. Purpose and authority

Given a repository revision, an issue and an embedding model, a
repair program describes edits and the claims to check. A run returns
a typed edit plan, a unified diff and a result for every obligation.
An unmet obligation stays visible with its cause.

The [design][contract] defines the core types and operations. The
[adoption brief](design/ADOPTION.md) defines the agent-facing compiler
interface, discovery and funding criteria. The
[S1 rulings](docs/PLAN.md#12-s1-rulings) fix the implementation
choices. TinyCC builds the compiler. S2 ports the Errand kernel,
checker and syntax with the changes in section 3. The checked
[prelude](domain/README.md) excludes Errand's scripting domain.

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
definitions. A `law def` must conclude in a checked `Path` or `PathP`,
possibly under dependent function binders. Ordinary definitions
with path types also require proofs.

Accept a program only if every function is total. Recursion must be
structural or bounded by a checked value. Require bounds on stack,
memory, arithmetic and indices. Rule out overflow, division by zero,
lossy conversions, out-of-range access and every reachable Wasm trap.
If the checker cannot establish a bound or discharge a safety
condition, it must refuse compilation.

The `Nat` presentation uses unsigned 64-bit labels. A closed `fits` proof checks
the actual operands. A dynamic addition or product needs a witness
from its matching `addFits` or `mulFits` test. Division and remainder
need a `NonZero Nat`. Subtraction stops at zero. A finite index is
strictly below its bound. Natural iteration takes a checked closed
count at most 4096. List and family folds recurse on structure.

A guest definition with only scalar arguments and a scalar result
is a Wasm entry. The two scalar types are `Nat` and `Flag`. Lowering
must reduce away other data and recursion. Only bounded local
assignments, two-arm branches and a final result can remain. Every
command checks the [module profile](docs/KERNEL.md#the-wasm-boundary)
before success. A failed safety check cannot open the build output.

A valid program may still receive a stale revision, a tool refusal,
failed extraction, unsupported semantics or an exhausted budget.
Represent each as a distinct outcome and handle it explicitly.
A failure in a candidate under repair is evidence about that candidate.
It must never trap the repair program. S2 supplies the pure type
`Outcome A`. A checker refusal produces no value of this type.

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
formation rules. The [S3 tests](test/s3/) check computation and
refusals for each former. The guest can define functions, aliases
and laws using these types. It cannot add a new family.

`Cell A` is the free monad on one unary mark of order two.
`CoCell A` is its right adjoint with the dual laws. In `Quot A` the
observer reads the full value of type `A`. Agreement is a path of
readings. `descend` checks that a function respects agreement at all
representatives. A product reading checks several observations at once.
The dual focus carries a site with its program, scope and type.

For base data, each operation exposes its label and all its fields
at their checked types. Only marks disappear. A recursive field
already holds a class. `realize T` consumes a marked representative of
the known presentation `T`. An unknown data signature, a missing field
or a change of index cannot pass this rule.

S2 implements the Dedekind kernel. The [prelude](domain/domain.lang)
constructs `ua` with Glue and proves univalence by contracting every
fiber of the map from equality paths of small types to equivalences.
`Trunc1 A` has a point and a squash path. Both `fold` and dependent
`elim` compute on those constructors. The path rule is local to
this family. S2 uses the following two dimension sorts.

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
  substitution. Write `d0`, `d1`, `neither`, `both`, `dMeet`, `dJoin`
  and `reverse`. Use `dir0` and `dir1` for the two endpoint faces.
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

Write `i0`, `i1`, `meet` and `join`. Faces `is0 i` and `is1 i`
restrict equality positions. A system covers its declared face,
agrees on every overlap and meets its cap. Transport takes a family
and checks constancy on its specified face. Equality of endpoint
types alone cannot erase transport around a loop.

The [kit matrix](formers/tcc-wasm.md) describes the historical seed.
The [current profile](docs/KERNEL.md) checks a closed prelude.
The [presentation table](docs/FORMERS.md#the-data-presentations)
includes every built-in data carrier and the closed family signatures.
Core functions, universes, paths, Glue and local truncation retain
their kernel rules.

## 4. Structures and typed grammar data

Under the [language contract][contract] and [M3][m3], a grammar is
typed data. Loading a new pattern needs no compiler change. A rule
constructs an edit. It carries typed variables, repeated bindings,
scope and type constraints, applicability conditions, edit cost and
originating commits. Every carrier must meet section 3. The
[S11 guest](targets/mine.lang) implements these carriers for one
small Rust fragment. Its [history and replay contract](docs/M3.md)
fixes the supported syntax, guards, order and limits.

In [M0][m0] the [example](examples/bounded.lang) maps one function
over a list of six `CmpOp` values. In both M0 and [M1][m1] use
`<`, `<=`, `>`, `>=`, `==`, `!=` in that order. Count the unchanged
baseline once. Each M0 plan links the operator to its exact edit.
Application replaces the token inside the frozen declaration bytes.
The candidate carries a path over the dependent pair of that result
and its pending check. It cannot substitute a different destination
or a different obligation. For every search (M1 to M6),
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

These are contract signatures. The [prelude](domain/domain.lang)
supplies the eight base forms plus the supporting types `Ty`, `Revision`
and `Outcome A`. The guest writes the language and program indices
explicitly. `Transformation` has type `Type 1` at fixed indices. The
other seven base forms have type `Type 0`. The second table includes
M0 support, S11 grammar data, S12 requirements, S13 trials and
future budget and run-outcome types. Fix a target language `L`.
The design writes `T`
for a target type. Write `Ty L` for
the domain of that index. The first table lists the eight base contract
types from the [language contract][contract]. The second table names
derived and supporting domain types required by the design and S1
rulings; they add no independent formation rules. The kernel supplies a
closed set of repair types.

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

`Step L P Q` retains the proposed `Edit L P` and the receipt for the
checked transition to `Q`. Its constructor and those for `Location`,
`Expression` and `Satisfies` are private. The guest may quantify over
such inputs and use their observations. The embedded domain supplies
the fixed M0 site and two scoped arguments in `m0Inputs`. Its
`compareBound` requires those arguments in order at the same program,
scope and type. Only these two domain declarations can construct
the corresponding location or expressions. No guest, stored definition
or prelude declaration can issue a step or satisfaction receipt.
The external adapter still has to validate actual Rust inputs.

Each transformation exposes one action on arbitrary indexed
interpretations (`Action L F`) of checked steps. Identity and
composition compute on that action. The [history example](test/s3/history.lang)
recovers the entire sequence, preserving the edit and evidence at each
edge. Relative to a stated observation `(F, act)`, `Reversible` requires
a reverse transformation and both composite equations on `F`, and
`Independent` requires a path between the two sides of the square on
`F`, without erasing the step history of `Transformation`.

### Supporting domain types

| Type | Meaning | Design |
|---|---|---|
| `Ty L` | Target type used to check operands and replacements. | [Contract][contract], [M0][m0] |
| `Revision L` | Exact source revision linked to `Program L` via `revision : Program L -> Revision L` and pinned in adapter bindings. | [Contract][contract], [Source binding][bounds] |
| `CmpOp` | Six comparison tags. Spelling and iteration order are explicit. | [M0][m0] |
| `Digest32` | A byte string with a path proving its shape is 32 octets. The outside checker establishes content. | [Source binding][bounds] |
| `Pending L P e Q S` | The remaining obligation at proposal `e`, its exact endpoints and specification. | [M0][m0] |
| `ExtractErr` | Missing artifact, invalid site or failed operand rebinding. | [M0][m0] |
| `Budget` | Checked budget value bounding search and recursion for totality (ruling 5). | [Architecture][arch], [Search][bounds] |
| `Obligation L S` | A pre-synthesis or open claim under specification `S` in language `L`, carrying its source, observations, assumptions, quantifiers and checking method without fixing a destination `Q`. Candidate-bound discharge is recorded separately against `Q`. | [M0][m0], [M4][m4] |
| `RunOutcome L P S` | Future indexed run result composing with prelude `Outcome A` to carry typed failures, candidate evidence and any remaining open `Obligation L S` items. | [Architecture][arch], [Laws][laws] |
| `Grammar L`, `Rule L` | Typed generative rules with the guards and provenance in section 4. S11 specializes both to Rust. | [Contract][contract], [M3][m3], [Rust grammar](docs/M3.md) |
| `Duty s`, `Reviewed s` | A cited obligation and a nonempty list of such obligations in issue order. | [M4](docs/M4.md) |
| `Observation q s` | A record digest and a table of returns or panics indexed by the Rust program and specification. | [M4](docs/M4.md) |
| `Prior p` | A historical change with times and optional ancestry and exclusion records for the base. | [M5](docs/M5.md) |
| `Schedule p s` | Ordered contexts, a profile digest and at least one obligation under the same specification. | [M5](docs/M5.md) |
| `FollowUp p e q s` | A decision with the pending claim for this edit and destination. | [M5](docs/M5.md) |

The [full synthesis goal][contract] for `P` and `S` is
`Sigma (Q : Program L). Prod (Transformation P Q) (Satisfies Q S)`.
M0 fixes the observation and harness digest in `Obligation L S`.
The specification pins the law and assumptions. The open result has
no constructor for successful validation. An incomplete outcome
retains its open obligations. Label each result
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
table reproduces those abstract contract signatures; in the
[prelude](domain/domain.lang), guests supply all indices explicitly
(`identity l p`, `compose l p q r f g` and `replace l p g t loc expr`),
and the checker verifies that those indices agree.

| Operation | Contract signature | Design reference |
|---|---|---|
| `identity` | `(P : Program L) -> Transformation P P` | Leave the program unchanged. [Contract][contract], [M0][m0] |
| `compose` | `Transformation P Q -> Transformation Q R -> Transformation P R` | Follow the first checked edit by the second at the same intermediate revision. [Contract][contract], [M0][m0] |
| `replace` | `Location P Gamma T -> Expression Gamma T -> Edit P` | Propose a replacement in the exact scope and type of the site. [Contract][contract], [M0][m0] |

Turning a proposal into a `Transformation P Q` requires application
to the exact revision and validation of the destination. Establishing
`Satisfies Q S` requires separate evidence for the specification.

### M0 law schemas

The [composition laws](test/s5/category.lang) and the
[comparison laws](examples/bounded.lang) implement these [M0][m0]
schemas. Each `L` ranges over supported target languages. `pair` and
`pack` introduce products and dependent sums. The guest interpreter
`applyChecked` starts with the actual input. An action receives the
current program, source, applied edit and receipt. It cannot read
the destination index. `applyOne` checks a nonempty history.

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

In the checked example, `Accepted` requires an actual step, a path
linking the transformation and proposal to that step, and a path
linking the input, destination, site, requested expression and raw
readback to one grammar rule. The readback comes from a separate
provider by receipt. No premise supplies an inferred result.
`extractAt` inspects the fresh tree and bytes. It checks scope,
configuration, token, both names and both operand types. `Rebinding`
requires syntax correspondence at the source scope. `preservation`
compares the complete `Sum ExtractErr (TypedExpr ...)`. The Rust
instance `atBounded` is conditional on a checked step for the edit
and the provider's raw readback. `readWritten` also computes on
all six concrete spellings without a step.

The unit and associativity paths must respect the admitted observations
of the transformation quotient, including deterministic application.
They must not be manufactured by erasing the source binding. Inverses
and commutation are deferred until reversibility or independence has a
witness, as the design requires.

Write executable laws first and confirm the intended refusal. Then
implement and rerun the matching checker until the laws pass. Use this
checkout's `build/langc check --json FILE` for repair-lang and
the Errand checkout's `build/langc check --json` for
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
limits. For Lean, [M6](docs/M6.md) binds the compiled dependency
graph to declaration and syntax ranges, re-elaborates the edited
source and checks the changed declarations with the Lean kernel.
These boundaries come from the design's
[implementation boundaries](design/DESIGN.md#implementation-boundaries).

Execution proofs establish the repair-lang run over committed tool
inputs and outputs. They do not establish that Tree-sitter, Charon, a
compiler or another outside tool is correct. Evidence about a target
program must state that trust boundary and its supported semantics.

### Issue-based localization (S10)

[M2](docs/M2.md) takes issue prose and a directory of independent
Rust library roots. Its public query has no function, site or expected
answer field. The cleaned query and syntax chunks feed BM25, path and
symbol matching, source embeddings and two hops of typed dependencies.
A cited path is a separate observation from a discovered path.
A display order cannot break a score tie. No evidence or several
best anchors yield no edit.

The revision is the SHA-256 of the ordered path and source frames.
For each unit keep the file, chunks, LLBC, graph and its checked
projection on that revision. A reference identifies the declaration,
node kind, half-open byte ranges, token, file and subtree digests.
Regenerate the graph from the retained LLBC and replay the ranking
on a fresh source scan before binding. Require the exact same ranking
input and report. Before each application require the source set and
bindings again. The M1 adapter must rediscover that one comparison
and read back the result. Refuse stale data and unsupported sites.
Extract each proposal afresh, even the unchanged one.

The [guest](targets/locate.lang) indexes sites by program, context
and comparison operands. Admission needs evidence for both revision
equalities and the rebound site. The external parser, extraction,
scores and digest checks are trusted readings. Routing preserves the
open obligation and the existing grammar. It grants no proof status.
Only the separate frozen M1 checks can judge the plant's three pairs.
Read labels after ranking and replay. Count file, definition and exact
node recall separately, including misses and refusals. Keep planted
and synthetic results separate from any held-out evaluation.

### Mining and transfer (S11)

Freeze the ordered history before transfer. Each allowed change has
a parent, a commit, a timestamp, a Rust path and two source digests.
Verify ancestry at the pinned tip and the strict cutoff. Keep the
complete earlier pairs for replay. No target, answer, evaluation
patch, verdict or later change enters mining. Use the same sample
for the historical shape baseline.

Require clean parses and a unique alignment in both directions.
Abstract identifier and literal occurrences by kind and equality.
The right side may use only bound operands. Keep every origin with
both byte ranges. Order rules by increasing edit cost, decreasing
distinct commit count and ascending canonical pattern bytes. Replay
the training packet and require the exact typed grammar before use.

At the target, bind the path, source, profile, declaration, subtree
and parameter uses again. Check scope and type before matching.
`Picked` relates the first match and the rest of the list to the
whole grammar. `fromGrammar` constructs a replacement under the
checked location and expression inputs and carries the outstanding
obligation. A stale site cannot issue an edit. Require agreement with
the reparsed candidate. For the planted case, also require the exact
M1 operation, fresh observations and an independent diff readback.
Report unmatched, unsupported and exhausted cases as unresolved.
No new rule grants a certificate or changes the S7 program.

### Reviewed requirements (S12)

Apply the [M4 contract](docs/M4.md) before requesting an edit. Keep
examples, tests, preservation and invariants distinct from proposed
solutions. The only permitted model output supplies a return for a
cited question. Require an explicit decision on each proposal.
Require exact approval of the complete review and its input hashes.
Refuse an empty review, any unresolved line or a contradiction.

In the [guest](targets/requirements.lang), a `Duty s` links the
obligation for the joint law to a citation and one typed demand.
Each quantifier ranges over a single pair of u32 inputs. Only a
nonempty `Reviewed s` supplies a list of demands. For correction,
compare with the required word. For preservation, compare with the
observed old word. A panic cannot supply an old word. Check each
invariant on the returned word. Missing or duplicate readings fail.

Freeze the old observations, statements, interpreter, ordered calls,
assumptions, source, tool identities and compiler settings. Check
the old revision first. Require a failure at `lawBounded` that agrees
with the reported unmet duties. The only writable site is the
comparison in a private Rust copy. Bind observations to the actual
program and frozen specification. A mismatch at `checkEvidence`
invalidates the run. It cannot count against a candidate.

Keep each failed duty open. Require a unique passing row, a fresh
check of its applied diff and agreement on replay. Report a witness
for an ambiguous result when the sampled calls distinguish the rows.
An accepted result is a checked observation on the stated inputs.
It supplies no `Step` or `Satisfies` witness.

### Held-out trials (S13)

Use the [M5 protocol](docs/M5.md). Join a query to its exact base,
title, body and creation time by issue ID. Check the snapshot and
all membership bits. Count an overlapping issue once per report.
Retain ungraded issues, missing inputs, unsupported cases, exhausted
budgets and abstentions in the full counts. Never count the plant.

Before deriving a rule, check that the change is reachable from the
base. Require its commit and closure times to precede issue creation.
Exclude withheld changes even under another issue ID. Keep answers,
reference edits, grading labels and evaluation tests out of search.
Separate issue observations from proposed fixes. Require an explicit
review bound to the law, its assumptions and all search inputs.

The [guest](targets/evaluate.lang) shares one schedule across seed,
mined and combined grammars. Vary the specification frontend in a
separate dimension. A missing review admits no trials. Keep location
order, edit costs, bounds and checker fixed. Record unsupported inputs
separately from a completed enumeration with no acceptable edit.
Neither synthesis nor validation may request generative inference.

For each supported trial bind the source, guard, operands and rule.
Reparse the result. Check vocabulary membership before interpreting
the two guards on the [reviewed probes](m5/endpoints.lang). Only a
mismatch at `positiveEndpoint` is a counterexample to this claim.
Replay the plans, edits, programs and decisions. Apply each distinct
diff at the base, check the resulting bytes, build and run independent
tests. Keep the full Rust obligation open. A path or shape hit, a
finite guard check and a native test each have different scope.

### Coordinated guard edits (S14)

Use [M6](docs/M6.md) on a pair of reviewed sources. Give the starting
decision and the decision after a completed request separate meanings.
A positive endpoint must be visited. Zero must never be requested.
The checked domain includes both decisions, finite visit sequences and
the next unvisited height when a window runs out.

Start from the compiled dependencies of `route`. Require two direct
helpers in both sources. Bind names, types, variables, expressions and
tokens to their declarations, exact file bytes and revision. For Lean
use the declaration ranges in the elaborated environment, canonical
syntax ranges and a kernel term of the right type. Use the Rust parse
tree and independently read the new LLBC. Replace only disjoint tokens.
Rebind both sources after every edit, even when a graph is unchanged.

Keep section 6's review boundary. Freeze the complete profile before
the first trial. Enumerate all 36 distinct pairs in edit-cost order.
An unchanged control must fail at `againstRequest`. Compare each plan
across the applicable backends. Only an agreed concrete mismatch
refutes this finite claim. A tool error, stale binding, unsupported
operation, exhausted budget or disagreement leaves it open.

Issue a plan and a unified diff only for a unique passing pair. Apply
the diff to fresh originals and check both destinations again. Replay
in a new directory. Retain evidence for every trial. Keep independent
tests and general proofs outside search. Never count this authored
fixture as a held-out repair.

## 7. Store, targets and execution evidence

### Checked updates and snapshots

The [format 1 store](docs/STORE.md) uses SHA-256 with the tag
`sha256:`. It hashes the checked type, body and resolved inputs
under the checked library digest. The inputs retain references that
can disappear during computation. Bound variables use de Bruijn
indices. Program references use definition hashes in both forms.
Names are metadata. A rename changes one indexed row regardless of
caller count. All aliases of one hash move together on replacement.
Text is input. The store reconstructs the canonical declaration
view that `langc fmt` prints. S8 and S9 each selected
SHA-512 for commitments and proofs. A public claim
may bind the tagged store digest directly or rehash the canonical
bytes with the chosen proof hash. Neither changes a stored identity.

An update takes one SQLite write transaction. Resolve against the
committed graph, including type dependencies. Reuse verified typing
for unchanged types and check changed bodies and transitive callers.
Run every affected test, contract and proof. The store checks both
marked laws and ordinary path proofs. Pin frozen laws, the harness
and mined grammar definitions by content hash. A change through a
dependency also breaks a pin. A failure reports its check and
definition and rejects the transaction. Recheck the actual stored
rows from scratch before commit. An open specification stays open.

Readers query one complete revision for types, direct callers,
transitive dependents, matching signatures, pins and obligation
status. Export with `snapshot`. It verifies a closed, standalone
SQLite file against the committed read transaction before publishing
it at a new path. The [S1 probe](docs/VALIDATION.md#sqlite) found
that a copy of a live main file could pass an integrity check while
missing a commit in its write-ahead log.

### Compilation targets

S2 emits a standalone scalar module with no imports. S7 additionally
compiles the [checked comparison search](docs/TARGETS.md) with
`langc targets PROGRAM DIRECTORY`. The shared library stops before
the fixed-site definitions. Check the guest, its law dependencies,
the exact six-rule budget and the compiler's open boundary laws before
erasing any proof. Run the scalar safety gate. Refuse an unsupported
residual, unchecked label or unbounded reply.

Emit three modules with one explicit total lookup each. Search reads
12 proposal fields. Apply-and-check reads eight fields for authorization
or receipt validation. Replay reads 16 fields for the stop, scope and
both six-row results. Each field is a full 64-bit word. Check every
byte, including both branches, indices and signatures. Refuse a trap
even in a dead arm. The [interface and limits](docs/TARGETS.md#module-interface)
fix the wire order, typed outcomes and resource bounds.

Generate a verification program for the Errand checker from the
same decisions. Keep all external effects bounded and in Errand.
Compare the two targets on the same frozen inputs, including refusal
controls. Repeat the search in full. Check order, filters, deduplication,
unchanged count, each application and its checks, stop reason, selection
and verdicts. Preserve the source and destination indices, tags, operand
bindings and evidence scope through the linked rows. Retain all guards.
The [plan, diff and evidence trace][bounds] are output data.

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

S8 and S9 share the [RXT1 private trace and public statement](docs/EXECUTION.md).
Bind the exact program, library, guards, emitted artifacts, frozen law
inputs, tool transcript and ordered constraints. The paired recorder
issues separate pins for [STARK with FRI](docs/STARK.md) and
[Ligero](docs/LIGERO.md) over identical bytes. Obtain each expected
pin from the trusted checker and indexer before proving. Keep the two
hash domains, randomness, fixed commitments and spent markers separate.
Each index permits one proof. Record again to repeat either backend.

The matching public verifier must consume its entire pin, claim and
proof and accept the expected verdict. Track the two results separately.
Recording, private replay, proof generation and acceptance by the other
verifier leave that result pending. A calibration index cannot establish
execution of a program.

The current profiles cover a bounded scalar export, a checked role
call or a complete pair of S7 passes. A single role can report failure
or an exhausted budget. Keep failed claims open. Refuse unsupported
entries, partial searches, unbound records and over-limit traces.
The bounds, trusted preprocessing and hash-model assumptions apply to
every verdict. The proof checks repair-lang on committed values.
Rust, extraction, host tool correctness and law adequacy stay outside.
The SHA-512 proof profile leaves all SHA-256 store identities intact.

### Compiler interface and adoption (R9)

Use the TinyCC-built `build/langc` from this checkout. S15 adds
local tools under the [adoption brief](design/ADOPTION.md). The
[skill](SKILL.md) gives four graded examples. The [token study](docs/TOKENS.md)
measures source length for three functions and reports the cost of
their laws separately. S16 adds discovery, funding, a priced
HTTP check and usage measurement. The compiler and stdio tools
remain available without a receipt or a network connection.

#### Canonical source

`langc fmt FILE` prints the [format 1 declaration view](docs/STORE.md)
to stdout without opening a database or modifying the file. The unit
of canonicalization is the resolved term. Each resolved node has one
printed form: `Sigma` and `*` print as `(x : A) * B`, consecutive
lambdas coalesce into one `fun` header, and parentheses appear only
where precedence or associativity requires them. Prefix `meet`/`join`
on `I` and infix `/\`/`\/` remain distinct resolved-term spellings
(`meet a b` vs `a /\ b`, `join a b` vs `a \/ b`) to keep format 1
encodings and hashes unchanged. Numerals use decimal without leading
zeros. Each declaration ends in LF. Whitespace and line comments
beginning with `--` are discarded. Empty or comment-only input prints
zero bytes.

Keep top-level names, order, aliases, binder groups and the `law`
marker. For a reference by content, print the first earlier name for
the hash. Choose the first fresh `sNv` prefix starting at N = 0 and
append the binder level. Preserve the special anonymous glue binder.
Canonicalization leaves computation to the evaluator. It does not
identify different resolved inputs merely because they reduce to
the same value.

Check the original through the scalar target. Restore the resolved
terms, print into a bounded buffer, then compile that buffer afresh.
Require the same names and marks, domain, library, seal, dependency
edges, resolved type and body, checked cores, signatures and object
keys. Refuse before printing source on any failure. Both inputs must
fit the [kernel limits](docs/KERNEL.md), including 1 MiB per source.
The view also has the store's bounds, including 512 bindings and
255 bytes per top-level name. A successful second format prints the
same bytes. `langc fmt --check FILE` writes no source. It requires an
exact byte match and reports `FMT_DIFF` for a valid noncanonical file.
Canonical source has no comments. A commented example such as
`examples/bounded.lang` checks and still reports `FMT_DIFF`. Run
`langc fmt` on such a file only when its comments can go.

#### Checker report

`langc check FILE` prints `ok` on success. `langc check --json FILE`
uses the same checker, lowering and module validation. It prints one
JSON object followed by LF. For example, on `examples/checked.lang`
it prints

```json
{"schema":"repair-check-v1","ok":true,"counts":{"parsed":4,"typed":4,"laws_discharged":2},"diagnostics":[]}
```

| Count | Meaning |
|---|---|
| `parsed` | Complete program declarations. Whole-file lexing precedes parsing. A lexical error leaves zero. A parse error keeps the complete prefix. |
| `typed` | Program definitions admitted by the checker. Checking starts after a complete parse. Stop before the first rejected definition. |
| `laws_discharged` | Typed definitions whose checked type concludes in `Path` or `PathP`, including aliases and dependent parameters. Count each qualifying definition once, with or without `law`. |

Exclude the embedded library from every count. A later lowering or
target refusal can leave all three counts intact. Read `ok` and the
exit status. A proof covers its exact statement. Concrete examples
only cover their inputs. A returned flag, an open `Specification`
or a pending external obligation cannot discharge a path by itself.
The report neither changes store roles nor performs a repair run.

An ordinary definition can use type aliases that span multiple
scopes. The reporter observes the final checked type in a separate
arena with fresh evaluation fuel. Marked laws and store admission
retain their original scope check. If the reporter itself exhausts
a bound, it sets `counts_complete` to false. Treat the proof count as
a lower bound. A prior refusal retains its status and first diagnostic,
followed by the reporting error. Otherwise reporting failure exits 2.
When the field is absent, counts cover the full checked prefix.

On refusal keep the plain diagnostic on stderr. The report gives
`ok: false` and the first diagnostic with `code`, `def`, `line`,
`col`, `message` and `hint`. Locations use one-based lines and byte
columns for a token or the enclosing declaration. Zero means unknown.
A dash stands for a missing definition. Diagnostic strings escape
control and non-ASCII bytes as `\u00xx`. Hints are advice. They
cannot bypass the checker. The file commands exit 0 on success, 1 on
refusal or a formatting difference and 2 on usage or I/O error.

#### Stdio

`langc mcp` serves the [MCP stdio subset](docs/MCP.md). Its
`check`, `check_json` and `fmt` tools take inline source and use the
same checked path. Protocol errors and tool refusals are distinct.
The server exposes no store, execution, search or network operation.

#### Discovery and a paid report

[server.json](server.json) describes the stdio command and manual
setup. [llms.txt](llms.txt) links to the tools, limits and support
channels. [FUNDING.yml](.github/FUNDING.yml) and the
[funding manifest](funding.json) identify the same optional sponsor
destination. Sponsorship does not authorize a report.

The separate TinyCC [HTTP service](docs/HTTP.md) binds IPv4 loopback.
[POST /v1/check](openapi.json) takes exactly one JSON string field,
`source`, up to 1048576 decoded UTF-8 bytes. A valid unpaid request
receives HTTP 402 with the operation, method, path, currency, amount,
unit, refusal policy, scheme and mode. The price is USD 0.01 for
one complete `check_json` report. HTTP 200 returns the accepted report.
HTTP 422 returns the refused report. Read the overall status even
when the checked prefix contains discharged laws. Example results
and open obligations keep their original scope.

The host trusts a private operator ledger of prepaid receipts.
It checks the amount, operation and expiry and reserves a fresh key
under a writer lock. A complete report commits one use before the
reply. A reused eligible receipt or key gives 409. Invalid requests,
quotes and incomplete checks cannot redeem a receipt. A lost reply
after commit can consume a use. The service stores no copy to replay.

Report aggregate requests, outcomes, repeated keys, committed uses
and write failures separately. Preview and fixture traffic have
null live counts. Settlement is unobserved in every mode. Keep
source, identifiers and secrets out of the usage report. The
[guest laws](test/s16/use.lang) cover the decision given admission
and completion. They do not establish payment or delivery.

## 8. Host, validation and current evidence

TinyCC builds this checkout's `build/langc`. See [PIN](PIN) and the
[S1 probe](probe/CAPABILITY.md). The original sample could trap on
overflow. S2 refuses those inputs and checks the guarded version
against an independent calculation. The [validation notes](docs/VALIDATION.md)
list the checker, Wasm and resource tests. S1 tried the six Rust
operators by hand at a supplied site. M0 checks all six proposals
and their model laws. It refuses mismatched operands, scope and
revisions in [separate controls](test/s5/refuse/). The
[fixture check](test/s5/source.c) compares the declaration, parameters,
uses, digests and six outputs against the supplied bytes.

For [M1][m1], use the [planted input and frozen law](test/fixtures/m1/README.md).
Pin the source revision, compiler configuration, harness, observation
bindings, laws, assumptions, grammar order and budgets before search.
Supply the broken file, the function name, the laws and the seed
grammar. Withhold the original source, provenance, expected answer,
edit location, M0 model, solution diff and earlier candidate artifacts.

Confirm failure at `lawBounded` before the six rows. Locate the site
in the function's source tree. Try `<`, `<=`, `>`, `>=`, `==`, `!=` in
order, counting the unchanged input once. For each row start with a
fresh copy, reparse the destination, check the bindings, run Charon,
rebuild the LLBC graph and run the unchanged driver. Read the LLBC
bodies even when graph hashes agree. Bind each external observation
to its operation, candidate, profile, claims and harness. A tool
failure cannot discharge or refute the claim.

Require only `<` to pass and the other five to fail at the same law.
Emit the selected typed edit, unified diff and evidence. Apply the
diff to a fresh broken copy and check again. Replay the entire search
from clean inputs. Compare every operation, candidate hash, reading
and verdict, the selection and the applied diffs.

The [S6 reference](docs/VALIDATION.md#s6-rust-search-and-replay) and
[S7 targets](docs/VALIDATION.md#s7-compiled-repair) met these checks
for (4, 8), (9, 8) and (4294967295, 4294967295). The result
depends on the [external tools](docs/M1.md#trust-and-limits). It
gives no proof for other inputs. Exclude this case from benchmark scores.

## 9. S1 decisions and remaining work

The [14 decisions of 2026-12-15](docs/PLAN.md#12-s1-rulings) settle
the S1 questions. The remaining choices have explicit checks.

- O1. S2 checks the two sorts, mixed substitutions, filled inversion,
  Glue, univalence and local truncation here. The port replaces
  Errand's internal `ival_neg` with endpoint faces and positional
  transport. The Wasm writer and byte scanner enforce section 2
  for the bounded profile. Every later extension must preserve it.
- O2. The [S3 data rules](docs/FORMERS.md) give the observers,
  eliminators and evidence for the admitted formers and twisted finite
  monoids. Future data must pass the same checks.
- O3. S4 pins SHA-256 for store format 1. The [database checks](docs/VALIDATION.md#s4-checked-store)
  cover independent readers, failed obligations, rollback after SQL
  writes and an isolated copy of a snapshot.
- O4. Section 5 fixes the levels for the current repair types.
  [S7](docs/VALIDATION.md#s7-compiled-repair) compares Wasm and Errand
  on the same six M1 edits, including the unchanged row, and on
  refusal cases. Check new signatures and levels with examples.
  Repeat the comparison when the grammar or target encoding changes.
- O5. Measure proving and verification costs before choosing hash
  functions for commitments and proofs. S16 resolves ruling 14 at
  [USD 0.01 per complete check report](docs/VALIDATION.md#s16-discovery-and-usage).
  That price covers no proof generation.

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
| [M5](docs/M5.md) | S13 | Compare grammars on held-out changes with history cutoffs, independent tests and separate issue reporting. |
| [M6](docs/M6.md) | S14 | Re-elaborate Lean repairs, check them natively and compare supported backends. |
| [Adoption (R9)](design/ADOPTION.md) | S15 | Ship `langc fmt`, `langc check --json`, `SKILL.md`, TinyCC-built `langc mcp` and a measured token comparison with Python and Rust. |
| [Discovery and funding (R9)](design/ADOPTION.md) | S16 | Check discovery and funding files, the HTTP 402 offer, report parity, one-use receipts and aggregate usage. |

[arch]: design/DESIGN.md#architecture
[contract]: design/DESIGN.md#the-language-contract
[laws]: design/DESIGN.md#laws-and-evidence
[bounds]: design/DESIGN.md#implementation-boundaries
[m0]: design/DESIGN.md#m0-define-the-minimal-repair-domain
[m1]: design/DESIGN.md#m1-close-the-proof-loop-on-rust
[m3]: design/DESIGN.md#m3-generate-the-grammar-from-history
[m4]: design/DESIGN.md#m4-compile-issue-requirements-into-laws
