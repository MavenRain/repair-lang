# repair-lang status

S1 recorded [14 decisions](PLAN.md#12-s1-rulings), specified the
[repair language](../SPEC.md) and checked the host, interval and
storage assumptions. S2 added the [kernel and bounded Wasm target](KERNEL.md).
S3 added the [data presentations and indexed observations](FORMERS.md).
S4 added the [checked SQLite store](STORE.md).
S5 checks a [typed comparison replacement](M0.md) at a supplied site.
S6 [finds the Rust site, checks six candidates and replays the repair](M1.md).
S7 [compiles the checked search to Wasm and Errand](TARGETS.md).
S8 [records and proves bounded executions](EXECUTION.md).
S9 adds [Ligero over the same private trace](LIGERO.md).
S10 [locates Rust comparisons from issue text](M2.md).
S11 [mines typed rules from earlier changes](M3.md).
S12 [checks a repair against reviewed issue requirements](M4.md).
S13 [compares three grammars on held-out Telcoin changes](M5.md).
S14 [checks coordinated edits in Rust and Lean](M6.md).
S15 adds [checked formatting and JSON progress](../SPEC.md#compiler-interface-and-adoption-r9),
a [local MCP server](MCP.md), [four examples](../SKILL.md) and
[measured source lengths](TOKENS.md). S16 adds a [discovery guide](../llms.txt),
[MCP registry record](../server.json), [OpenAPI description](../openapi.json),
[funding manifest](../funding.json) and [local HTTP service](HTTP.md).
[Validation](VALIDATION.md) gives the checkers and the limits of each
result.

## What the Rust check established

In the [planted fixture](../test/fixtures/m1/README.md), `bounded`
uses `n <= limit`. When both arguments are the maximum u32, that
branch attempts to increment the maximum. The unchanged law expects
the limit itself.

S1 supplied the site and alternatives by hand. S6 found the site
from source. Only `<` passed on (4, 8), (9, 8) and (4294967295,
4294967295). The unchanged Errand driver reported `PATH_END` at
`lawBounded` for the other five operators. The runner applied the
diff to a fresh broken copy and checked it again. A clean replay
matched all six edits and verdicts. This result covers only those
three pairs in the supported LLBC fragment.

## What runs today

- `build/langc fmt` verifies the format 1 view before printing it.
  `check --json` reports the checked prefix even when a later law
  fails. `mcp` checks and formats inline guest text over stdio.
  None of these commands grants evidence for a pending external run.

- This checkout checks `Path` and `PathP`, fills open boxes and
  computes transport. Equality has two endpoints, meet and join.
  Inversion uses a filling. Directed reversal swaps two independent
  observations. It gives no proof that an edit can be undone.
- The [prelude](../domain/domain.lang) constructs univalence. The
  [truncation laws](../test/s2/elimination.lang) check the dependent
  eliminator at a point and along a path.
- [Cell and dual laws](../test/s3/) check units, sequencing, focus and
  two views of a marked value. The kernel checks data signatures and
  keeps the tag and every typed field. No guest family declaration
  can add a carrier.
- The closed domain distinguishes an edit from an accepted step.
  A step retains the proposal, receipt and both program indices.
  A location also keeps the scope and target type. The closed model
  supplies a single writable comparison and two ordered operands.
  Only their six typed comparisons can replace it. The constructors
  stay private.
- [M0](M0.md) checks identity on the input bytes, both units,
  associativity and conditional type preservation. It reads a raw
  destination by step receipt and checks its bytes, operator and
  bindings. The [example](../examples/bounded.lang) lists six plans,
  including the input once. Each keeps its Rust obligation open.
- [M1](M1.md) reparses each candidate, runs Charon and rebuilds the
  graph. It records the external check against the candidate, pinned
  claims and driver. A failed law stays open.
- [S7](TARGETS.md) emits separate modules for search, apply-and-check
  and replay. A generated Errand verifier repeats all six checks on
  fresh copies. The two passes matched every edit, candidate hash,
  observation, verdict, selection and applied diff. The saved calls
  also matched in Wasmtime. A failed extraction cannot close a Rust claim.
- [S8](EXECUTION.md) checks an indexed scalar or role call or a
  complete two-pass search. It can prove that a role returned a failure.
  Only a successful check with the trusted pin verifies that execution.
  The compiler and input reader are trusted. Rust, extraction, host
  tools and law adequacy are outside the proof. The
  [security analysis](STARK.md) gives conditional bounds and open
  questions about the concrete hash transcript. There is no audited
  quantum security level or benchmark score.
- [S9](LIGERO.md) indexes the same RXT1 bytes and 513-byte claim
  with separate randomness and a second pin. Either proof can be
  checked alone. The Ligero proof uses 3,975,424 bytes and the STARK
  uses 14,869,952. Each index permits one issuance. The same trust
  boundary applies. The [soundness bound](LIGERO.md#conditional-soundness)
  assumes ideal challenges and binding commitments.
- [M2](M2.md) starts with the issue and a directory of small Rust
  library roots. It records ranked files, functions and comparisons.
  It marks paths the issue cites. A fresh scan and a second graph
  reading must agree before M1 can apply an edit. The adapter accepts
  only its existing comparison profile in `counter.rs`. It runs on
  private copies. A unique ranking leaves the obligation open. The
  [recall checks](VALIDATION.md#s10-issue-localization) cover one plant
  and ten synthetic issues. M5 measures a separate path baseline.
- [M3](M3.md) mines three comparison rules from four changes in two
  earlier commits. A rule learned from two loop conditions proposed
  the `bounded` edit without seeing the target during mining. Both the
  candidate and the applied diff passed on the three frozen pairs.
  Boolean connectives and argument substitutions have synthetic
  controls. Their Rust semantics remain unchecked. The historical
  shape baseline predicts syntax and leaves the obligation open.
- [M4](M4.md) freezes six requirements on five input pairs. The
  proposed `!=` changes a return the issue requires us to keep.
  Only `<` passes. A [one-example review](../test/s12/partial/issue.txt)
  instead leaves three candidates and distinguishes two at (0, 2).
  The [results](VALIDATION.md#s12-reviewed-requirements) are checked
  observations under the LLBC assumptions. Feature requests, unknown
  requirements and unsupported preservation stay open.
- [M5](M5.md) counts 100 distinct changes and 100 recent issues
  with 44 in common. The first five cited paths hit a changed file
  in 70 of 100 distinct cases and 32 of 48 graded recent cases.
  The literal frontend abstained throughout. One assisted review
  of issue #1909 admitted two guards. All ten distinct edits built
  and all failed the finite check and independent suite. No repair
  was established in either cohort. The 52 ungraded recent cases
  remain in the denominator. See [validation](VALIDATION.md#s13-held-out-telcoin-changes).
- [M6](M6.md) changes two comparisons per language on a new
  fixture. Of 36 plans, two passed all eight walks. Only one
  passed all 15 decision pairs as well. All ten single-site plans
  failed. The guest, scalar Wasm, LLBC, Rust and Lean checks
  agree on their shared domains. [Independent replay](VALIDATION.md#s14-coordinated-rust-and-lean-repair)
  matched the full table. A separate Lean proof covers both
  decisions for every pair of unsigned 32-bit inputs. The Rust
  check remains finite. The execution proofs cover individual
  scalar frames. General cross-language equivalence and a Telcoin
  repair remain open.
- Two twisted finite monoids pass, including a noncommutative example.
  Under an explicit observation `(F, act)`, `Reversible` checks both
  inverse equations on a non-identity step and `Independent` checks a
  commuting diamond with distinct midpoints, without erasing step history.
- The [sample](../README.md#try-the-sample) uses a checked fit test.
  Its bounded scalar entries use no imports. Each command checks the
  emitted bytes. The original overflow inputs are now refusals.
- The TinyCC host stores checked definitions by SHA-256. Callers
  keep their hashes on rename. The checker verifies affected bodies,
  tests, contracts and proofs and refuses changes to pinned content.
  Query the graph and open claims with `--db`. Use `snapshot` for a
  standalone file, including committed changes still in the WAL.

## Service status

The CLI and stdio tools remain free. The loopback service quotes
USD 0.01 per complete `check_json` report, including a refusal.
It measures outcomes, retries and redemptions with separate modes
for preview, synthetic fixtures and operator-issued prepaid receipts.
The [local tests](VALIDATION.md#s16-discovery-and-usage) use no funds.

Live traffic, settlements and revenue are unknown. There is no
registration, public service, issuer, payment destination or campaign.
Larger repairs and support beyond the current proof profiles remain open.
