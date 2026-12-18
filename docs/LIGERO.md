# Ligero over one indexed execution

S9 checks the same [RXT1 recording](EXECUTION.md#private-format-rxt1)
as the [S8 STARK](STARK.md). Both read the same 513-byte claim. A
successful check of one proof gives no status to the other. Each verifier
needs its own authentic 64-byte pin. The prover must never be the only
source of that pin.

The claim is about a bounded repair-lang run on committed values. Trust
the checker, compiler, recorder, input reader and delivery of the pins.
A public verifier cannot establish that the recorder built the right
circuit, the tools told the truth, the Rust implementation is correct
or the law is adequate. A role can verifiably report a failure. That
does not discharge an obligation or complete a search.

## Running a pair

Use the [pinned tools](../PIN) from the checkout root. Build with
`make s9-tools` and run `make check-s9`. For the full search also use
`make build/s9-refusals build/s8-refusals build/s8-compare build/s8-controls M1_VENDOR=VENDOR`.
The [scalar, role and search inputs](EXECUTION.md#build-and-run) apply
unchanged. First finish the [compiled and engine runs](TARGETS.md)
and [reference run](M1.md) in separate fresh directories for a search.
The recorder only imports completed results.

For example, use a new private path `D` under a protected parent for
each scalar run. Choose two unused, separately retained paths `S` and
`L` outside `D`. Substitute the absolute paths for these names.

```text
make build/s8-scalar.wasm
build/s9-record scalar D test/s8/scalar.lang build/s8-scalar.wasm checkedSum test/s8/input/overflow.txt
cp -n D/pin S
cp -n D/ligero.pin L
build/s9-record --replay scalar D test/s8/scalar.lang build/s8-scalar.wasm checkedSum test/s8/input/overflow.txt
build/s9-prove D D/ligero.proof
build/s9-verify L D/claim D/ligero.proof
build/s8-prove D D/proof
build/s8-verify S D/claim D/proof
build/s9-paired D S L
```

Check every exit. The copies illustrate local retention before proving.
Use an authenticated channel to supply the expected pins to public
verifiers. Never publish the directory. For a role use `s9-record role`.
For the complete run use `s9-record-live search`. Keep the same recorder
binary, input files and targets for `--replay`. This reruns preprocessing
and compares the recorded bytes without writing. Recording, replay
and proof issuance all leave proof status pending.

| Reader | First input | Second input | Third input |
|---|---|---|---|
| `s8-verify`, `s8-reads`, `s8-controls` | S | D/claim | D/proof |
| `s9-verify`, `s9-reads`, `s9-controls` | L | D/claim | D/ligero.proof |

Only exit 0 of the matching verifier with the right verdict suffices.
The C verifier returns zero on failure and leaves its output unchanged.
The CLI returns 1 for refusal and 2 if it cannot report success.
The public Ligero target links the field, hash, protocol, bounded
reader, relation and verifier. No compiler, private decoder, recorder,
entropy source, prover or store is needed. The read tests count the
application's opens, bytes, EOF and closes. They exclude library and
operating system activity.

The private `s9-paired` check needs both retained pins. On a full
recording also run each of `s8-compare` and `s9-compare` on the recording,
engine and reference directories, in that order. Each `*-refusals`
program takes the recording, compiled run, checked role guest and
role directory. Compare the pins in the recording to the retained
copies before using these local checks. Keep their logs private.

## One trace, two independent indices

The [recorder](../src/proof/recorder.c) first issues the S8 index.
The claim contains that index root and the S8 profile. S9 uses the
original bytes without changing the claim or the format 1 SHA-256
store. Its [indexer](../src/ligero/index.c) checks a canonical
re-encoding byte for byte. It reads the whole framed tape and rejects
unknown, missing, reordered or trailing records. Lengths and tag bytes
are checked before advancing.

* For a scalar the recorder checks the source, recompiles the image
  and constrains the inputs and result. The second reader checks the
  image, named export, arity, frame length, identities and return label.
* For one role it checks all three images and the verifier commitment.
  It re-evaluates the named frame, preserving every 64-bit word.
  Replies 0 through 5 disclose only that a rule was picked. Other
  replies map to the corresponding public outcome.
* Each search pass has seven search calls including exhaustion, six
  authorizations, six validations and one selection. A combined call
  and a review bring the total to 42. The [second reader](../src/ligero/search.c)
  matches canonical decimal streams to the binary frames and recomputes
  every role reply. It checks six ordered rows, one unchanged row,
  all votes, one observation, two matching selections and both patches.
  A partial search, ambiguity or failed extraction cannot yield a
  whole-search verdict.

The [shared importer](../src/proof/bundle.c) checks the frozen inputs,
tool records, two failed preflights, bindings, operations, observations,
receipts and applied patches. The [gates](../src/proof/search.c) bind
the source context, replacement, panic flag, both halves of each u32
reading, direct result, pending debt, schedule, stop and agreement.
The second reader does not rerun the tools. The trusted recorder links
the private bytes to the arithmetic. The public proof checks this
indexed arithmetic. It does not prove execution of the input reader
or knowledge of a preimage of a disclosed digest.

[The guest laws](../targets/ligero.lang) retain the indexed edit,
destination, obligation, evidence and debt through replay. The family
in `viewAcrossChecks` changes with the destination, specification and
obligation. `separateChecks` distinguishes the two typed subjects
and all four combinations of supplied results. These laws describe
the data boundary. Only the C checkers verify proof bytes.

The Ligero pin binds the parameter vector, claim, keyed seal of all
RXT1 bytes and masked fixed root. The S8 and S9 keys come from separate
OS draws. A fresh proof seed supplies witness masks. The exclusive
markers `spent` and `ligero.spent` are independent. Each backend gets
one issuance per recording. Even a failed write can consume it. Never
remove or copy a marker, restore an index or reuse a mask. Record
again with new keys. This rule also applies to backups and retries.

## Interleaved argument

Use the [S8 field](STARK.md#parameters), with prime p = 2013265921,
generator g = 31 and challenge field E = Fp[u] / (u^10 - 31).
Let Q = p^10. The fixed shape in [internal.h](../src/ligero/internal.h)
applies to every supported verdict.

| Quantity | Value |
|---|---:|
| Padded gates N | 16384 |
| Interleaved rows | 16 |
| Message subgroup size h | 1024 |
| Fresh coefficients per encoded row | 1024 |
| Code and sum degree bound, exclusive | 2048 |
| Zero degree bound, exclusive | 8192 |
| Evaluation columns n | 32768 |
| Column draws with replacement | 768 |

Let w have order N and H be generated by w^16. Gate i + 16j lives
at X = w^(16j) in row i. Each column of the code evaluates all rows
at one point of the coset g times the n-th roots of unity, disjoint
from H. For each encoded row interpolate its h values, add
`(X^h - 1) * R(X)` for a fresh uniform polynomial of degree below h,
then evaluate on that coset. Use independent coordinates for E.

The index tree commits to five selectors and three permutation tags
per row. The wire tree commits to three values per row. Padding uses
zero selectors and wire zero. The shared [cycle builder](../src/proof/oracle.c)
links all occurrences of each wire, including padding. The three
position tags are `t = w^i X`, `g t` and `g^2 t`. They are distinct
over all slots. The fixed tag s at each slot points to the next slot
in its cycle.

The [transcript](../src/ligero/hash.c) derives an E-valued pole z from
the pin and wire root. Refuse z in Fp. For each row the auxiliary tree
commits to an encoded ratio with message values

```text
sum over the three slots of v * (s - t) / ((z - t) * (z - s)).
```

Here v is the wire value. Use the corresponding position tag for t.
The [witness](../src/ligero/witness.c) batch-inverts the denominators
on H. An opened column uses the cross-multiplied identity, with no
division. The sum of the ratios over all message points and rows has
one term per distinct pole tag. Its residue is the incoming value
minus the outgoing value. All residues vanish exactly when the copies
agree.

The auxiliary root also fixes three independent pads. Only then draw
the mixing weights. The [three responses](../src/ligero/relation.c)
are affine combinations over E.

| Response | Mixed terms | Required subspace |
|---|---|---|
| Code | All 192 fixed, wire and ratio polynomials | Degree below 2048 |
| Sum | Total ratio times one weight | Degree below 2048 and sum over H zero |
| Zero | Gate and fraction errors per row, plus the verdict error | Degree below 8192 and zero at every point of H |

Each pad is uniform in the corresponding required subspace. The gate
error is `L a + R b + M a b + O c + K`. Its degree is at most 6141.
The verdict error multiplies the first row's first wire minus the
public verdict by `1 + X + ... + X^1023`. This isolates slot zero
and has degree at most 3070. Each denominator factor pair has degree
at most 2048. Their product times the encoded ratio has degree at
most 8191. Each numerator term has degree at most
`2047 + 2047 + 2 * 2048 = 8190`.

The prover interpolates on 8192 evenly spaced coset points. The
verifier evaluates the transmitted coefficients on the full coset.
For the sum, coefficients 0 and 1024 must add to zero. For the zero
test, add the eight coefficients in each residue class modulo 1024.
Every sum must vanish. These are the constant and full remainder,
respectively, modulo X^1024 - 1. They enforce the two conditions on H.

## Encoding and checks

All integers are little-endian u32. Field elements must be below p.
Each E element consists of ten such coordinates in ascending order.
The parameter vector is p, g, 10, N, 16, h, 2048, 8192, n, 768
and the proof byte length. Digests use SHA-512 with the domain
`repair/ligero/1`, suite, tag length, part count, tag and each
length-prefixed part. SHA-512 has suite number 0. The STARK uses
`repair/exec/1`. The cost build uses `repair/ligero-cost/1` and accepts
only its synthetic timing tape.
It cannot issue a live proof. See [the measurements](VALIDATION.md).

The `stream` hash takes two parts, a 64-byte seed and the pair of
stream number and block counter. The counter starts at zero. Read
each digest as 16 words. Streams 1, 2 and 3 supply the pole, mixing
weights and column draws. Stream 10 uses the private index key for
fixed masks. Streams 11, 12 and 13 use the fresh proof seed for wire
masks, ratio masks and response pads. For a field coordinate take
the low 31 bits and reject values at least p. Fail after 128
unsuccessful draws for one coordinate or on counter exhaustion.
Each column draw takes the low 15 bits of one word.

| Proof part in order | Bytes |
|---|---:|
| Keyed seal, index root, wire root, auxiliary root | 256 |
| 2048 code, 2048 sum and 8192 zero coefficients, low order first | 491520 |
| 768 openings of 4536 bytes each | 3483648 |
| Total | 3975424 |

Hash the state and every coefficient byte before choosing columns.
Each draw checks the same position in all three trees. In tree order
read 128, 48 and 190 base words respectively.
Each tree's words are followed by a 64-byte blinding token and 15
sibling digests, from the leaf upward. Leaf hashes bind the tree,
position, words and token. Parent hashes bind the tree, node number
and ordered children. The [reader](../src/ligero/verify.c) checks
all roots, all three evaluations at each draw and exact exhaustion.
There is no accepted prefix or optional suffix.

## Conditional soundness

Consider one ideal public-coin interaction. Assume an authentic, correctly
encoded fixed index, binding commitments to columns before each challenge,
independent uniform field weights, a uniform pole outside Fp and independent
uniform positions after the answers. The following bound concerns a
false arithmetic relation for that index. It gives no guarantee about
the origin of a private file.

Call a column bad if any of its three tests disagrees. An unreadable
column always fails. For the argument one can assign arbitrary canonical
words to such columns and still count them as bad. Put d = 6144.
If more than d columns are bad, sampling misses them with probability
at most `(13/16)^768`. Otherwise consider only answers with at most d
bad columns and passing terminal checks.

1. **Decode the rows together.** Codewords have distance at least
   `32768 - 2047 = 30721`. If one mixed row has no degree-below-2048
   word within distance 2d, hold all other code weights fixed. At most
   one value of its weight can work. Subtracting two successful
   responses and dividing by the weight difference would decode it
   within 2d. Otherwise every row has a unique such word since
   `4d < 30721`. A base-field row decodes over Fp by uniqueness
   under the p-th power map.
2. **Bound their common error set.** If the union of row errors exceeds
   d, take rows until their union U first exceeds d. Then `|U| <= 3d`.
   Fix weights outside this subset. Subtract the selected weighted
   decoded polynomials from the code response. Any two resulting
   polynomials agree on at least `n - |U| - 2d >= 2048` positions
   outside U, so the residual polynomial is fixed. Some position in U
   must pass. At each such position at least one selected row has a
   nonzero error. Agreement imposes one nontrivial affine equation on
   the selected weights, including the fixed pad in its constant term.
   The union bound gives at most `3d/Q`, which also covers step 1's
   alternative of a row too far from the code.
3. **Check the decoded relations.** Outside at most d positions use
   the decoded rows. If a gate, verdict, fraction equation or total
   sum fails on H, choose one failed condition and fix all weights
   except its own. Two successful answers with different weights
   would give its polynomial by subtraction and division. Agreement
   holds on at least `n - 3d = 14336` positions, more than its degree.
   The terminal subspace is linear, so this polynomial would satisfy
   the failed condition. The chance of success is at most `1/Q`.
4. **Check the pole.** The wire words were committed before sampling
   z. Their unique decodings, if they exist, are independent of z.
   On H all denominators are nonzero. An unequal copy cycle gives at
   least one nonzero residue. Clearing the 3N distinct linear factors
   gives a nonzero numerator of degree at most 3N - 1. The chance that
   the sum vanishes at the sampled pole is at most `(3N - 1)/(Q - p)`.

Adding these bounds gives
`(13/16)^768 + (3d + 1)/Q + (3N - 1)/(Q - p)` per ideal attempt.
The sampling term is about 2^-230. It applies only to the ideal
interaction. A real prover can try many transcripts. The bound omits
hash collisions, grinding, reductions for Fiat-Shamir with quantum
oracle access, implementation errors and failures of the trusted
preprocessing. There is no independent audit or concrete quantum bound.

## Hiding and limits

On any set of at most 768 distinct queried points, each 1024-coefficient
mask evaluates surjectively by interpolation. The multiplier X^1024 - 1
is nonzero there. In the ideal model the opened encoded values are
uniform independently of the underlying messages. Repeated draws show
the same values. Each response is translated by an independent uniform
pad in its entire allowed subspace. For an honest witness the unpadded
response lies in that subspace. At opened positions the pad evaluations
are determined by the response and the other opened values. More
openings under a reused index would invalidate this accounting.

Production relies on private OS randomness, the hash streams acting as
independent pseudorandom draws, hiding by keyed seals and per-tree,
per-position column tokens, and a hash model supporting the adaptive
transcript. It uses no lattice, pairing or discrete-log assumption.
The fixed-position argument alone does not prove zero knowledge of
the complete noninteractive protocol in the quantum random oracle model.
Assume secure handling of private files, memory and logs. The public
verdict and equality of public hashes are visible. A guessed low-entropy
input may be testable against an unblinded digest. Timing and local
side channels are outside this argument.
