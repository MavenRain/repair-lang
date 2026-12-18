# Compile and replay a checked repair

S7 supports the [M1 comparison search](M1.md). Start with the broken
source, function name, claim, toolchain and grammar. The output is
an ordered plan, an applied diff and a trace for every candidate.
The result is external evidence on three input pairs.

## Build and run

Use TinyCC, WABT and an Errand checker. `ERRAND` selects the Errand
executable. This checkout's `build/langc` checks repair-lang.

```text
make check-roles
```

This assembles [the search](../examples/search.lang) and
[role definitions](../targets/policy.lang) in `build/repair.lang`.
It runs `build/langc targets build/repair.lang build/roles` with an
existing output directory. The result is three modules and
`build/roles/verify.lang`. The compiler reports byte counts, bounds
and digests. Make validates the modules, checks the generated program
with Errand and runs the [controls](../test/s7/). Use a complete
successful build. A write failure can leave an incomplete directory.

For a live run, substitute absolute paths. Use the [M1 inputs](M1.md#run-the-checks)
for `VENDOR` and `GRAPH`, and a new directory name for `OUT`.
The parent must exist. Keep the inputs read-only.

```text
make check-s7-live M1_VENDOR=VENDOR M1_GRAPH=GRAPH M1_OUT=OUT
```

The generated program has one live entry, `main`. It takes the repository
root, graph checkout, home directory, vendor tree and output path in that
order. Only this gate runs both compiled targets on Rust. The separate
acceptance program reads the results after the comparison.

An optional independent check takes the absolute Wasmtime executable
`BIN`, the completed run `OUT` and another unused directory `FRESH`.

```text
make check-s7-engine WASMTIME=BIN M1_OUT=OUT ENGINE_OUT=FRESH
```

It compares both saved streams and passes each input to Wasmtime as
a total lookup in a small fixture. It checks the pinned image on stdin.
The three extra controls use a high word, a failed extraction and a
changed last row. Neither search reads the engine fixtures.

## What the compiler checks

The [compiler](../src/roles/compile.c) loads the same shared prefix as
the parser adapter. It excludes the fixed-site M0 definitions. It checks
the submitted program first, including the marked laws, the six different
constructors in order and the closed value six at `Fin 7`. Each required
law must refer to its subject in its checked type. It checks the same
input again with the [compiler obligations](../targets/obligations.lang)
appended. The open paths check the admission guards with arbitrary
remaining words. The guest cannot use these later declarations.

The [scalar gate](KERNEL.md#the-wasm-boundary) still runs. Specializing
the three entries at fresh input variables may leave only labels, reads,
equality and two-arm choices. A raw read cannot be a reply. Proof terms
have been checked by this point. Each bounded decision tree feeds both
the [Wasm writer](../src/roles/wasm.c) and the [Errand writer](../src/roles/errand.c).
No guest text enters generated code. The latter links the [typed word
interface](../targets/abi.lang), [checks](../targets/laws.lang), bounded
M1 effects and [verification program](../targets/verify.lang). It omits
the hand-written scheduler, selector and entry point.

## Module interface

Each module imports one function from `repair` in section 2. Its type is
`(i64) -> i64`. The sole export has type `() -> i64`. A call reads each
field exactly once in ascending order. The host supplies an immutable
record and a total lookup. No host effect is reachable from a module.

| File and export | Import | Fields in order |
|---|---|---|
| `search.wasm`, `search` | `proposal` | slot, budget, count, filters, source tag, unchanged count, six proposed tags |
| `apply_check.wasm`, `apply_check` | `application` | slot, planned tag, applied tag, binding, event, direct check, pending, receipt |
| `replay.wasm`, `replay` | `comparison` | count, preflight, stop, agreement, six original events, six replay events |

A flag is checked against its required value, including every high bit.
The fields are full words at this boundary. The guest uses `Nat` here,
with `Fin 6` for checked positions and `CmpOp` for operators. Errand
uses signed `Int` spellings for word patterns. The C host accepts
canonical unsigned words too. It accepts 1 to 128 complete vectors,
one comma-separated argument per vector, and emits one decimal reply
per line. It rejects a malformed vector before printing any answers.

| Reply | Meaning |
|---|---|
| 0 through 5 | The tag for `<`, `<=`, `>`, `>=`, `==`, `!=`, respectively |
| 6 | End of the grammar |
| 7 | No passing candidate |
| 8 or 9 | Counterexample or success in the fixed scope |
| 10 through 14 | Stale input, tool refusal, failed extraction, unsupported semantics, exhausted budget |
| 15 or 16 | Malformed input or multiple winners |

Search asks for slots 0 through 6. The grammar and budget are both
six. Source and operand checks must pass, the source tag must be legal,
and the exact ordered six tags must include the unchanged row once.
The last slot must return 6. Each edit is authorized with a valid
binding, pending 1, receipt 0 and the sentinel 6 in the applied, event
and direct fields. The second call checks the actual tag, linked
receipt, two readings and pending bit. Only 9 clears this obligation.
An error may identify a failed attempt. It never establishes a claim.

Replay requires the separate failed baseline (8), six rows, agreement
of the complete records and stop 6. It compares every pair of events.
An unresolved row prevents selection even when a prior row passed.
Exactly one witness selects a tag. An early budget stop returns 14.

## Limits and evidence

The [byte reader](../src/roles/scan.c) checks the complete layout,
minimal lengths, names, types, every import call and both arms, including
unselected code. It checks private local slots and stack types. There
is no memory, loop, indirect call, division or trap instruction. The
standalone S2 reader still rejects all imports.

| Resource | Bound |
|---|---:|
| Guest and generated verifier | 1 MiB each |
| Module | 65536 bytes |
| Role tree | 2048 nodes, 48 levels |
| Input locals and operand stack | 16 each |
| Scanned instructions including both arms | 16384 |
| External command | 180 seconds, 1 MiB stdout, 256 KiB stderr |
| Canonical plan and selected diff | 24576 and 32768 bytes |

Errand freezes the guest, obligations, modules, verifier, adapter, parser,
toolchain, claims, reader and assumptions before search. It checks the
manifests again at close. The first pass uses the Wasm byte reader.
It compares the exact reply stream with the generated functions before
using it. A fresh pass uses those functions directly. Both passes parse
the broken source, run preflight, check every candidate on its own copy
and check the applied diff on another copy. Search has no model calls,
known offset, previous candidate, selected patch or acceptance table.

Each of `first/` and `replay/` contains the following outputs.

| File | What to inspect |
|---|---|
| `scope.txt` | Profile, source, guest, library, guards, claim, baseline count and stop |
| `plan.jsonl` | Six complete operations with spans, operand identities, types and digests |
| `row-N/` | Operation, source, extraction, readings, command records, evidence and receipt |
| `trace.tsv` | Row number, tags, operation, candidate, verdict, debt, event and receipt hashes |
| `results.tsv` | Every verdict and the three readings |
| `selected.json`, `selected.diff`, `patched/` | Selected operation, unified diff and independent patch check |

The index links a word decision to its own typed plan and evidence.
The guest's `Linked` family keeps a receipt and report indexed by the
original program, edit, destination, specification and obligation.
Errand checks the exact operation, candidate and evidence bytes and
the receipt fields. It compares the semantic rows across runs. Command
paths differ, so each run checks its own evidence and receipt digests.
`comparison.txt` records agreement. A failure to extract or run a tool
stops the pass without a law verdict.

The result depends on the [M1 tools](M1.md#trust-and-limits), the
compiler, byte reader, Errand runtime, filesystem and total host lookup.
Hashes identify bytes. These checks give no execution proof, Rust
equivalence theorem, claim about other inputs or benchmark score.
For the separate proof of a recorded S7 execution see [S8](EXECUTION.md).
Keep the matching checker and all private inputs for replay.
