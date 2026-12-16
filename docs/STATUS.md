# repair-lang status

S1 recorded [14 decisions](PLAN.md#12-s1-rulings), specified the
[repair language](../SPEC.md) and checked the host, interval and
storage assumptions. S2 added the [kernel and bounded Wasm target](KERNEL.md).
S3 added the [data presentations and indexed observations](FORMERS.md).
S4 added the [checked SQLite store](STORE.md).
[Validation](VALIDATION.md) gives the checkers and the limits of each
result.

## What the Rust check established

In the [planted fixture](../test/fixtures/m1/README.md), `bounded`
uses `n <= limit`. When both arguments are the maximum u32, that
branch attempts to increment the maximum. The unchanged law expects
the limit itself.

With the site and six alternatives supplied by hand, only `<` passed
all three input pairs. The external Errand proof driver reported
`PATH_END` at `lawBounded` for every other operator. S1 did not locate
the site automatically, generate a patch or replay a search.

## What runs today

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
  A location also keeps the scope and target type. Guest code cannot
  issue a writable site, scoped expression, checked step or proof
  receipt. No external adapter issues these inputs yet.
- Two twisted finite monoids pass, including a noncommutative example.
  Under an explicit observation `(F, act)`, `Reversible` checks both
  inverse equations on a non-identity step and `Independent` checks a
  commuting diamond with distinct midpoints, without erasing step history.
- The [sample](../README.md#try-the-sample) uses a checked fit test.
  Only bounded scalar entries reach Wasm. Each command checks the
  emitted bytes. The original overflow inputs are now refusals.
- The TinyCC host stores checked definitions by SHA-256. Callers
  keep their hashes on rename. The checker verifies affected bodies,
  tests, contracts and proofs and refuses changes to pinned content.
  Query the graph and open claims with `--db`. Use `snapshot` for a
  standalone file, including committed changes still in the WAL.

## Next slices

S5 builds the typed comparison domain (M0). S6 automates the Rust
repair (M1). S7 compares the three
Wasm modules with the Errand verifier for the entire search. The
[remaining slices](PLAN.md#10-slices) cover execution proofs, larger
repairs, Lean and adoption. None of those results is claimed here.
