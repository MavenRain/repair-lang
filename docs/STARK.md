# Indexed STARK with binary FRI

This note specifies S8. Start with the [statement and trust
boundary](EXECUTION.md). A trusted recorder fixes the program, the
interpretation of the external bytes and the circuit. The proof checks
repair-lang arithmetic on those committed values. It gives no guarantee
about Rust, extraction, a host tool or the adequacy of a law.

This is a transparent hash-based argument with a private index. There is
no secret setup trapdoor. Index authenticity still matters. Use fresh
randomness and one proof per index. The intended security model is a
quantum-accessible random oracle with honest, private local randomness.
The analysis below separates the algebra from the assumptions in the
concrete implementation. There is no independent audit or production
security rating.

## Parameters

| Symbol | Value | Meaning |
|---|---:|---|
| p | 2013265921 | Base field modulus |
| g | 31 | Multiplicative generator |
| E | Fp[u] / (u^10 - 31) | Challenge field, about 309 bits |
| N | 16384 | Rows including padding |
| M | 524288 | Evaluation domain size |
| q | 1024 | Independent query pairs, with replacement |
| t | 4096 | Random coefficients per masked column |
| B | 20480 | N + t, exclusive masked degree bound |
| D | 65536 | Exclusive mixed degree bound |
| Folds | 12 | Halve domain and bound at each step |
| Last | 16 | Coefficients over E on a final domain of size 128 |

The field test checks that 31 has order p-1. It tests the exponents
p-1 and (p-1)/r for r in {2,3,5}, all prime factors since
p-1 = 15 * 2^27. Full order also certifies primality. A root of
u^10 = 31 must have order 10(p-1), since 2 and 5 divide p-1.
The least positive k with 10(p-1) dividing p^k-1 is 10. Indeed
1+p+...+p^(k-1) is k modulo 10. Thus the extension has degree 10.
The implementation reduces products in batches of at most four
base products before accumulating. Four times (p-1)^2 fits in u64.

Use H, the subgroup of order N with generator w, and L, the coset
g times the subgroup of order M. Both use the positive root
`g^((p-1)/order)`. L misses H and 1. A rotation by w advances 32
positions in L. The three wire tags x, gx and g^2 x are disjoint on H.

## Relation

Write the three wire columns as A, Bwire, C. Five selector columns
Lq, Rq, Mq, Oq, Kq describe arithmetic. Three more fixed columns
S0, S1, S2 map each cell tag to the next tag with the same wire ID,
wrapping at the last occurrence. On H require

```text
Lq*A + Rq*Bwire + Mq*A*Bwire + Oq*C + Kq = 0
A(1) = public verdict
Z(1) = 1
Z(x) * product_j (Wj(x) + beta * tag_j(x) + gamma)
  = Z(w*x) * product_j (Wj(x) + beta * Sj(x) + gamma)
```

Here W is the triple of wires. The first commitment after the fixed
index binds all three wires and an independent degree-below-D pad over
E. Draw beta and gamma next. Construct the running product Z over E.
Refuse a zero denominator. For honest inputs that event has probability
at most 3N/|E| with independent uniform challenges.

Interpolate the eight fixed columns, three wires and Z on H. For
each, add `(X^N-1) R(X)` with fresh coefficients and degree R below
t. Commit to their evaluations on L. Use base-field masks on base
columns and extension-field masks on Z. The pad is a separate
polynomial with D uniform extension coefficients. Evaluating the pad
on the unshifted subgroup simply rescales its coefficients by known
nonzero powers of g in coset coordinates.

After the Z commitment, draw 28 independent extension coefficients in
the ideal interactive protocol. Form one virtual oracle on L. Start
with the pad. For each of the twelve columns f add independent multiples
of f and `X^(D-B) f`. Add independent multiples of four quotient values

* the arithmetic left side divided by X^N-1
* the difference of the two running-product sides divided by X^N-1
* (Z-1) divided by X-1
* (A-verdict) divided by X-1.

No denominator vanishes on L. The largest numerator has degree at most
4(B-1) = 81916. Subtracting N gives 65532, below D. The two weights
per column keep the smaller bound enforceable.

## Folding and bytes

The fold is the binary Reed-Solomon proximity test of
[Ben-Sasson, Bentov, Horesh and Riabzev](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ICALP.2018.14).
At x and -x take the even part plus a fresh challenge times the odd
part. The next domain point is x^2.

```text
fold(f, x, a) = (f(x)+f(-x))/2 + a*(f(x)-f(-x))/(2*x)
```

Commit to each intermediate folded table before drawing its next
challenge. Interpolate the final 128 values and reject any nonzero
coefficient at or above 16. The verifier takes only the 16 canonical
coefficients. It checks the final equality by direct evaluation at each
queried point. Neither side accepts a polynomial by truncation.

SHA-512 digests are 64 bytes. Encode all u32s little endian. An
extension element has ten canonical u32s, constant term first. Prefix
every hash with the 13 bytes `repair/exec/1`, the tag length and
argument count as two u32s, then the tag and each length-prefixed
argument. Each length is a u32. Calibration has its own domain
`repair/cost/1`. A calibration proof cannot pass the live verifier.
The store and external SHA-256 tags retain their original formats.

The [hash implementation](../src/proof/hash.c) fixes the tags. A leaf
binds the tree number and pair index followed by both rows. The first
three trees also include a separate per-leaf blinding digest derived
from the corresponding private seed, tree and index. Internal nodes
bind the tree, heap index and ordered children. The root is index 1.
Each pair stores the first half point and its negative in that order.

The [transcript](../src/proof/protocol.c) starts with the exact claim
and wire root. Chain the Z root, each numbered fold and the terminal
coefficients. Fold zero uses the Z root with a separate tag after the
mixing challenge. For each later fold use the preceding fold root.
Expand independent hash domains for the permutation, mixing, fold and
query coins (1 through 4), column masks (10 through 12) and pad (20).
Each expansion block hashes a seed and a pair of u32s for domain and
counter starting at zero. Take the low 31 bits of each word for a
field sample and reject values at least p. Stop after 128 attempts per
sample. The ideal probability of exhausting a single sample is below
2^-512. Query indices use 18 low bits directly.

| Proof component | Bytes |
|---|---:|
| Wire, Z and eleven intermediate fold roots | 832 |
| Last 16 extension coefficients | 640 |
| 1024 queries of 14520 bytes each | 14868480 |
| Total | 14869952 |

The key root is in the claim. An opening has two rows of words, a
64-byte blinding digest for trees 0 to 2 only, then one 64-byte sibling
per level, bottom up. Tree numbers start at zero. The first three
widths are 8, 13 and 10. Each first tree has height 18. Each query
opens the fixed and wire trees once and Z twice, at the base pair and
its rotation. A wrap exchanges the two rotated rows. Each subsequent
tree has width 10 and one less level. The verifier recomputes the first
pair from earlier openings, checks the appropriate sign at every fold,
authenticates every path and consumes the exact proof length.

## Soundness of the ideal oracle checks

Here is a conservative unique-decoding argument for these parameters.
It assumes binding tables, an authentic index, independent uniform
challenges and a fixed statement. It does not count hash or compiler
failures. The distance threshold is 1/4. The code rate is 1/8.

**Combining two tables.** Give each position an integer weight between
zero and M/n on a domain of size n, with total at most M. Say a table
is close if some polynomial of degree below n/8 agrees at weight at
least 3M/4. For several tables require agreement on the same positions.

Suppose more than M distinct scalars a make U + a V close, jointly
with any other fixed tables. Choose two successes and interpolate
the two corresponding polynomials in a. The polynomial for any third
success has to be the resulting affine combination. All three agree
with their tables on a common set of weight at least M/4, hence at
least n/4 points. This exceeds the degree bound. Likewise the fitted
polynomials for the other tables are unique. At any position where
U and V do not both fit their interpolants at most one scalar can
match. Exclude that scalar for each position. There are at most n
exclusions, so one success remains. It witnesses joint closeness of
U, V and the other tables. This argument also applies with the pad
as the fixed affine term.

**Mixing.** Peel off one coin at a time. Unless all tables are jointly
close, the chance of a close mixture is at most 28M/|E| by the preceding
argument and a union bound. Start with weight one at every point. If
the mixture has these fits, each shifted column must equal the unshifted
fit times X^(D-B) as a polynomial. They agree on at least 3M/4 points
and their difference has degree below 2D. Thus each unshifted fit has
degree below B. The committed fixed columns have their true low-degree
fits. The wire fits, if they exist, are unique before beta and gamma
are drawn. A base-field table's unique fit has base-field coefficients,
by applying Frobenius.

**Constraints.** Intersect the joint agreement set with its rotation
for Z. At least M/2 points remain. Multiply the quotient fits by their
divisors. Each of the four resulting polynomial identities has
difference of degree below D+N = 81920, less than M/2. Thus all hold
on H as well. The fixed selectors enforce every gate and the public
verdict is the first A value.

With Z(1)=1 the recurrence implies equality of the two full products
on H. This follows by substitution around the cycle even without
dividing by any factor. As formal polynomials in beta and gamma,
unique factorization of the linear factors, monic in gamma, and
distinct tags imply equality of the wire values carried around
each copy cycle. If a wire is inconsistent the difference is nonzero
and has total degree at most 3N. Its random evaluation vanishes with
probability at most 3N/|E|. This step needs the wire root before either
coin.

**Folding.** After a fold carry the sum of the weights at x and -x
to x^2 only if the proposed value there equals the computed fold.
Otherwise give it zero weight. The cap on the weight doubles as n
halves. If a close next table is possible, the computed even part plus
the challenge times the odd part has a close polynomial on the squared
domain with the summed weights before dropping failures. More than M
successful challenges would give common fits for both parts by the
two-table argument. Interleaving their coefficients gives a close
fit for the prior table. Thus a move from far to close costs at most
M/|E| per fold, even if the next table depends on that coin.

A terminal polynomial with at least 3M/4 surviving weight would be
close. Otherwise at most 3/4 of complete paths pass. A uniformly
chosen first pair accounts for both signs. The probability that
all 1024 independent paths pass is at most (3/4)^1024, about 2^-425.

The sum of these interactive error terms is at most

```text
(3N + (28 + 12) M) / |E| + (3/4)^1024 < 2^-284.
```

These are bounds for ideal coins and oracles. They are not bits of
security for a proof file. The argument follows the progression of
bad states round by round. See also the distinctions in
[Fiat-Shamir Security of FRI and Related SNARKs](https://eprint.iacr.org/2023/1071).

## Hiding and the hash-only decision

The intended property is computational zero knowledge for one honest
recording and its one proof, given the public hashes and verdict. The
indexer, prover and private replay operator see the witness. They are
inside the private boundary.

In the interactive polynomial view, every distinct opening of a masked
column adds a row of a Vandermonde matrix times the nonzero scalar
x^N-1. The matrix has full row rank up to t openings. There are at most
2q points per fixed or wire column and 4q per Z column including the
rotations. Repeated points use the same values. Independent masks give
uniform values at those distinct points regardless of the entries on
H. This uses every available Z mask coefficient in the worst case.

There is a separate issue with what folding reveals. See
[A note on adding zero-knowledge to STARKs](https://eprint.iacr.org/2024/1037).
Here the mixture includes a fresh uniform polynomial over E with the
full mixed degree allowance. For fixed challenges it makes the entire
honest mixed polynomial uniform, independent of all the masked columns.
In an ideal honest-verifier simulation one can sample that polynomial,
fold it and obtain all intermediate tables and the last coefficients.
Sample the requested masked column values consistently at the distinct
points. Recover each opened pad value by subtracting the other mixed
terms from the sampled polynomial at that point. This produces the
joint distribution of the polynomial answers, including rotated Z and
both members of each pair. It would be unsafe to mask just the trace
and expose an unmasked low-degree combination.

For the actual proof, unopened base leaves have secret per-location
blinding. The tape and fixed index use a private 64-byte OS seed.
A separate fresh OS seed supplies the other masks. Seeds remain
private. Openings contain only the required per-leaf digests, masked
evaluations and authentication paths. Folded leaves are derived from
the already padded combination. The simulator argument above describes
the algebra before Merkle authentication and Fiat-Shamir. To lift it,
the hash model must hide unopened leaves and allow consistent simulated
paths and challenges, including the independently supplied index root.
The local key and all unopened data must remain secret.

For context, [Succinct Arguments in the Quantum Random Oracle
Model](https://eprint.iacr.org/2019/834), Theorem 8.6, gives a
round-by-round route to quantum security for the BCS compiler. Its
soundness bound has the form O(T^2 epsilon + T^3/2^lambda), with a
query allowance for verification. Here epsilon is an underlying
round error and lambda is a hash length. This motivates the large
field and 512-bit digests. It is not a measured or certified bound for
this implementation.

S8 assumes a domain-separated SHA-512 random oracle, collision-resistant
Merkle commitments against quantum adversaries, pseudorandom expansion
from secret seeds, authentic preprocessing and a working OS randomness
source. There is no lattice, pairing or discrete-log assumption. The
published theorem is about a specified transformation. Its exact
reduction to this byte transcript, chained counters, private preprocessed
root and seed expansion has not been formalized or independently
reviewed. In particular no concrete quantum bit level, unconditional
hiding or quantum simulation theorem is claimed for the C code.

Do not reuse a fixed index with new challenges. Multiple openings can
exhaust the mask budget. The local spent marker cannot prevent copying
a directory or deleting a marker. Public code and law hashes reveal
equality and allow dictionary checks. Prior information about the
planted example can predict a unique answer. Timing, process arguments,
private logs, compromised machines, malicious recorders and deliberate
leakage by a prover are outside the hiding claim. An external record
may be wrong even when every gate is satisfied.
