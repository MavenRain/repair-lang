# repair-lang plan

S1 set the contract and recorded the decisions of 2026-12-15.
S2 checks the [kernel](KERNEL.md) and emits bounded scalar Wasm.
S3 checks the [data formers](FORMERS.md) and indexed repair types.
The [validation notes](VALIDATION.md) separate these checks from
the reference checkers, database probe and Rust fixture. S4 adds
the [checked store](STORE.md). S5 checks [M0](M0.md) for one comparison
in `bounded`. Automated Rust search and replay remain due at M1.

Words used here:

- "The design" is `design/DESIGN.md`. "The adoption brief" is
  `design/ADOPTION.md`. Both are frozen.
- A "target language" is the language of the program under repair.
  The design starts with Rust and adds Lean.
- A "compilation target" is an output of the repair-lang compiler.
- M0 to M6 are the milestones of the design. S1 to S16 are the slices
  of this plan.

## 1. Requirements and fixed choices

| Id | Requirement |
|---|---|
| R1 | The compiler refuses every program that could cause a run-time error. |
| R2 | TinyCC is the host compiler. |
| R3 | The only type formers are first-class finite observational quotients of cell monads and their duals. The kernel is univalent, Dedekind and cubical. It keeps Glue, computational paths and local truncation. Twisted intervals are the computational interval. Twisted finite monoids give bidirectional observation. |
| R4 | The domain is the design: a typed edit plan, a unified diff, and evidence or an explicit unresolved result for every obligation. |
| R5 | The owner selects the compilation targets by multiple choice. |
| R6 | Every execution is zero-knowledge provable with post-quantum security and no lattice assumption. |
| R7 | Typed, resolved and checked definitions are in one portable file. A hash identifies each definition. Names are metadata. A rename costs constant time with respect to callers. Text is input. |
| R8 | An update is one checked transaction. Typing is reused for unchanged types. All affected tests, contracts and proofs must pass. Diagnostics and queries are precise. |
| R9 | The adoption brief: one canonical form and `langc fmt`, `langc check --json` with fix hints and progress counts, a `SKILL.md` with 3 to 5 graded examples, `langc mcp`, `AGENTS.md`, a README table, a token comparison with Python and Rust, discovery entries, a price in the 402 response, and funding files. |

Choices that the owner made on 2026-12-15:

- Name: repair-lang.
- The compilation targets are Wasm and an Errand verification
  program. Section 2.6 gives their roles. Lean stays a target
  language of M6.
- Proofs: a hash-based STARK with FRI first, then Ligero over the same
  trace.
- The seed commit is public. The approval covered that commit only.

Choice made in S0 without a question: the seed is the lang-template
`tcc-wasm` kit.

## 2. Design decisions

The decisions in [section 12](#12-s1-rulings) govern the work below.
[SPEC.md](../SPEC.md) gives the types, laws and refusal cases.

### 2.1 The interval

Use two kinds of dimension. Equality dimensions form a bounded
distributive lattice with endpoints 0 and 1, meet and join. There is
no reversal operator on this interval. Invert a path by filling a
square. Use equality dimensions for `Path`, `PathP`, Glue, univalence,
composition and transport. Keep local truncation.

A directed step pairs its forward and backward observations.
Reversal exchanges the two observations. A `Transformation P Q`
describes a directed step. Swapping observations gives no proof that
the edit can be undone. Mixed substitution must preserve both sorts.

### 2.2 Kernel and target port

S2 ports the pure kernel, checker and syntax from Errand `4c93b48`.
Vigil `2bf102b` supplied reference examples for the two sorts.
In Errand, `ival_neg` reversed equality positions in transport,
Glue and derived paths. In this port, endpoint tests build faces.
Fillers and transport take explicit start and end positions.
The checker verifies coverage, overlaps, caps and both ends of a
path. Reversal is available only on directed observations.

The prelude builds `ua`, its computation rule, both inverse laws and
a contraction of every fiber of `pathToEquiv`. The eliminator for
`Trunc1` computes at points and over the squash path in its exact
family. These claims have [local tests](VALIDATION.md).

The pinned Errand version had removed the Wasm writer and its
scanner test. S2 adapts the total IR and target interface, specializes
closed computations and emits only bounded scalar entries. The new
byte scanner rejects anything outside that profile, including calls,
loops, memory operations, imports and unguarded division.

### 2.3 Type formers and indexed types

The contract requires a closed set of indexed repair types. S2
already refuses guest inductive and coinductive families. Every
data type must use a first-class
finite observational quotient of a cell monad or its dual. This
includes naturals, lists, byte strings and syntax trees, even when an
adapter supplies them. An eliminator must respect agreement under all
admitted observers. The observations must preserve the distinctions
needed to check revisions, scope, target types and evidence.

Present checked transformations as composable edits modulo admitted
observations. The identity, units and associativity hold in this
quotient. Neither commutation nor an inverse is available without a
witness of independence or reversibility. On the dual side a location
focuses a program at a site in its scope.

### 2.4 Safety and outside tools

Every repair-lang program must be total. S2 admits structural folds
and closed iteration budgets. Search must carry its own checked
budget. Errand owns effects. The prelude separates failed extraction,
unsupported semantics, exhausted budgets, stale revisions and tool
refusals as typed outcomes. Preserve open obligations.

### 2.5 Execution and privacy

An execution is a run of the compiled program on committed inputs.
Its trace covers typing and composing edits, interpreting the grammar,
enumerating candidates and checking observations against frozen laws.
Commit the inputs and outputs of outside tools as data. Each evidence
record states that the execution proof leaves tool correctness outside
its claim.

Keep the source and candidates private. Show only hashes, law digests
and verdicts in the public proof. Retain the inputs needed for private
replay. Measure proving and verification costs before choosing hash
functions for commitments and proofs.

### 2.6 The two compilation targets

The S2 scalar writer emits one standalone module without imports.
It uses no trap instruction, allocator, switch default or trailing
exit trap. Scalar flags have a total decoding on arbitrary host words.

[S7](TARGETS.md) emits separate Wasm modules for search, apply-and-check
and replay. Each imports one total lookup of a fixed record. The byte
reader checks the import, signatures, resource bounds and both arms
of each branch. The modules have no trap instruction.

The generated Errand verifier runs a fresh search on the same inputs.
It compares all six proposals, the checks on each copy, the stopping
reason, verdicts and applied diff. The [M1 comparison](VALIDATION.md#s7-compiled-repair)
covers three input pairs. Tool failures leave obligations open.

### 2.7 The M1 fixture

Keep the [planted Rust input and unchanged claims](../test/fixtures/m1/README.md)
in this repository with their provenance. They come from
`rust-llbc-graph` at `d060dd3`. Only the comparison in `bounded`
changed. The original six-candidate runner was not located. S1 used
the existing proof driver directly on six supplied candidates.
[Validation](VALIDATION.md) records the bounded results. M1 must
locate the site, emit a diff and replay from a fresh broken copy.
Keep this example out of benchmark scores. The separate Lean fixture
is in `lean4-olean-graph` at `f60c998`.

### 2.8 Store and order

Build the SQLite definition store after the kernel and formers,
before M0 and M1. An explicit snapshot is the single portable file.
A copy of the main file alone can miss committed changes in a live
write-ahead log. See [the transaction rules](#6-database-and-transactions-r7-r8).

## 3. Minimum base types and operations (R4)

From the language contract of the design. Base surface syntax is ported
from Errand (ruling 2). S3 fixes the explicit-index surface forms and
universe levels for the eight base repair types (`Transformation` in
`Type 1`, the other seven in `Type 0`) and core operations in the
[prelude](../domain/domain.lang). S5 adds the comparison grammar and
open obligations for one [checked example](M0.md). Budgets, full run
outcomes and general grammar types remain for later slices.

| Type | Meaning |
|---|---|
| `Program L` | A program in target language `L`. |
| `Context P` | A scope in program `P`. |
| `Location P Gamma T` | An editable site of type `T` in context `Gamma`. |
| `Expression Gamma T` | A replacement that is valid in that context. |
| `Edit P` | A proposed edit of `P`. It is not checked yet. |
| `Transformation P Q` | A well-formed edit from `P` to `Q`. |
| `Specification L` | Required observations and assumptions. |
| `Satisfies Q S` | Evidence that `Q` satisfies `S`. |

Operations: `identity : Transformation P P`,
`compose : Transformation P Q -> Transformation Q R -> Transformation P R`,
`replace : Location P Gamma T -> Expression Gamma T -> Edit P`.

Rules from the design that the types must keep:

- A proposed edit and a checked transformation are different types.
- Revisions, scopes, expressions, outcomes and evidence have their own
  types. No text or number stands in for them.
- A mined grammar is typed data. A rule has typed variables, binding
  constraints, applicability conditions, an edit cost and its source
  commits.
- A result has one label: native test, checked observation on stated
  inputs, general proof, counterexample, or unresolved obligation.
- Laws and the harness are frozen before search and are not edit sites.

M0 laws: identity, left unit, right unit, associativity and type
preservation. One outer `Path` over a precise compound type holds
observations that share inputs and assumptions. `PathP` is for
endpoints in different fibers of an explicit family. M0 negative
fixtures: an operand of the wrong type, a variable outside the scope,
and composition across different revisions.

## 4. Type formers (R3)

Admitted data type formers (the only routes that form data types,
including adapter-supplied base data such as naturals, lists, byte
strings and syntax trees under ruling 3 and section 2.3):

- Cell monad: a monad given by cells (operations with arities) and
  equations. Its dual is the matching comonad.
- Finite observational quotient: a quotient of such a type by "no
  admitted observer tells the two apart", where the observers are a
  finite set. The quotient is a first-class type with a computing
  eliminator.

Bidirectional observation structures presented over those formers:

- Twisted finite monoid: a finite monoid (carrier presented by an
  admitted former) with a twist involution relating the forward and
  backward readings of an observation.

Kernel primitives kept outside user data formation:

- Glue, univalence, computational paths, local truncation, core
  dependent function and universe formers, and the closed
  kernel-defined repair types from section 2.3.

S3 uses the same [finite observational quotients](FORMERS.md) for
`Nat`, `Fin`, `List`, `Option`, `Prod`, sums, dependent pairs,
evidence, `Outcome` and the closed adapter types. Each row has a
finite signature, complete observations and a computing eliminator.
The [guest checks](../test/s3/) include false equations, missing
evidence and a leaking eliminator. The checker rejects other data
formation routes, including guest inductive and coinductive families.

## 5. Safety (R1)

The compiler must refuse a program when it cannot show all of these:

- Every function is total. Recursion is structural or bounded by a
  value.
- No arithmetic can overflow, divide by zero or lose a value in a
  conversion. Types carry the bounds.
- Every index is in range by its type.
- Memory and stack use have a static bound.
- Every failure of an outside tool is a value (section 2.4).
- The emitted Wasm has no reachable trap.

The seed could trap on the maximum word plus one. S2 keeps that
input and rejects it before emitting code. The [bounded profile](KERNEL.md#the-wasm-boundary)
checks arithmetic evidence, control flow, resource limits and the
actual module bytes. Maintain these checks for every new former,
entry representation and import.

## 6. Database and transactions (R7, R8)

- One explicit SQLite snapshot holds the whole codebase at a
  committed revision. It includes every typed, resolved and checked
  definition. Verify that the snapshot opens on its own.
- The identity of a definition is the hash of its resolved, checked
  term. Callers refer to the hash. [Store format 1](STORE.md) fixes
  SHA-256 and tags each digest by algorithm. S8 and S9 each measured
  SHA-512 and BLAKE2b-512 before choosing SHA-512 for proofs.
- A name is a metadata row. A rename changes that row only.
- Text is input. The store keeps terms. `query view` prints a
  canonical declaration view. S15 supplies `langc fmt`.
- An update is one transaction. The checker finds affected
  definitions by hash. Reuse typing for unchanged types and check
  changed bodies. Run every affected test, contract and proof. One
  failure refuses the whole update.
- Queries: type of a definition, callers, dependents, definitions by
  signature, obligations by status.
- Frozen laws, the harness and mined grammars are in the store and
  are pinned by hash.

## 7. Targets (R2, R5)

TinyCC builds the compiler. The [three Wasm modules and Errand
verifier](#26-the-two-compilation-targets) implement the M1 search.
Each successful run returns a machine-readable plan, a source diff and an
evidence trace.

## 8. Execution proofs (R6)

One trace format for every execution (section 2.5). First a
hash-based STARK with FRI. Then Ligero over the same trace. The only
assumption is a hash function. No lattice problem, no pairing, no
discrete logarithm. Only hashes, law digests and verdicts are public.

S8 and S9 share the [RXT1 relation](EXECUTION.md), including all
private rows, values and the input tape. Each has its own trusted
pin and verifier. Review the hash model, masking limits and degree
bounds for [STARK](STARK.md) and [Ligero](LIGERO.md) before relying
on a proof. The trusted index fixes the repair execution, including
tool values. Correctness of the tools remains external.

## 9. Agent adoption, discovery and funding (R9)

From the adoption brief: one canonical form per operation,
`langc fmt`, `langc check --json` with fix hints and counts (parsed,
typed, laws discharged), `SKILL.md` with name and description front
matter and 3 to 5 graded examples, `langc mcp` built with TinyCC,
`AGENTS.md`, the README table, and a measured token comparison with
Python and Rust. S16 adds an [MCP record](../server.json), an
[OpenAPI description](../openapi.json), [llms.txt](../llms.txt),
[GitHub funding](../.github/FUNDING.yml) and a [manifest](../funding.json).

S16 resolves ruling 14 at USD 0.01 per complete `check_json` report.
The [local service](HTTP.md) includes the offer in HTTP 402 and
counts outcomes and receipt uses separately. The [measurements](VALIDATION.md#s16-discovery-and-usage)
cover local checks. Live traffic and payment data are unavailable.

## 10. Slices

| Slice | Work | Covers |
|---|---|---|
| S1 | Rulings, specification, host probe, store probe, interval probe, planted M1 Rust fixture copy with provenance and manual six-candidate check | all |
| S2 | Dedekind kernel, directed steps, checked safety bounds, scalar Wasm writer and independent no-trap scanner | R1, R2, kernel part of R3 |
| S3 | Cell monads, duals, finite observational quotients (including base data), twisted finite monoids | R3 |
| S4 | SQLite store with versioned content hash, checked transactions, single-file snapshots and queries | R2, R7, R8 |
| S5 | M0. Minimal repair domain, six operators, laws, three negative fixtures and Rust adapter boundary | R4 |
| S6 | M1. Rust proof loop on the planted case, with replay | R4 |
| S7 | Three Wasm modules (adding `SECTION_IMPORT` host imports and zero reachable traps) and an Errand verification program for all candidates, compared on shared fixtures | R2, R5 |
| S8 | STARK with FRI | R6 |
| S9 | Ligero over the same trace | R6 |
| S10 | [M2](M2.md). Locate edits from the issue and measure recall | R4 |
| S11 | [M3](M3.md). Mine typed rules from earlier changes and replay an edit on a new file | R4 |
| S12 | [M4](M4.md). Review and freeze issue requirements, then check each edit | R4 |
| S13 | [M5](M5.md). Evaluate on held-out Telcoin changes and report recent issues separately | R4 |
| S14 | [M6](M6.md). Check a coordinated change in Rust and Lean and compare backends | R4 |
| S15 | `langc fmt`, `langc check --json`, `SKILL.md`, TinyCC-built `langc mcp`, token comparison | R2, R9 |
| S16 | Discovery, pricing, funding, one paid endpoint, usage measurement | R9 |

R2 (TinyCC host compilation) is a standing requirement verified on every
slice from S2 through S16. M0 and M1 are the first repair milestones.
The store comes first under ruling 13. It follows the kernel and the
formers.

## 11. Risks and release checks

Risks:

- The quotient presentations must retain every index and source
  distinction needed for safe application, including in base data.
- A search is hard to bound. R1 needs a budget type that the checker
  can use.
- A proof of a search over many candidates can be large. The cost is
  not measured.
- The proof covers the run and not the outside tools (section 2.5).
- The supplied-site probe leaves automatic location, diff generation
  and replay to M1 (section 2.7).
- The planted M1 case is not a benchmark result.
- The original kit scripts refer to the seed interface. Use `make check`
  for the active tests.

Release checks for every slice:

- `make check` exits with status 0.
- No result has proof status without its checker.
- A replay gives the same edits and the same verdicts.
- No generative inference runs after the inputs are frozen.
- A token comparison is measured, not estimated.
- No law is weaker than its first written form.

## 12. S1 rulings

The owner answered all 14 questions on 2026-12-15. The numbers
follow the original dialog order.

| No. | Topic | Decision |
|---|---|---|
| 1 | Interval | Dedekind equality with meet and join, inversion by filling, and twisted pairs for directed steps. |
| 2 | Kernel | Port the Errand kernel, checker and syntax. Supply the missing rules. |
| 3 | Base data | Require the same finite observational quotients of cell monads or their duals for base data. |
| 4 | Indexed types | Keep a closed set of kernel-defined repair types. |
| 5 | Totality | Check budgets as values. Keep effects in Errand and represent outside failures as typed outcomes. |
| 6 | Execution | Prove the run on committed tool inputs and outputs. Tool correctness lies outside the claim. |
| 7 | Privacy | Hide source and candidates. Reveal only hashes, law digests and verdicts. |
| 8 | Hash policy | Measure proving and verification costs before choosing hash functions for commitments and proofs. |
| 9 | Store | Use SQLite with an explicit single-file snapshot for copying. |
| 10 | Errand | Replay the entire search, including all candidates. |
| 11 | Wasm | Emit separate search, apply-and-check and replay modules with explicit imports. |
| 12 | Fixtures | Copy the planted Rust fixture and its unchanged law into the repository with provenance. |
| 13 | Order | Build the store before M0 and M1. |
| 14 | Prices and endpoints | Keep USD 0.01 to 0.20 provisional. Decide at S16. |

## 13. Sources

- The owner's request of 2026-12-15. It is not in this repository.
- `design/DESIGN.md`: the concept and build plan, verbatim.
- `design/ADOPTION.md` contains the adoption brief with the single
  punctuation change recorded in its header.
- The lang-template `tcc-wasm` kit: `docs/host/README.md`,
  `formers/FORMERS.md`, `formers/tcc-wasm.md`.
- The interval comparison uses errand-lang and vigil-lang (section 2.2).
