# repair-lang

In a broken copy of a small Rust function `bounded`, the comparison
`n < limit` has become `n <= limit`. The law `lawBounded` now fails.
Which single edit repairs the function, and what shows that the edited
program meets the law?

The [design](design/DESIGN.md) answers with a typed edit plan, a
unified diff and evidence for every obligation. The seed grammar has
six comparison operators. The design reports a manual probe in which
one operator passed and the other five failed at the same law. An
obligation with no evidence stays open and is reported as unresolved.

**S0 seed.** Only the TinyCC Wasm kit's arithmetic sample runs today.
It can trap on overflow. This checkout has no repair domain, no source
adapter, no search and no proof system.

repair-lang will be the language of typed source repairs with
evidence. The [plan](docs/PLAN.md) requires the compiler to reject
every program that could fail at run time. It calls for a single file
of checked definitions, a Wasm module, Errand verification programs
and post-quantum zero-knowledge proofs of executions without lattice
assumptions.

## When to use repair-lang

| Task | Use | Example |
|---|---|---|
| Try the kit today | This checkout | Compare `addPrice` in the evaluator and Wasm. |
| Propose a patch and show which requirements it meets | Read the design now. The first checked repair is planned for S5. | Change `n <= limit` to `n < limit` in `bounded`, then replay the search. |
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
- [The plan](docs/PLAN.md) records requirements and questions for S1.
- [The design](design/DESIGN.md) gives the goal, the language
  contract, the laws and the milestones M0 to M6. It names fixtures
  and tools that are not in this repository yet.
- [The adoption brief](design/ADOPTION.md) gives the agent tooling,
  discovery and funding criteria.
- [SPEC.md](SPEC.md) and [the host probe](probe/CAPABILITY.md) are S1 templates.
- [The kit guide](docs/host/README.md), [type formers](formers/FORMERS.md)
  and [Wasm support](formers/tcc-wasm.md) describe the starting kit.
- [Status](docs/STATUS.md) and [validation](docs/VALIDATION.md) record
  what works and what the tests cover.

## License

[MIT](LICENSE-MIT) OR [Apache-2.0](LICENSE-APACHE).
