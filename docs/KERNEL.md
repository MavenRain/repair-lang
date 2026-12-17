# The repair kernel

Use this checkout's `build/langc`. Each command checks the embedded
[prelude](../domain/domain.lang), then one guest file, its scalar
entries and the generated module. Definitions can use earlier
definitions. `law def` requires a path after all function binders.
A plain `def` with a path type checks the same proof. The universes
are `Type 0` and `Type 1`, without implicit lifting between them.

## Two dimension sorts

| Binder | Terms | Endpoint tests |
|---|---|---|
| `(i : I)` | `i0`, `i1`, `meet i j`, `join i j` | `is0 i`, `is1 i` |
| `(d : D)` | `d0`, `d1`, `neither`, `both`, `dMeet d e`, `dJoin d e`, `reverse d` | `dir0 d`, `dir1 d` |

Equality positions form a bounded distributive lattice. The kernel
normalizes joins of meets by sorting, removing duplicates and using
absorption. A face is a condition on positions. Testing a meet at
zero takes the union of the zero faces. Testing it at one takes
their intersection. Inconsistent tests disappear. Testing at zero
never constructs a reversed position. Infix `/\` and `\/` combine
positions or combine faces. They cannot mix the two.

The directed constants in the table have coordinates `(0,1)`,
`(1,0)`, `(0,0)` and `(1,1)`, respectively. Directed meet takes
meet on the first coordinate and join on the second. Directed join
does the dual. Reversal swaps the observations. Each endpoint test
requires both coordinates. See [mixed substitution](../test/s2/open.lang)
and the [refused inverse edit](../test/s2/refuse/no-inverse.lang).
Neither dimension sort is a data type. Bind a dimension to observe
it in a type, a path or a term. Its name cannot leave that scope.

## Paths and filling

`Path A x y` has a fixed type. In
`PathP (fun i => F i) x y` the endpoints have types `F i0` and
`F i1`. For a path `p`, `p @ i` lives in the indicated fiber.
The checker evaluates a path abstraction at both ends. A neutral path
uses its checked ends. `refl` needs judgmental equality.

This is the [inverse](../test/s2/fill.lang) computed by `sym p`.

```text
def inverse : (A : Type 0) -> (x y : A) -> Path A x y -> Path A y x :=
  fun A x y p i =>
    hcomp A (is0 i \/ is1 i)
      (fun j => [ is0 i -> p @ j, is1 i -> x ]) x
```

At `i0` the first wall takes the path to `y`. At `i1` the
second stays at `x`. The checker verifies the cover, the wall types,
agreement on intersections and the cap. A wall only has to agree
where its key holds. The closed face flags `i0` and `i1` denote an
empty and a total system.

| Operation | Meaning |
|---|---|
| `hcomp A phi walls x` | Fill from zero to one in a fixed type. |
| `hfill A r s phi walls x` | Fill from position `r` to position `s`. |
| `comp (fun i => F i) phi walls x` | Compose in a moving family. |
| `coe (fun i => F i) r s x` | Transport from `F r` to `F s`. |
| `transp (fun i => F i) phi x` | Transport from zero to one. Check constancy on `phi`. |

The [Kan rules](../src/front/kan.inc) use the actual orientation.
For a function, the argument moves back and the result moves forward.
For a dependent pair, the second component follows the first.
[Equal endpoint types](../test/s2/loop.lang) can still transport a
pair to its swap. A stuck family stays neutral.

## Glue, univalence and truncation

`Glue B phi (fun (_ : I) => [ key -> pack A e ])` uses a checked
equivalence `e : Equiv A B` on the key. The branches of `glue`
must map to its base on their faces. `unglue` computes that map.
A total face gives the branch type and an empty face gives the base.
In transport, a face valid throughout the line supplies a wall.
At the target, a contraction supplies the missing lift. Its fiber
path is filled from one to zero to correct the base.

The prelude builds `ua` with the face `is0 i`. Forward transport
applies the given equivalence. The proof of `univalence` gives the
map `pathToEquiv` and a center and contraction for every fiber of
that map. The fibers live in the larger universe. See the
[inverse laws](../test/s2/univalence.lang) and the
[full certificate](../test/s2/univalence-fiber.lang).

`Trunc1 A` has points and a path between each pair of its elements.
A [dependent eliminator](../test/s2/elimination.lang) must supply a
path in the exact family over `squash1`. Its computation rule does
not identify arbitrary elements of `A`.

## Total programs

The guest has no axioms, general recursion, guest family declarations,
target fragments or external effects. A fold over data uses structural
recursion. Iteration over a word needs a closed count at most 4096.
An open iteration that lacks a bound is refused. A pure `Outcome A`
distinguishes a successful result from five outside failures.
See [handling the cases](../test/s2/outcomes.lang). Errand performs
any actual I/O.

`Nat` uses unsigned 64-bit labels. `natSub` stops at
zero. For `natAdd a b w` the last argument must have type
`AddFits a b`. The analogous product takes `MulFits a b`.
The literal proof `fits` checks both normalized operands. For open
operands, use `addFits` or `mulFits` and eliminate the option.
See [the price example](../examples/checked.lang). `natDiv` and
`natMod` take a `NonZero Nat` divisor, available from a checked
literal or the success arm of `nonZero`. A `Fin n` index is below
`n`. Only an explicit conversion `finValue n k` exposes its word.

## Data and observations

The [S3 guide](FORMERS.md) lists the observations and arities for
each closed data signature. The kernel checks a presentation before
allowing `realize T (pair k x)` to compute to `x`. The mark `k` has
type `Fin 2`. At a neutral cell the result is its second projection.
An eliminator on `Quot A` can recover only the typed reading.

Transport of a record follows its constructor telescope. At every
position the kernel instantiates the parameters and transports
earlier fields needed by the next field. A recursive child travels
on the original line. The [indexed examples](../test/s3/indexed-coe.lang)
cover a new scope, a language change, transport in the other direction
and a replacement whose final fields depend on the earlier ones.
These steps consume evaluator fuel and stack depth. A non-constructor
value (such as a neutral term or formal `hcomp`), a target fiber that
does not reduce to the matching family at its parameter arity, or a
constructor with a function or path field leaves transport stuck.

Word widths, `Flag` conditions, finite bounds, iteration counts
and the scalar ABI require primitive representations. The data
types using them follow the same quotient rule as lists and trees.

## The Wasm boundary

A definition whose arguments and result are all `Nat` or `Flag` is
an entry, including a scalar constant. Other definitions remain
available in the checker. `abi` lists entry names. `ir` shows the
local assignments, branches and return. Specialization must eliminate
recursion and all structured data from an entry. Every dynamic fit
operation must use the same operands as its dominating test. A
division must have a checked nonzero literal or a matching guard.

The scalar writer emits no memory, imports, calls, loops, indirect jumps or
trap instructions. [The scanner](../src/notrap.c) independently
decodes the whole module, including both arms of each branch. It
checks the section layout, signatures, export names, local indices,
stack types and resource bounds. It only admits unsigned division
and remainder on a nonzero constant or a recognized nonzero word.
For a guarded divisor `d`, the emitted word is `d | (d == 0)` with
the test extended to 64 bits. It equals `d` in the successful arm.
The scanner checks that both reads refer to the same unchanged local.

| Limit | Maximum |
|---|---:|
| Guest source | 1 MiB |
| Compiler arena payload | 1 GiB |
| Parser and checker nesting | 192 each |
| Evaluation depth and fuel | 320 and 20,000,000 |
| Atoms per conjunction and clauses per face | 96 and 256 |
| Residual term depth and IR nodes per entry | 128 and 32,768 |
| Parameters and total locals per entry | 16 and 4,096 |
| Operand stack and nested controls | 16 and 64 |
| Decoded instructions per entry | 262,144 |
| Entries and export name bytes | 512 and 255 |
| Module | 8 MiB |

`eval` takes decimal words and accepts only 0 and 1 for a flag.
The raw Wasm entry must be total on every 64-bit input. It treats
exactly 1 as true and all other words as false. No high bits are
discarded. `check`, `eval`, `ir`, `abi` and `build` all run the
same safety checks. Exit 1 denotes a refusal, exit 2 a usage, input
or I/O error. `build` opens the output only after certification.

These limits describe the standalone target. The [S7 modules](TARGETS.md)
have a separate reader and a single total host lookup each. The scalar
reader still refuses imports. See [validation](VALIDATION.md) for the
exercised cases.
