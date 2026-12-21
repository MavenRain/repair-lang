# Working on repair-lang at S16

Start with [when to use repair-lang](README.md#when-to-use-repair-lang).
Keep the two files in [design](design/) byte for byte. Use plain
English and ASCII hyphens in the other files.

Use the [skill](SKILL.md) for checked functions, paths and scoped
edits with explicit requirements. Use Errand for host automation.
An accepted guest alone cannot establish that an external edit works.
Keep proof, checked examples, refutations and open obligations separate.

## Commands

Work from the repository root. Use this checkout's `build/langc`.
A bare `langc` may run a different language. See [PIN](PIN) for
versions and the [kernel guide](docs/KERNEL.md) for the syntax and limits.

| Command | Expected result |
|---|---|
| `make build` | TinyCC builds `build/langc` and `build/fronttool`. |
| `build/langc check examples/checked.lang` | The checker prints `ok`. |
| `build/langc check --json examples/checked.lang` | Four parsed, four typed, two paths. Read the status too. |
| `build/langc fmt examples/skill/spare.lang` | Print the verified [store view](docs/STORE.md) to stdout. Review before saving. |
| `build/langc mcp` | Serve [three local source tools](docs/MCP.md) on stdio. |
| `make check-s15` | Check counts, hints, formatting, limits and protocol parity. |
| `make check-s16` | Compare discovery with stdio and exercise the loopback service with synthetic receipts. |
| `make check-s16-sanitize` | Repeat the C checks under UBSan. |
| `build/langc eval examples/checked.lang priceOr 19 23 0` | The evaluator prints `42`. |
| `build/langc build examples/checked.lang -o build/checked.wasm` | The compiler writes a Wasm module. |
| `node test/run-wasm.mjs build/checked.wasm priceOr 19 23 0` | The Wasm export prints `42`. |
| `build/langc check test/s2/refuse/carry.lang` | The compiler refuses the addition with `REFUSE_TRAP`. |
| `build/langc check test/s3/quotient.lang` | The checker accepts the agreement and elimination laws. |
| `build/langc check test/s3/refuse/leak.lang` | The checker refuses the mark observer with `PATH_END`. |
| `make check-roles` | TinyCC emits three Wasm modules and a generated Errand verifier. Both run the S7 controls. |
| `make check-s8` | TinyCC checks recording, arithmetic, FRI and rejection of changed proofs. |
| `make check-s9` | TinyCC builds both readers and checks Ligero selectors, copies, verdict, code, zero and sum. |
| `make check-s10` | With `M1_VENDOR`, check the admission laws and localization controls. |
| `make check-m2-live` | Rank and replay the plant and ten synthetic cases. Set the paths in [M2](docs/M2.md). |
| `make check-m2-cases` | Check two live routes, standalone replay and six refusals. |
| `make check-m2-recall` | Read the completed survey and then its labels. |
| `make check-s11` | With `M1_VENDOR`, check typed rules, historical shapes, edits and refusals. |
| `make check-m3-live` | Mine twice from the local history, check the unseen edit and replay it. See [M3](docs/M3.md). |
| `make check-m3-link` | Compare completed M3 outputs with both passes of the two independent searches. |
| `make check-s12` | With `M1_VENDOR`, check [M4](docs/M4.md) review, laws and refusals. |
| `make check-m4-live` | Check the base, try six comparisons and repeat in a fresh directory. |
| `make check-m4-link` | Read back both M4 passes and compare with the completed S6 and S7 runs. |
| `make check-s13` | With `M1_VENDOR`, check the [M5](docs/M5.md) guest, adapters and grading controls. |
| `make check-m5-errand` | Check and format-check the six assembled M5 drivers. |
| `make check-s14` | With `M1_VENDOR`, check two-site plans, source bindings and readings. |
| `make check-m6-refusals` | Check the guest and four wrong indices. |
| `make m6-review` | Prepare the [M6 review](docs/M6.md#reproduce) before synthesis. |
| `make check-m6-live` | Check all reviewed pairs and reapply a unique selection. |
| `make check-m6-replay` | Recompute in a fresh directory and compare both runs. |
| `make check-m0` | The checked comparison rows match the supplied Rust bytes and pins. |
| `make check-store` | The host checks SQLite updates, queries, refusals and standalone copies. |
| `make check-roundtrip` | The canonical views reload with identical checked terms. |
| `make check` | Run before handoff. Without `M1_VENDOR` or `M1_GRAPH` it prints the matching `SKIP` line. |
| `make check-sanitize` | Clang checks for undefined behavior. The same `M1_VENDOR` and `M1_GRAPH` rules apply. |

Set `M1_VENDOR` to the parser tree and `M1_GRAPH` to the pinned
`rust-llbc-graph` checkout for both full gates. Run the
[compiled search and Wasmtime checks](docs/TARGETS.md#build-and-run)
and the [reference search](docs/M1.md#run-the-checks) separately.
Give each search its own fresh output directory.

Retain the kit overflow inputs as refusal tests. A trap or a mismatch
with the independent calculation fails the gate. Report the input,
expected result and actual result. The [Rust fixture](test/fixtures/m1/README.md)
uses the external proof driver. Keep the claims and harness frozen.
Change only disposable copies of the planted input.

## Rules for changes

- Write the laws first. See the checker refuse them. Then write the
  implementation until the check passes. Never weaken a law to pass.
- Use the most precise type for each value. A revision, a scope, an
  expression, an outcome and a piece of evidence each have their own
  type. Do not replace them with text or numbers.
- Give a result proof status only when the matching checker backs it.

## Slices

Follow the [S1 rulings](docs/PLAN.md#12-s1-rulings) and [contract](SPEC.md).
M0 to M6 are the design milestones. S1 through S16 have
[validation notes](docs/VALIDATION.md). Read the [formation rules](docs/FORMERS.md)
before adding data. Read the [store format](docs/STORE.md) before
changing a core tag or signature. Read the
[compiled targets](docs/TARGETS.md), [M1 trust boundary](docs/M1.md#trust-and-limits),
[private trace](docs/EXECUTION.md), [STARK assumptions](docs/STARK.md)
and [Ligero assumptions](docs/LIGERO.md).
Keep the supplied site and expected result out of the M1 search inputs.
Keep labels and prior answers out of the [M2 ranking](docs/M2.md).
Run the live refusal cases, then score both surveys after replay.
Keep target files, proposed answers and later history out of
[M3 training](docs/M3.md). Compare completed runs only after replay.
Review [M4](docs/M4.md) citations, decisions, assumptions and input
hashes before approving any change. Never update approvals as part
of search. Keep the plant out of held-out scores.
For [M5](docs/M5.md), keep the two cohorts separate, exclude
withheld changes across issue IDs and check ancestry and both times.
Keep answers, grading data and independent tests out of synthesis.
Preserve approvals, private recordings and authentic pins.
For [M6](docs/M6.md), check the [additional pins](m6/PIN).
Keep the compiler and fixture manifests fixed
between review, search and replay. Check both source languages.
Run the independent tests separately after synthesis.

| Slice | Planned work |
|---|---|
| S1 | Record the rulings, specification and [probe results](docs/VALIDATION.md). |
| S2 | Port the Errand kernel, adapt `src/wasm.c` for its IR and add a Wasm no-trap scanner. Use Dedekind equality and twisted steps. Refuse unsafe programs. |
| S3 | Check cell monads, duals, finite observational quotients including base data, and twisted finite monoids. |
| S4 | Build the checked SQLite store with transactions, snapshots and queries. |
| S5 | M0. Check the minimal repair domain, the seed grammar of six operators, its laws and three negative fixtures. |
| S6 | M1. Close the Rust proof loop on the planted `bounded` case and replay it. |
| S7 | Compare separate Wasm modules for search, apply-and-check and replay with the Errand replay of all candidates. |
| S8 | Prove executions with a hash-based STARK and FRI. |
| S9 | Add Ligero over the same trace. |
| S10 | M2. Locate edits from the issue text. |
| S11 | M3. Mine the grammar from history. |
| S12 | M4. Compile issue requirements into frozen laws. |
| S13 | [M5](docs/M5.md). Evaluate on held-out Telcoin changes. |
| S14 | [M6](docs/M6.md). Check the same guard edits in Rust and Lean. |
| S15 | See [the skill](SKILL.md), [compiler interface](SPEC.md#compiler-interface-and-adoption-r9), [MCP](docs/MCP.md) and [token comparison](docs/TOKENS.md). |
| S16 | See [discovery](llms.txt), the [local offer and usage limits](docs/HTTP.md) and [funding](funding.json). |

Support [MavenRain on GitHub Sponsors](https://github.com/sponsors/MavenRain).
Sponsorship is optional and buys no receipts. Keep private source,
ledgers and credentials out of public records. Use the free CLI or
stdio tools for local checks. No payment destination is configured.
