# Working on repair-lang at S0

Only the arithmetic sample in [domain](domain/) runs. Start with
[when to use repair-lang](README.md#when-to-use-repair-lang).
Keep the two files in [design](design/) byte for byte. Use plain
English and ASCII hyphens in the other files.

## Commands at S0

Work from the repository root. Use this checkout's `build/langc`.
A bare `langc` may run a different language. See [PIN](PIN) for
versions and the [kit guide](docs/host/README.md) for background.

| Command | Expected result |
|---|---|
| `make build` | TinyCC builds `build/langc` and `build/fronttool`. |
| `build/langc check examples/entries.lang` | The checker prints `ok`. |
| `build/langc eval examples/entries.lang addPrice 19 23` | The evaluator prints `42`. |
| `build/langc build examples/entries.lang -o build/entries.wasm` | The compiler writes a Wasm module. |
| `node test/run-wasm.mjs build/entries.wasm addPrice 19 23` | The Wasm export prints `42`. |
| `make check` | The full kit gate exits with status 0. Run it before handoff. |

Keep the trap cases in the comparison. Report any mismatch with the
input, expected result and actual result. A matching overflow trap
shows why the safety work is still needed. The examples under
`examples/` belong to the kit. The repair examples in the design
describe future checks.

## Rules for changes

- Write the laws first. See the checker refuse them. Then write the
  implementation until the check passes. Never weaken a law to pass.
- Use the most precise type for each value. A revision, a scope, an
  expression, an outcome and a piece of evidence each have their own
  type. Do not replace them with text or numbers.
- Give a result proof status only when the matching checker backs it.

## Planned slices

These are milestones in [the plan](docs/PLAN.md), including commands
that do not exist in S0. M0 to M6 are the milestones of the design.

| Slice | Planned work |
|---|---|
| S1 | Settle the open questions, fill the specification, probe the host, the store and the interval, and find the M1 fixtures. |
| S2 | Pin the cubical kernel with the ruled interval and reject unsafe programs. |
| S3 | Check cell monads, duals, finite observational quotients and twisted finite monoids. |
| S4 | M0. Check the minimal repair domain, the seed grammar of six operators, its laws and three negative fixtures. |
| S5 | M1. Close the Rust proof loop on the planted `bounded` case and replay it. |
| S6 | Store checked definitions in one file and update them in transactions. Query types, callers, dependents and obligations. |
| S7 | Emit the Wasm module and the Errand verification program. Compare them on shared fixtures. |
| S8 | Prove executions with a hash-based STARK and FRI. |
| S9 | Add Ligero over the same trace. |
| S10 | M2. Locate edits from the issue text. |
| S11 | M3. Mine the grammar from history. |
| S12 | M4. Compile issue requirements into frozen laws. |
| S13 | M5. Evaluate on held-out Telcoin changes. |
| S14 | M6. Add Lean and compare the backends on shared fixtures. |
| S15 | Add `langc fmt`, `langc check --json`, `SKILL.md`, `langc mcp` and a token comparison with Python and Rust. |
| S16 | Prepare discovery, pricing and funding files. Offer one paid endpoint and measure usage. |

Support [MavenRain on GitHub Sponsors](https://github.com/sponsors/MavenRain).
