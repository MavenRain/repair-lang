# repair-lang status

S1 recorded [14 decisions](PLAN.md#12-s1-rulings), specified the
[repair language](../SPEC.md) and checked the host, interval and
storage assumptions. S2 added the [kernel and bounded Wasm target](KERNEL.md).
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
- The [sample](../README.md#try-the-sample) uses a checked fit test.
  Only bounded scalar entries reach Wasm. Each command checks the
  emitted bytes. The original overflow inputs are now refusals.
- TinyCC built SQLite. Two connections saw complete revisions, and
  an explicit single-file snapshot preserved the commit. A live
  main-file copy missed it. The checked definition store is still
  to be built.

## Next slices

S3 must give the base data their allowed finite observational
quotient presentations, check the formers and add twisted finite
monoids. The provisional kernel carriers do not establish R3.

S4 builds the SQLite store before the typed comparison domain in S5
(M0) and automated Rust repair in S6 (M1). S7 compares the three
Wasm modules with the Errand verifier for the entire search. The
[remaining slices](PLAN.md#10-slices) cover execution proofs, larger
repairs, Lean and adoption. None of those results is claimed here.
