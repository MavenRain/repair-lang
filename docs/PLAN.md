# repair-lang plan

Status: S0 seed, 2026-12-15. This plan records the requirements, the
fixed choices, the readings that S1 must rule on, and the slices.
Nothing in sections 3 to 9 exists in this checkout. Only the TinyCC
Wasm kit runs.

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
- Compilation targets: a Wasm module and an Errand verification
  program. C99 source and Lean 4 proof obligations were offered and
  not selected. Lean stays a target language of M6.
- Proofs: a hash-based STARK with FRI first, then Ligero over the same
  trace.
- The seed commit is public. The approval covered that commit only.

Choice made in S0 without a question: the seed is the lang-template
`tcc-wasm` kit.

## 2. Readings for S1

Each reading below is a proposal. It is not a ruling until the owner
answers the matching question in section 12.

### 2.1 The interval

R3 asks for a Dedekind architecture and for twisted intervals as the
computational interval. Proposed reading: two kinds of dimension.

- Equality dimensions form a Dedekind interval: endpoints 0 and 1,
  meet and join, no reversal. Path inversion comes from filling.
  `Path`, `PathP`, Glue, univalence, composition and transport use
  these dimensions.
- Directed dimensions are twisted. A directed step from `a` to `b` is
  a pair: the forward observation and the backward observation of the
  same step. A `Transformation P Q` is a directed step. Reversal of a
  twisted dimension exchanges the two sides of the pair.

A sibling language, vigil-lang, has a ruling of this shape ("equality
dimensions with inversion by filling, plus twisted pairs for directed
steps"). The other reading is a twisted interval for every dimension.

### 2.2 The kernel to reuse

The design says to reuse the existing kernel, checker infrastructure
and surface syntax where possible. The seed kit has none of the three
for a cubical kernel. Candidates: the errand-lang kernel (the design
names Errand as the driver), or the kernel of a sibling language that
already has the ruled interval. S0 did not compare them.

### 2.3 Type formers and the indexed types of the design

The design uses indexed types: `Location P Gamma T`,
`Expression Gamma T`, `Transformation P Q`, `Satisfies Q S`. R3
admits only finite observational quotients of cell monads and their
duals. The design also says that ordinary guest programs cannot
declare new inductive families. Proposed reading:

- The repair domain is a closed set of types that the kernel gives.
  Each one is presented by the formers of R3. A user program cannot
  add an inductive family.
- Naturals, lists, byte strings and syntax trees are base data.
  Adapters produce them. User-defined type formers must be finite
  observational quotients.
- `Transformation` is the free category on checked edits, as a
  quotient by what the admitted observers can tell apart. No
  commutation or inverse equation is in the quotient until M0 can
  witness independence or reversibility.
- `Context` and `Location` are on the dual side: a location is a
  focus in a program together with its scope.

### 2.4 Safety and the outside world

The search calls parsers, compilers and extractors. They can fail.
Proposed reading: every repair-lang program is total. The Errand
driver does all effects. Each outside failure is a value of an
outcome type: failed extraction, unsupported semantics, exhausted
budget, stale revision, tool refusal. A budget is a value and the
checker bounds every loop by it.

### 2.5 What an execution is

Proposed reading: an execution is one run of a compiled repair-lang
program: typing edits, composing transformations, interpreting a
grammar, enumerating candidates, and checking observations against
frozen laws. Outside tools are not in the trace. Their inputs and
outputs enter as data with a hash. The proof then says that the run
followed the program on those committed inputs. It does not say that
an outside tool was right. Every evidence record must state this.

### 2.6 The two targets

- Wasm module: the execution target. One module, explicit host
  imports, no reachable trap.
- Errand verification program: an errand-lang program that the
  compiler emits for a plan and its laws. The Errand checker must
  accept it. Proposed scope: the law checks and the replay of one
  selected plan, not the whole search.

Both targets must agree on shared fixtures.

### 2.7 Fixtures of M1

The design names a counter example, the function `bounded`, the law
`lawBounded`, a six-candidate probe, an existing proof driver,
rust-llbc-graph at `d060dd3` and a Lean fixture at `f60c998`. None is
in this repository. S0 did not find or run them. S1 must find them and
ask whether to copy the planted fixture into the repository.

## 3. Minimum base types and operations (R4)

From the language contract of the design. Syntax and universe levels
are open.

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

- Cell monad: a monad given by cells (operations with arities) and
  equations. Its dual is the matching comonad.
- Finite observational quotient: a quotient of such a type by "no
  admitted observer tells the two apart", where the observers are a
  finite set. The quotient is a first-class type with a computing
  eliminator.
- Twisted finite monoid: a finite monoid with a twist that relates
  the forward and backward readings of an observation.
- Kept in the kernel: Glue, univalence, computational paths, local
  truncation.

S3 must show each former with a checked example and a refused
counterexample. It must also show that nothing else forms a type.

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

The kit sample traps on overflow. S0 does not meet R1.

## 6. Database and transactions (R7, R8)

- One portable file holds every typed, resolved and checked
  definition. A copy of the file is the whole codebase.
- The identity of a definition is the hash of its resolved, checked
  term. Callers refer to the hash.
- A name is a metadata row. A rename changes that row only.
- Text is input. The store keeps terms. `langc fmt` prints them back
  in the one canonical form.
- An update is one transaction. The checker finds the affected
  definitions by hash, reuses stored typing for the rest, and runs
  every affected test, contract and proof. One failure refuses the
  whole update.
- Queries: type of a definition, callers, dependents, definitions by
  signature, obligations by status.
- Frozen laws, the harness and mined grammars are in the store and
  are pinned by hash.

## 7. Targets (R2, R5)

TinyCC builds the compiler. The compiler emits a Wasm module and an
Errand verification program (section 2.6). The design lists a
machine-readable plan, a source diff and an evidence trace as the
first outputs of a run. They are data that a program returns. They
are not compilation targets.

## 8. Execution proofs (R6)

One trace format for every execution (section 2.5). First a
hash-based STARK with FRI. Then Ligero over the same trace. The only
assumption is a hash function. No lattice problem, no pairing, no
discrete logarithm. S1 asks what the proof hides.

## 9. Agent adoption, discovery and funding (R9)

From the adoption brief: one canonical form per operation,
`langc fmt`, `langc check --json` with fix hints and counts (parsed,
typed, laws discharged), `SKILL.md` with name and description front
matter and 3 to 5 graded examples, `langc mcp` built with TinyCC,
`AGENTS.md`, the README table, and a measured token comparison with
Python and Rust. Then discovery: an MCP registry entry, an OpenAPI
description, `llms.txt`, a funding manifest, and one paid endpoint
with the price in the 402 response. The proposed range of USD 0.01
to 0.20 per use is provisional. Measure use before larger work.

## 10. Slices

| Slice | Work | Covers |
|---|---|---|
| S1 | Rulings, specification, host probe, store probe, interval probe, M1 fixture search | all |
| S2 | Kernel with the ruled interval. Refuse unsafe programs. | R1, R3 |
| S3 | Cell monads, duals, finite observational quotients, twisted finite monoids | R3 |
| S4 | M0: the minimal repair domain, six operators, laws, three negative fixtures, the trusted boundary with the Rust adapter | R4 |
| S5 | M1: the Rust proof loop on the planted case, with replay | R4 |
| S6 | Store, transactions and queries | R7, R8 |
| S7 | Wasm module and Errand verification program, compared on shared fixtures | R5 |
| S8 | STARK with FRI | R6 |
| S9 | Ligero over the same trace | R6 |
| S10 | M2: locate edits from the issue | R4 |
| S11 | M3: mine the grammar from history | R4 |
| S12 | M4: compile issue requirements into laws | R4 |
| S13 | M5: evaluate on held-out Telcoin changes | R4 |
| S14 | M6: Lean, and agreement across backends | R4 |
| S15 | `langc fmt`, `langc check --json`, `SKILL.md`, `langc mcp`, token comparison | R9 |
| S16 | Discovery, pricing, funding, one paid endpoint, usage measurement | R9 |

The design says to start at M0 and M1. This order puts them directly
after the kernel and the formers. Question 13 asks whether the store
goes first.

## 11. Risks and release checks

Risks:

- R3 and the indexed types of the design may not fit without the
  closed domain of section 2.3.
- A search is hard to bound. R1 needs a budget type that the checker
  can use.
- A proof of a search over many candidates can be large. The cost is
  not measured.
- The proof covers the run and not the outside tools (section 2.5).
- The design's evidence was not reproduced in S0 (section 2.7).
- The planted M1 case is not a benchmark result.
- The kit test scripts use ripgrep and awk.

Release checks for every slice:

- `make check` exits with status 0.
- No result has proof status without its checker.
- A replay gives the same edits and the same verdicts.
- No generative inference runs after the inputs are frozen.
- A token comparison is measured, not estimated.
- No law is weaker than its first written form.

## 12. Questions for S1

Fourteen questions. The proposed reading is the first option of each.

1. Interval. Dedekind equality dimensions plus twisted pairs for
   directed steps (section 2.1), or a twisted interval only?
2. Kernel. Port the kernel, checker and syntax from errand-lang, port
   them from a sibling language with the ruled interval, or write
   them on the kit?
3. Base data. Allow naturals, lists, byte strings and syntax trees as
   base data and require finite observational quotients for
   user-defined formers?
4. Indexed types. Is the repair domain a closed set of kernel types
   that users cannot extend (section 2.3)?
5. Totality. Is every program total, with outside failures as values
   and budgets as values (section 2.4)?
6. Executions. Does a proof cover the repair-lang run on committed
   tool outputs, with the tools outside the trace (section 2.5)?
7. Privacy. Does the proof hide the source and the candidates and
   show only hashes, law digests and verdicts, or does it hide
   nothing and serve only as a short proof?
8. Hash policy. Choose the hash functions after a measurement of
   proof and verification cost, or fix one now?
9. Database. SQLite with a portable single-file snapshot, or a
   custom file format?
10. Errand target. Emit the law checks and the replay of one plan, or
    the whole search (section 2.6)?
11. Wasm. One module with roles for search, apply-and-check and
    replay, with explicit host imports, or one module per role?
12. Fixtures. Copy the planted `bounded` fixture and its law into the
    repository, or keep them outside and pin them by hash?
13. Order. M0 and M1 before the store (section 10), or the store
    first?
14. Prices and endpoints. Wait until S16 and keep USD 0.01 to 0.20
    provisional, or fix them earlier?

## 13. Sources

- The owner's request of 2026-12-15. It is not in this repository.
- `design/DESIGN.md`: the concept and build plan, verbatim.
- `design/ADOPTION.md`: the adoption brief, verbatim.
- The lang-template `tcc-wasm` kit: `docs/host/README.md`,
  `formers/FORMERS.md`, `formers/tcc-wasm.md`.
- vigil-lang (public sibling): the interval ruling quoted in 2.1.
