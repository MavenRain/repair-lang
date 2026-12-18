# Private execution proofs

This guide describes the S8 commands and the shared trace. For two
proofs, start with the [S9 paired recorder](LIGERO.md#running-a-pair).
Retain both pins before proving and use the same RXT1 file for both
backends. Never issue a second proof from either index.

S8 checks one indexed repair-lang execution. The public verifier reads
an expected pin, a claim and a STARK proof. A match establishes the
arithmetic relation for that index and verdict, subject to the
[security assumptions](STARK.md). The indexer checks types, compiles
the program and binds external records to the relation. Trust that step.
Rust, Charon, the extractor, other host tools and the adequacy of the
laws remain outside the proof. No result here establishes a general Rust
property, a benchmark score or a transformation between arbitrary programs.

## Which result counts

Obtain the 64-byte pin directly from the trusted recorder before handing
the recording to the prover. Retain it separately. Anyone can construct
a different circuit and a self-consistent pin. A pin supplied only by the
proof sender does not authenticate a repair claim.

Only exit 0 from the matching `s8-verify` with that independent pin
gives the indexed execution STARK status. Check its verdict too. A valid
proof can report a failed extraction. Successful recording, a byte-for-byte
private replay and proof generation each leave verification pending. No
command promotes an external observation into `Step` or `Satisfies`. No
command changes a store row. Keep the matching binaries with each bundle.

## Build and run

Use [the pinned tools](../PIN) from the checkout root. The recorder and
prover use OS entropy and SHA-512. The verifier has no RNG, writer,
compiler, parser, store or external process runner. Set `OPENSSL_PREFIX`
if the OpenSSL headers and libcrypto are in a different directory.

Run the following targets separately. Replace uppercase placeholders with
paths, using a new absolute private directory for each recording.

```text
make s8-tools
make check-s8
make check-s8-sanitize
```

A scalar recording needs the checked guest, the emitted Wasm file, the
export and a single private frame. A frame is canonical unsigned decimal
words separated by commas with one final LF. Supply exactly the arguments
followed by the observed result. Use the 64-bit pattern for a negative
Wasm spelling. An incorrect expected result fails recording.

```text
build/langc build test/s8/scalar.lang -o build/s8-scalar.wasm
build/s8-record scalar PRIVATE test/s8/scalar.lang build/s8-scalar.wasm checkedSum test/s8/input/overflow.txt
build/s8-record --replay scalar PRIVATE test/s8/scalar.lang build/s8-scalar.wasm checkedSum test/s8/input/overflow.txt
```

For a single role, generate the [targets](TARGETS.md) first. Use
`search`, `apply_check` or `replay` with the corresponding frame.
The following example records a typed failure.

```text
make roles
build/s8-record role PRIVATE build/repair.lang build/roles apply_check test/s8/input/extraction.txt
```

For a whole search, finish `check-s7-live`, `check-s7-engine` and
`check-m1-live` independently as in [TARGETS](TARGETS.md) and [M1](M1.md).
The S8 importer opens only completed runs. Supply the original compiled
bundle and its matching guest and targets. Never give old results, a
location, an intended winner or a reference execution to the search.

```text
make build/s8-record-live M1_VENDOR=VENDOR
build/s8-record-live search PRIVATE build/repair.lang build/roles COMPILED
build/s8-record-live --replay search PRIVATE build/repair.lang build/roles COMPILED
```

For any of these modes, preserve the original pin via a trusted channel.
Use the same exact recorder binary for private replay. It rebuilds the
relation from the saved inputs, using the old private key for blinding,
and compares the encoded trace, private seal, claim and pin without writing.
The following two commands run on the respective private and public sides.

```text
build/s8-prove PRIVATE PRIVATE/proof
build/s8-verify EXPECTED_PIN PUBLIC/claim PUBLIC/proof
```

Use the freshly issued claim and proof as the two public files. Do not
publish the directory. The prover creates `spent` exclusively before
producing a proof. Never copy the recording for a second proof. An
interruption, failed write or missing output can consume the recording.
Record again with fresh randomness. Files are created exclusively with
mode 0600 in a new 0700 directory. A partial file is never evidence.
Protect the parent directories and private logs. These files are not
encrypted at rest.

For a local integration test use the following targets instead of the
manual proof sequence. Here the same local fixture supplies the expected
pin. This tests mechanics and confers no external trust.

```text
make check-s8-live M1_VENDOR=VENDOR M1_OUT=COMPILED S8_OUT=FRESH
make check-s8-compare S8_OUT=FRESH ENGINE_OUT=ENGINE REFERENCE_OUT=REFERENCE
```

The first target replays, proves, verifies and exercises public and
private refusals. The second checks the proof and private trace before
comparing all 42 frames against 21 pairs of Wasmtime inputs and outputs.
It compares both passes to both reference passes, including candidate
bytes, observations, fixed law, harness, diff and fresh patch checks.
It tests for selected plaintext copies. That test alone cannot establish
hiding.

## What the index fixes

The [guest laws](../targets/execution.lang) supplement the S7 policy
and obligations. The recorder checks both versions and requires unchanged
role images. The claim covers the actual checked bytes. The public verdict
for a picked rule reveals no operator. An `ExecutionRow` retains the
program, indexed edit, destination, specification, dependent obligation,
receipt, event and pending report. `rowAcrossChecks` transports that exact
family. The composition law shares the intermediate revision. A replay can
return a row only at the expected type and with equality to the saved row.
The `replayAndDebt` law checks all seven event cases on a final receipt.
The pending obligation stays indexed by the original source, edit,
destination and specification. A different winning row cannot discharge
it. Only the reply sent to the S7 entry uses a numeric label.

The compiler and reader are trusted preprocessing. They translate these
values to gates and copy constraints. The arithmetic argument checks those
constraints. It does not parse source, prove the compiler correct or run
a hash function inside the trace. The trusted pin binds the private
index root and the digests of its corresponding inputs together. A
verifier without a trusted mapping between the two could check only
satisfiability of a prover-chosen relation.

| Entry | Arithmetic checked for the pinned inputs | Trusted preparation |
|---|---|---|
| Scalar | Exact word operations, flags, both arms, active writes and returned word | Load and check the closed guest, lower it, regenerate and certify the entire module and compare every byte |
| Single role | Complete equality and choice tree over all word bits, reply and hidden-choice projection | Check the shared prefix, policy and compiler obligations, compare three modules and the Errand verifier, run the independent byte reader |
| Whole search | Both orders, filters, budget, stop, unchanged count, authorization, byte replacements, observations, debt, selection and replay below | Rebind the typed operation and both operands, reparse each destination, read the frozen driver and validate external record links |

For a scalar, the checked IR uses eight little-endian base-256 digits.
New digits and carries are reconstructed from constrained bits. Sums,
carry-out, comparisons and saturating subtraction use bounded carries.
Products use schoolbook columns below 2^19. The Wasm product retains
the low eight digits. Division and remainder constrain all sixteen
digits of `q*d+r`, equality to the dividend and `r<d`. A zero divisor
in an inactive arm maps to one as in the byte writer. Flag parameters
become true only on the exact word 1. Input, constant and expected
output digits are fixed by the index. No 64-bit word is reduced to
one field element.

Role frames keep 22, 22 and 20 bits in three limbs. Equality checks
all three. Equal wire identities can share a test. The policy uses
a finite code only at the ABI. A full run accepts the frozen six-rule
grammar and three observation pairs. Its role fields must all be
labels. The guest filters the proposals and checks the grammar, budget
and unchanged count. The two passes each have seven search calls
including the stop, six authorizations, six event checks and one
selection. Two more calls compare the passes.

The source token comes from discovery. The gate system checks the
ordered rule, token encoding and exact unchanged bytes before and
after each edit, in groups of at most three bytes. The reader checks
the scope, operand bindings, token lengths and spans. It checks the
operation, candidate, extraction, graph, evidence and receipt bytes
together. It obtains the three required words from the frozen law.
The gates check both halves of each observed u32, distinguish panic,
compare the direct verdict and retain debt on failure. The preflight
must fail and is separate from the single unchanged row. Both passes
must select uniquely, match the reapplied patch and agree on every
vote. A fresh patch recheck is required in each pass.

## Private format RXT1

S8 and S9 share this file. It holds the arithmetic trace and the
private replay data. It contains no Merkle paths, FRI folds or raw
random seeds. Integers use little endian. The size cap is 12 MiB.
There is no struct dump, padding between fields or trailing extension.

| Offset or order | Encoding |
|---|---|
| 0 | Four ASCII bytes `RXT1` |
| 4 | Five u32 values for the prime, padded row count, actual row count, value count and tape length |
| 24 | The 513-byte claim, including the first backend's index commitment |
| 537 | Actual rows, each three u32 wire numbers followed by five canonical field elements in order L, R, M, O, K |
| After rows | Value count canonical field elements. One element is a u32 strictly below the prime |
| After values | At most 8 MiB of ordered records. Each is a nonzero u8 tag length, tag bytes without NUL, u32 value length and the exact bytes |

There are 3 to 16,384 active rows and 1 to 49,152 values. Wire zero
denotes zero. Row zero carries the verdict in its first wire. Every
row satisfies `L*a + R*b + M*a*b + O*c + K = 0`. Equal IDs must agree
across all three columns. Padding uses zero selectors and wire zero.
The trace parser rejects invalid ranges, copies, arithmetic, lengths
and verdicts. The private replay checks the semantic schedule.

The tape starts with guest bytes and mode. Scalar data include the domain,
module, export and 64-bit arguments and return. Role data include all
images, generated verifier, shared domain, obligations and trace laws.
For a search the tape also holds the tool manifests, command records,
stdout, stderr, frozen files, inputs, operations, receipts, observations
and patch data in import order. Each role evaluation appends its name
and the complete little-endian frame with reply. The seal binds every
private byte. Keep the matching inputs and executables for rechecking.

## Public format

The claim comprises eight consecutive 64-byte digests and one byte.
No counts, paths, witness values, raw tool output or private seeds are
public fields. Only the last byte is a verdict. The S8 pin is a
separate digest of the canonical claim. The [S9 pin](LIGERO.md#one-trace-two-independent-indices)
binds that same claim, the Ligero parameters, a separate seal of the
complete trace and the Ligero fixed commitment.

| Field in order | Commitment |
|---|---|
| PROFILE | Version, suite, prime, generator, extension degree, domain sizes, degree bound, mask, queries and terminal size |
| GUEST | Exact checked source bytes |
| LIBRARY | Exact closed or shared domain bytes |
| GUARDS | Recorder executable digest and scalar guard version or actual role obligations and trace laws |
| ARTIFACTS | Exact Wasm bytes and, for roles, generated Errand verifier bytes |
| LAWS | Checked inputs containing the laws. A search adds the fixed specification, driver, observer and assumptions |
| TOOLS | Blinded commitment to the whole private tape |
| INDEX | Root of the masked selectors and copy permutation |
| Verdict | Codes 0 through 13 in the order below |

0 means scalar return. Codes 1 through 5 mean picked, exhausted,
no match, counterexample and bounded observation. Codes 6 through
10 mean stale, tool refusal, extraction failure, unsupported semantics
and budget exhaustion. Codes 11 through 13 mean malformed, ambiguous
and whole search replayed. Treat the claim as an assertion until
the checker accepts. The [proof format](STARK.md) is separate.

The public code and law digests reveal equality and can confirm guesses.
The program being executed is distinct from the private Rust input.
Fresh secret blinding protects tape and index commitments. A verifier
also learns the verdict and the fixed profile's scope. A public
three-pair verdict cannot imply a property for all Rust inputs.

## Refusal boundary

The scalar profile covers one certified, first-order word export with
a bounded expression tree and no heap, recursion, loop or dynamic call.
The role profile covers the three checked S7 entry points. A single
call can prove a typed refusal, failure, ambiguity or exhausted budget.
A failure of the host cannot stand in for such a call. A whole-search
proof currently requires a complete S7 Wasm and Errand exchange with
one winner, all six rows and both fresh patch checks. Unknown tools,
different law or observer bytes, missing extraction, partial runs,
extra or omitted calls, other grammars and over-limit executions are
outside that profile. Refuse them. No general proof is offered for the
compiler, raw Wasm from a different writer, unmodeled edits or a
partially executed search. Support for all future compiled runs remains
a goal. The proof backend never changes totality, constructors,
canonical views, snapshots or rollback rules.
