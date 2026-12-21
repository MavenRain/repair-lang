# repair-lang

In a broken copy of a small Rust function `bounded`, the comparison
`n < limit` has become `n <= limit`. The law `lawBounded` now fails.
Which single edit repairs the function, and what shows that the edited
program meets the law?

The [design](design/DESIGN.md) answers with a typed edit plan, a
unified diff and evidence for every obligation. The seed grammar has
six comparison operators. In the [S1 check](docs/VALIDATION.md), only
`<` passed the unchanged law on its three input pairs. The other five
failed at that law. An obligation with no evidence stays open.

**S16 discovery.** [Start here](llms.txt) for the [MCP record](server.json),
[OpenAPI description](openapi.json) and [optional funding](funding.json).
Local commands and stdio are free. A separate [loopback service](docs/HTTP.md)
quotes USD 0.01 for a complete check report, including a refusal.
There is no public service or live payment destination.

**S15 compiler tools.** Start with [when to use repair-lang](#when-to-use-repair-lang)
and the [four examples](SKILL.md). Use `build/langc check --json`
to see how far a guest checked and how to fix a refusal. Use
`build/langc fmt` for canonical source. A [local MCP client](docs/MCP.md)
can send the source directly to `build/langc mcp`.

**S14 coordinated edits.** [M6](docs/M6.md) tests two decisions
in a new Rust and Lean fixture. The initial request must include
a positive endpoint. After visiting it, the walk must stop.
One of 36 plans passed the shared checks. It changes both guards.
The Lean kernel checked the edited definitions and a separate
proof of the two decisions for every pair of 32-bit inputs.
The [Rust tests](test/s14/Independent.rs) have finite coverage.

**S13 evaluation.** [M5](docs/M5.md) resolved 0 of 100 distinct
Telcoin changes and 0 of 100 recent issues. The cohorts share 44
issues. Only one issue had a reviewed diagnostic. All ten distinct
edits built. Every edit failed a reviewed check and an independent
Rust test. The planted example below has no benchmark score.

**S12 requirements.** [M4](docs/M4.md) turns an issue into six
reviewed claims on five inputs. The issue suggests `!=`. That edit
fixes the overflow but changes the return at (9, 8) from 8 to 10.
Only `<` passes every claim. With just the overflow example, three
edits pass and the runner asks what should happen at (0, 2).

**S11 grammar mining.** [M3](docs/M3.md) aligns earlier Rust changes
and turns them into typed rules. Two earlier loops taught the rule
that changes `<=` to `<` on distinct parameters. It produced the edit
above on a file outside the training history. The guest checks the
rule and replacement. [M1](docs/M1.md) checks the candidate and
the replayed diff on the three fixed inputs.

**S10 issue localization.** [M2](docs/M2.md) ranks files, functions
and comparison nodes from issue prose alone. It rechecks the source
and typed graph before sending one supported site to the M1 adapter.
A tie or stale input leaves the edit unresolved. The [recall
measurements](docs/VALIDATION.md#s10-issue-localization) use local
fixtures only.

**S9 paired proofs.** Run `make check-s9` with [OpenSSL 3](PIN).
The [Ligero guide](docs/LIGERO.md) shows how to record once, retain
two independent pins and check both proofs of the same execution.
Check each verdict separately. Each index is single-use.

**S8 private execution.** Run `make check-s8` with [OpenSSL 3](PIN).
The [recorder, prover and verifier](docs/EXECUTION.md) cover bounded
scalar calls, individual roles and a complete replay of the S7 search.
Only a matching check against a trusted pin verifies the indexed
repair-lang execution. Rust, extraction, host tools and law adequacy
stay outside it. Read the [security assumptions](docs/STARK.md).

**S7 compiled search.** Run `make check-roles` to compile a checked
repair into [three Wasm modules and an Errand verifier](docs/TARGETS.md).
The live check repeats the whole search, including failed candidates.
It compares the plan, observations, selection and applied diff.

**S6 Rust replay.** The [M1 adapter](docs/M1.md) finds the site in
the broken source and checks each replacement on a fresh copy. Only
`<` passed the three fixed pairs. The check relies on external tools.

**S5 typed comparisons.** The [bounded example](examples/bounded.lang)
enumerates the six edits in order at one fixed site. It keeps the
unchanged input once. The [M0 laws](docs/M0.md) check composition and
read the replacement back from a separate artifact. Each candidate
still owes the Rust check.

**S4 checked definitions.** The [SQLite store](docs/STORE.md) checks
updates atomically, follows dependencies by hash and exports a
standalone file. Use `snapshot` to copy a committed revision.

**S3 data and observations.** This checkout checks [cell monads, their
duals and finite observational quotients](docs/FORMERS.md). Bytes and
syntax trees follow the same rules as words and lists. A proposed edit
keeps the program, scope, site and target type. A checked step also
requires evidence from the input boundary.

The kernel checks computational paths, directed observations, Glue,
univalence and local truncation. The standalone scalar target and the
three search modules each check the complete emitted bytes.

repair-lang will be the language of typed source repairs with
evidence. The [plan](docs/PLAN.md) requires the compiler to reject
every program that could fail at run time. It calls for a single file
of checked definitions, separate Wasm modules for search, apply-and-check
and replay, and an Errand verifier for the whole search. Execution
proofs must be post-quantum and zero-knowledge with no lattice assumption.

## When to use repair-lang

| Task | Use | Example |
|---|---|---|
| Check a law or try bounded arithmetic | This checkout | Compare `priceOr` in the evaluator and Wasm. |
| Diagnose or format one checked guest | [Agent skill](SKILL.md) | Use `check --json` for the first fix and progress, then `fmt` for canonical source. |
| Check inline source in a local client | [TinyCC stdio server](docs/MCP.md) | Start `build/langc mcp` and call `check_json` with the source text. |
| Test an HTTP client locally | [Check service](docs/HTTP.md) | Send `POST /v1/check` in preview to see the 402 offer. |
| Check a change against stored callers and laws | [The definition store](docs/STORE.md) | Use `--db` to update a definition or query its dependents. |
| Check a patch on the planted Rust fixture | [Run the compiled search](docs/TARGETS.md#build-and-run). | Change `n <= limit` to `n < limit` in `bounded`, then replay the search. |
| Check a private execution against trusted pins | [Paired proofs](docs/LIGERO.md#running-a-pair) | Verify the indexed overflow call with each reader. |
| Automate files, processes or HTTP today | errand-lang | Run a check and collect diagnostics. |
| Edit source with no stated law to check | An ordinary editor | Rename a local variable. |

## Try the sample

The [four graded examples](SKILL.md) go from arithmetic to an edit
bound to one Rust site. The [token comparison](docs/TOKENS.md) gives
the cost of the first three functions with and without their laws.

From the repository root, use the tools in [PIN](PIN). The host
needs SQLite headers and the SQLite 3 library.

```text
make build
build/langc check examples/checked.lang
build/langc check --json examples/checked.lang
build/langc fmt examples/checked.lang
build/langc eval examples/checked.lang priceOr 19 23 0
build/langc build examples/checked.lang -o build/checked.wasm
node test/run-wasm.mjs build/checked.wasm priceOr 19 23 0
build/langc check test/s2/univalence-fiber.lang
build/langc check test/s3/quotient.lang
build/langc eval test/s3/scalar.lang treeByte
make check
```

The three plain checks print `ok`. The [JSON report](SPEC.md#checker-report)
counts four typed definitions and two proofs. The formatter prints
the checked file with fresh local names and no comments. Save its
output separately for review. The tree fold reads the first byte,
`255`, through a marked cell. The evaluator and Wasm export for `priceOr` print
`42`. The third argument of `priceOr` is an explicit fallback. At
`18446744073709551615 1 7` the checked sum is absent and the result
is `7`. The same addition with a false claim that it fits is refused
before execution. Try `build/langc check test/s2/refuse/carry-fits.lang`.

The [kernel guide](docs/KERNEL.md) explains the two dimension sorts,
the checked prelude, the export rules and the current limits.

## Files

- [AGENTS.md](AGENTS.md) lists working commands and planned slices.
- [The plan](docs/PLAN.md) records requirements, rulings and slice order.
- [The design](design/DESIGN.md) gives the goal, the language
  contract, the laws and the milestones M0 to M6.
- [The planted fixture](test/fixtures/m1/README.md) records the Rust
  source, frozen claims and provenance.
- [The adoption brief](design/ADOPTION.md) gives the agent tooling,
  discovery and funding criteria.
- [The specification](SPEC.md) defines the contract. The [host probe](probe/CAPABILITY.md)
  records the S1 baseline.
- [The kit guide](docs/host/README.md), [type formers](formers/FORMERS.md)
  and [Wasm support](formers/tcc-wasm.md) describe the starting kit.
- [Status](docs/STATUS.md) and [validation](docs/VALIDATION.md) record
  what works and what the tests cover.

## License

[MIT](LICENSE-MIT) OR [Apache-2.0](LICENSE-APACHE).
