# repair-lang design (frozen)

This file holds the concept and build plan that the owner gave on
2026-12-15. The text below the line of dashes is verbatim. Do not
edit it. It is the only source of the core types and the core
operations.

The fixtures and tools that it names (the counter example, `bounded`,
`lawBounded`, the six-candidate probe, rust-llbc-graph, Charon,
lean4-olean-graph) are outside this repository at S0.

----------

# repair-lang build plan

Goal
Given a repository revision, a GitHub issue and an embedding model, propose a source patch and show which requirements the edited program satisfies. Return the typed edit plan, a unified diff, and evidence or an explicit unresolved result for every obligation.

Decision
Build repair-lang as a dedicated Dedekind Cubical Type Theory domain. Reuse the existing kernel, checker infrastructure and surface syntax where possible. Use Errand for the first CLI and for orchestration. Start with Rust as the target language and add Lean after the Rust replay. A generative model may propose specifications. Once the inputs are frozen, synthesis and validation run without generative inference.

## Start here in a fresh session

Start at M0. Define the smallest typed domain that can express one comparison replacement in bounded. Specify its laws and rejection cases. Then build M1 against the unchanged lawBounded. The six-candidate probe provides the expected outcomes. The repository-wide search, history miner, generative frontend and additional backends can wait until this works.

The first end-to-end result is a reproducible patch changing n <= limit to n < limit in a disposable, deliberately broken fixture. A fresh application of the emitted diff must pass the same law as the selected candidate.

## Architecture

Git history ──► mined rewrite templates ────────────────────┐
Source + compiler artifacts ──► index ──► ranked locations ─┤
Issue + tests ──► specification frontend ──► frozen laws ───┤
                                                           ▼
                                             repair-lang search
                                                   │       ▲
                                            typed edits    │ counterexamples
                                                   ▼       │
                                        apply, extract and check
                                                   │
                                                   ▼
                                      plan + diff + evidence

| Component | Responsibility |
|---|---|
| Errand driver | Read files and Git history, acquire issues, call embedding services, cache artifacts, invoke compilers and run checks in isolated workspaces. |
| repair-lang | Define legal transformations, type and compose them, interpret grammars, enumerate candidates and track proof obligations. |
| Language adapters | Bind declarations to editable source, enforce target-language constraints, apply edits and extract fresh semantic artifacts. |
| Specification frontend | Turn examples, tests and issue text into reviewable claims with evidence and assumptions. Record quoted solutions separately. |
| Verification backends | Check claims against the actual candidate and return results with their scope, assumptions and counterexamples. |

The proposed Errand CLI exposes index, mine, spec, synthesize, verify and replay. Indexing and mining are incremental. Each command saves its inputs and outputs so a later session can resume at that boundary. Keep the repair domain separate from Errand's shared scripting domain. Ordinary Errand guest programs cannot declare new inductive families.

## The language contract

The following signatures describe the design. Concrete syntax and universe levels remain open.

Program L                    a program in target language L
Context P                    a scope in program P
Location P Γ T               an editable site of type T in context Γ
Expression Γ T               a replacement valid in that context
Transformation P Q           a well-formed edit from P to Q
Specification L              required observations and assumptions
Satisfies Q S                evidence that Q satisfies specification S

identity : Transformation P P
compose  : Transformation P Q → Transformation Q R → Transformation P R
replace  : Location P Γ T → Expression Γ T → Edit P

Keep proposed edits separate from checked transformations. The adapter applies an edit to its exact source revision and validates the destination. The full synthesis goal is a destination Q, a transformation P → Q and evidence for Satisfies Q S. Incomplete results retain open obligations. Only claims backed by the appropriate checker receive proof status.

Use precise domain types for revisions, scopes, expressions, outcomes and evidence. Represent mined grammars as typed data, so new repository patterns can be loaded without recompiling the language. Each rule carries typed variables, binding constraints, applicability conditions, edit cost and originating commits.

### Laws and evidence

- For a correction, compare the candidate's observed behavior with the required result. For preservation, compare old and new observations over a stated domain. A bug fix can intentionally change behavior.
- Use Path for endpoints in a fixed type. Use PathP when the endpoints inhabit different fibers of an explicit family over the interval. A change of representation needs a justified relation between its endpoints.
- Preserve invariants in the types. Put related observations with identical inputs and assumptions under one outer Path over a precise compound type. Keep independent quantifiers, proofs and failure diagnostics separate.
- Write laws first. Confirm the expected failure, implement the behavior and rerun the checker. Use the relevant build/langc check --json for Errand and Payoff code. Never weaken a law to obtain a passing result.
- Pin the law statements, harness, observation bindings, source revision, compiler configuration and allowed assumptions before search. Exclude the laws and harness from writable edit sites. Reject vacuous claims and mismatched artifacts.
- Label each result as a native test, a checked observation on specified inputs, a general proof, a counterexample or an unresolved obligation. Report failed extraction, unsupported semantics and exhausted budgets separately. A proof about an abstract model needs an explicit connection to the candidate.

## Milestones and acceptance tests

### M0. Define the minimal repair domain

Introduce the program, location, scoped expression, edit, transformation and obligation types needed for a typed comparison. Give the seed grammar six operators and define deterministic application. State identity, left and right unit, associativity and type-preservation laws. Defer commutation and inverse laws until independence or reversibility can be witnessed.

Done when a checked example expresses all six alternatives. Negative fixtures reject an incompatible operand type, a variable outside the scope and composition across mismatched revisions. Document the trusted boundary between the language and the Rust adapter.

### M1. Close the proof loop on Rust

1. In a disposable copy of the counter example, replace the strict comparison in bounded with <=. Give search the broken file, function name, fixed laws and seed grammar. Withhold the original file, edit location and solution diff.
2. Confirm failure at lawBounded. Find comparison sites in the function's source tree. Enumerate <, <=, >, >=, == and != in a fixed order, counting the unchanged baseline once.
3. Apply each proposal in isolation. Reparse, run Charon on the resulting source, regenerate the graph and check the same laws through the existing proof driver.
4. Emit the selected source operation, unified diff and evidence. Apply the diff to a fresh broken copy, check it again and replay the search.

Done when only < passes, the other five fail at the expected law, and replay produces identical edits and verdicts. The law checks three input pairs, including the maximum unsigned 32-bit value. This establishes a bounded result. Keep this planted case out of Telcoin benchmark scores.

### M2. Locate edits from the issue

Reuse syntax-bounded chunks, hybrid ranking and source references. Combine BM25, path and symbol matching, source embeddings and bounded traversal of typed dependencies. Separate paths cited by the issue from additional discoveries. Keep the source tree and graph tied to the same revision.

Done when the system can locate a target from issue text without a supplied function name, report ranked source anchors and decline an ambiguous or stale edit. Measure file, definition and exact node recall separately.

### M3. Generate the grammar from history

Align before and after subtrees from earlier commits. Generalize changing identifiers and literals into typed variables. Preserve repeated bindings and infer scope and type guards. Begin with comparisons, Boolean predicates and argument substitutions. Use historical edit shapes as a baseline. A rule must construct an edit.

Done when a mined rule applies to an unseen file and rejects an incompatible binding. Repeated mining of the same history produces the same ordered rules with provenance.

### M4. Compile issue requirements into laws

Extract explicit examples, proposed code, tests, preservation requirements and invariants. Allow a model to propose missing statements in a restricted vocabulary. Link each obligation to issue evidence, its quantifiers, assumptions, observable and checking method. Review and freeze the result before synthesis.

Done when a regression law fails for the intended reason on the base revision and distinguishes a valid repair from plausible wrong candidates. For a new feature, identify the missing capability. Surface contradictory or underspecified requirements, including a distinguishing input where possible.

### M5. Evaluate on held-out Telcoin changes

Use the 100 distinct changes and report the overlapping 100 recent issues separately. Restrict history to examples reachable from the base and predating issue creation. Keep solution diffs and independent evaluation tests outside search. Identify supplied answers, developmental examples such as #1893 and ungraded issues.

Done when the replay compares seed, mined and combined grammars under identical frozen laws and locations, then varies the specification frontend independently. Publish coverage, abstentions, native builds, independent tests, proof scope, cost and reproducibility. Report the proportion resolved without generative inference.

### M6. Extend the languages and targets

Use measured failures to prioritize richer Rust semantics and coordinated edits. Add Lean through a source adapter and native kernel checking. Reuse the typed plan and evidence formats. Validate each backend against shared fixtures and record unsupported operations explicitly.

Done when a Lean repair can be located, applied, re-elaborated and checked, and equivalent supported plans produce matching observations across the applicable backends.

## Implementation boundaries

Source binding. Pin the revision, file hash, declaration, node kind, byte range, subtree hash, rule ID and variable bindings. Reject stale or overlapping edits. Anchor insertions to an existing parent. Preserve all unrelated bytes.

Search. Freeze the model digest, retrieval order, laws, grammar and budgets. Filter by scope and type, deduplicate, then rank by edit cost, historical support and canonical edit bytes. Apply inexpensive checks first. Retain concrete counterexamples to reject later candidates. Distinguish a fully explored grammar from a search stopped by its candidate budget.

Rust. Use Tree-sitter for source edits and rust-llbc-graph for dependency, trait and dispatch information. Track unknown targets. The LLBC interpreter reads selected bodies and their direct callees. Its fragment covers Boolean and u32 operations, some local references and direct calls. General aggregates, loops and dynamic calls lie outside it. Account for the 4 MiB extractor limit and the smaller proof assembly limits.

Lean. Use lean4-olean-graph for compiled dependencies, declaration ranges for name binding and syntax ranges for edits. Re-elaborate and check changed declarations in Lean.

Outputs. First ship a machine-readable plan, a source diff and an evidence trace through the Errand CLI. Subsequent outputs may include transformed syntax trees, Errand verification programs and Lean proof obligations. Consider C99 or WebAssembly execution targets once the core semantics are stable. Keep a generated CLI as an option.

## Existing evidence

On 2026-12-15, the comparison probe used rust-llbc-graph at d060dd3. The site and alternatives were supplied manually. Fresh extraction selected a single passing operator. All five rejected candidates produced PATH_END at lawBounded. The semantic regression suite also detected a changed return value with a byte-identical dependency graph. The Lean fixture at f60c998 produced 3 modules, 118 symbols and 745 symbol edges.

The earlier Telcoin replay establishes localization and edit-shape baselines. M1 automation, learned grammars and end-to-end repair remain proposed work.
