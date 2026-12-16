# repair-lang status

S1 recorded [14 decisions](PLAN.md#12-s1-rulings), specified the
[repair language](../SPEC.md) and checked the host, interval and
storage assumptions. Only the arithmetic kit runs in this compiler.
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

- The [kit](../README.md#try-the-sample) checks and evaluates sample
  programs and lowers eligible entries to Wasm. Overflow can still
  trap. The gate counts matching traps as agreement.
- Errand checked path examples and fillings. It also accepts equality
  reversal and lacks a separate directed sort. Vigil checked the
  two-sort examples, including mixed substitution. Neither check
  establishes a repair-lang kernel.
- TinyCC built SQLite. Two connections saw complete revisions, and
  an explicit single-file snapshot preserved the commit. A live
  main-file copy missed it. The checked definition store is still
  to be built.

## Next slices

S2 ports the Errand kernel and checker. Equality uses a Dedekind
interval with inversion by filling. Directed steps use twisted pairs.
The compiler must refuse a program when it cannot prove safety.
S3 checks the allowed quotients, including the base data.

S4 builds the SQLite store before the typed comparison domain in S5
(M0) and automated Rust repair in S6 (M1). S7 compares the three
Wasm modules with the Errand verifier for the entire search. The
[remaining slices](PLAN.md#10-slices) cover execution proofs, larger
repairs, Lean and adoption. None of those results is claimed here.
