# Data and observations

Run `build/langc check test/s3/quotient.lang`. The representatives
`pair 0 (pair 2 (some 3))` and `pair 1 (pair 2 (some 3))` have the
same class. Both read as `pair 2 (some 3)` at the precise type
`Prod (Fin 3) (Option (Fin 4))`. Changing `some 3` to `none` changes
the class. Likewise, the [false equality](../test/s3/refuse/partial-observer.lang)
at `Prod (Fin 3) (Option Flag)` comparing `some flagYes` with `none`
fails even though the first component still reads `1`.

## The marked cell

The [prelude](../domain/domain.lang) presents a generator for each
input and one unary operation `mark`. Its equation is
`mark (mark x) = x`. A reduced word has length zero or one. The
free cell on `A` is `Cell A`, represented by `Prod (Fin 2) A`.

- `cellReturn` uses the empty word. `cellMap` maps the payload.
- `cellBind` substitutes a cell for the generator. It adds the
  two words modulo two and keeps the resulting payload.
- The [laws](../test/s3/cell.lang) use the two unit equations and
  associativity of that table at arbitrary payloads and functions.
  They also check cancellation and a closed substitution.

The right adjoint `CoCell A` reads an `A` at either word. Currying
and uncurrying move the word between an input pair and a function
argument. `coExtract` reads at zero. `coDuplicate w` reads at the sum
of its two positions. The [dual laws](../test/s3/dual.lang) check
both round trips, both counits and coassociativity.

A context also gives a product comonad. On `Prod K A`, the counit
returns the value. Duplication sends `(k, a)` to `(k, (k, a))`.
`extract` and `duplicate` use `K = Fin 2`. For `Focus l p g t A`
the position is a `Location l p g t`. The [focus laws](../test/s3/focus.lang)
check the site, its scope, the value and both ways of refocusing.

## Quotients and elimination

The observer for `Cell A` is `extract A`. The agreement relation is
`Path A (extract A x) (extract A y)`. `Quot A` is its image. Its only
field is `reading : A`. `classOf A` forgets the mark. The unmarked
section gives every reading a representative.

`descend A B f r` applies `f` to that section. The witness `r` has
type `Respects A B f`. For every pair of representatives and every
agreement path it must give a path between the two results in `B`.
Applying `r` to the section and the original representative proves
the computation law. The [quotient laws](../test/s3/quotient.lang)
check this law, induction on a class, both directions of agreement
and a `PathP` along a varying family. Choosing the section never
exposes the old mark. The [leaking map](../test/s3/refuse/leak.lang)
and [incomplete witness](../test/s3/refuse/incomplete.lang) fail.

The observer set is finite. An observation can itself carry a list,
a dependent pair or a whole function. The [two-view example](../test/s3/views.lang)
reads both positions of a marked dual. Its equivalence checks a
single path in the product of the two exact readings. Re-marking
both positions preserves a pair of scoped locations.

## The data presentations

Start from the point operations in a row. A raw term has one of
these operations at its root, with the listed arguments, or a unary
mark on another term. Impose the mark equation at each node. The
observer reads the point label and all its arguments in order,
recursively reading children. A label with no arguments still
distinguishes its branch. Agreement is equality of that complete
reading at the same indices.

The kernel stores these classes directly. A constructor selects
the unmarked point, with children already in normal form. Every
class has this section. Reading it back gives the same observation.
Induction on the term removes marks without changing the reading.
Thus the label and argument record determines a class in both
directions. A fold or projection factors through this record.

| Carrier | Observed points and arities | How to use a reading |
|---|---|---|
| `Nat` | One nullary label per unsigned 64-bit word | Bounded fold or checked arithmetic |
| `Fin n` | Labels strictly below `n` | Finite cases, modular operations or `finValue n` |
| `NonZero Nat` | Nonzero word labels | `nonZeroValue`, division or remainder |
| `Unit`, `Flag` | `unit` or the two distinct flag labels, all nullary | The unique value or `flagIf` |
| `AddFits a b`, `MulFits a b` | One nullary `fits` in each inhabited fiber | Supply it to the matching checked operation |
| `Prod A B` | `pair` with two fields | `first`, `second` |
| `Sigma (x : A) (B x)` | `pack` with a witness and a field at that witness | `witness`, `payload` |
| `Sum A B` | `inl`, `inr` with one respective field | `either` |
| `Option A` | `none` with zero fields, `some` with one | `option` |
| `List A` | `nil` with zero fields, `cons` with head and tail | Structural `fold` |
| `Quot A` | `observedClass` with one reading | `reading`, `descend` or dependent `elim` |
| `Outcome A` | `succeeded` with its result, five distinct nullary failures | Handle [all six cases](../test/s2/outcomes.lang) |
| `Bytes` | `bytes` with `List (Fin 256)` | `octets` retains order and every byte |
| `Language`, `Syntax l` | `rust` and `lean` are nullary. `leaf` has bytes. `fork` has two ordered subtrees | Language cases and a [tree fold](../test/s3/adapters.lang) |

The [signature table](../src/front/quotient.inc) and [arities](../src/front/eval.c)
cover the built-ins. A closed prelude family contributes its checked
constructor telescope. This includes each parameter, index, tag and
field type in its preceding context. Recursive signatures must pass
the positivity checks. `Trunc1` keeps its local higher elimination
rule. It cannot be supplied to `realize` as ordinary data.

`CORE_QUOT` forms a carrier and `CORE_CELL` introduces a point.
Quotation restores those forms, including the binder of a dependent
pair. A raw operation cannot stand in for either form. `realize T`
makes the quotient map explicit at a known data type. After checking
the complete type `Prod (Fin 2) T`, the evaluator drops the mark.
It projects the second field of a neutral cell. This uses the stored
normal form for the point under the mark. It needs no separate
primitive guest type for the raw terms.

## Indexed repair data

| Carrier | Complete observation |
|---|---|
| `Revision l` | Source bytes and configuration bytes |
| `Program l` | Revision and syntax tree |
| `Context l p`, `Ty l` | Scope key at the exact program, or type key in that language |
| `Specification l` | Frozen claim bytes and assumption bytes |
| `Location l p g t`, `Expression l p g t` | Site key or expression tree at these four indices |
| `Edit l p` | Context, type, writable site and expression in that context at that type |
| `Step l p q` | Original edit at `p` and receipt for the transition to `q` |
| `Satisfies l q s` | Check receipt for exactly `q` and `s` |
| `CmpOp` | Six nullary tags in the order `cmpLt`, `cmpLe`, `cmpGt`, `cmpGe`, `cmpEq`, `cmpNe` |
| `ExtractErr` | Three nullary tags for missing data, invalid site and failed rebinding |
| `Digest32` | A dependent pair of bytes and a path from their list of unit markers to 32 markers |
| `Obligation l s` | Observation name and harness digest at this specification |
| `Pending l p e q s` | The `stillOwes` tag and an `Obligation l s` at this source, edit and destination |

The [indexed tests](../test/s3/fibers.lang) take checked inputs as
variables. A guest can describe source, construct a proposal from
checked inputs and inspect witnesses. The four input constructors
remain private, including partial applications. The checker admits
fully applied `writable` and `scoped` only inside the embedded
`m0Inputs`, plus `scoped` inside `compareBound`. The loader fixes
domain origin. Spelling a name in a guest or store row cannot grant
access. [M0](M0.md) supplies no step or satisfaction receipt.
A byte string carries no authority by itself.

The free sequence of checked steps has empty, single and composition
operations of arity zero, one and two. Its equations are the units
and associativity. The single observation of a sequence is its
complete action. For each `F : Program l -> Type 0` and interpretation
of each step as `F x -> F y`, it maps `F p` to `F q`. The quotient
uses that action as its value of type `Transformation l p q` in
`Type 1`. Agreement is a path at this function type. Application
computes the observation. No separate syntax for grouping steps
survives. The [history interpretation](../test/s3/history.lang)
recovers each checked edge in reverse order, including its original
proposal and receipt. The [sequence laws](../test/s3/transformation.lang)
use arbitrary transformations. This checks the pure operations.
Applying a proposal to real source still needs an adapter.

## Twisted finite monoids

`Twisted n` packages a unit, a binary operation and a unary twist on
`Fin n`. The proofs require both unit laws, associativity, involution
and `tw (mul x y) = mul (tw y) (tw x)`. In the [five-element example](../test/s3/twist.lang),
zero is the unit. Each other element is a pair of endpoints.
Multiplication keeps the outer endpoints. Transposition swaps them.
The products of 1 and 4 in the two orders give 2 and 3. Using the
identity as the twist [fails](../test/s3/refuse/bad-twist.lang).
The second example uses addition and negation on `Fin 3`.

Neither a twist nor directed reversal supplies a reverse edit.
Because `Transformation` preserves full step history, `Reversible` and
`Independent` are stated relative to an explicit observation
`act : Action l F`. `undo` consumes a reverse transformation and both
composite equations on `F` in `Reversible`. `commute` requires an
`Independent` proof of the whole square on `F` at the same endpoints.
The [transformation laws](../test/s3/transformation.lang) inhabit
`Reversible` on a non-identity `Fin 3` step and `Independent` on a
four-step diamond with distinct midpoints over `Prod (Fin 2) (Fin 3)`,
while a [non-commuting action](../test/s3/refuse/noncommute-action.lang)
fails with `FIN_CASE` (case 0 of `Fin 5` gives `PATH_END`).

## Representation limits

The guest uses `Nat` for finite sizes, word arithmetic and bounded
iteration. `finValue` exposes a word for tests on a finite table.
`Flag` drives conditionals. Bytes use `Fin 256`. Source and checker
records preserve their typed wrappers even where only exact bytes
are available. The host packs labels in unsigned words, uses bounded
array indices and meters evaluation and recursive transport. The
[scalar ABI](KERNEL.md#the-wasm-boundary) exports only word and flag
entries. Proofs and structured values can compute away. Unsupported
residuals are refused. The byte scanner checks the resulting module.
Errand owns outside effects.
