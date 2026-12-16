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

**S1 specification and probes.** The compiler still runs the TinyCC
Wasm kit's arithmetic sample. It can trap on overflow. The Rust check
used an external driver and a supplied site. Automatic search, diff
generation and replay remain future work.

repair-lang will be the language of typed source repairs with
evidence. The [plan](docs/PLAN.md) requires the compiler to reject
every program that could fail at run time. It calls for a single file
of checked definitions, separate Wasm modules for search, apply-and-check
and replay, and an Errand verifier for the whole search. Execution
proofs must be post-quantum and zero-knowledge with no lattice assumption.

## When to use repair-lang

| Task | Use | Example |
|---|---|---|
| Try the kit today | This checkout | Compare `addPrice` in the evaluator and Wasm. |
| Propose a patch and show which requirements it meets | Read the design now. The first automated Rust repair is planned for S6. | Change `n <= limit` to `n < limit` in `bounded`, then replay the search. |
| Automate files, processes or HTTP today | errand-lang | Run a check and collect diagnostics. |
| Edit source with no stated law to check | An ordinary editor | Rename a local variable. |

## Try the sample

From the repository root, use the tools in [PIN](PIN). The existing
test scripts also use ripgrep and awk.

```text
make build
build/langc check examples/entries.lang
build/langc eval examples/entries.lang addPrice 19 23
build/langc build examples/entries.lang -o build/entries.wasm
node test/run-wasm.mjs build/entries.wasm addPrice 19 23
make check
```

The checker prints `ok`. The evaluator and the Wasm export each print
`42`. The full gate also counts matching traps as agreement. Passing
that gate leaves the run-time safety requirement open.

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
  records what the kit can do today.
- [The kit guide](docs/host/README.md), [type formers](formers/FORMERS.md)
  and [Wasm support](formers/tcc-wasm.md) describe the starting kit.
- [Status](docs/STATUS.md) and [validation](docs/VALIDATION.md) record
  what works and what the tests cover.

## License

[MIT](LICENSE-MIT) OR [Apache-2.0](LICENSE-APACHE).
