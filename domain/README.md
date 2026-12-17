# Checked prelude

TinyCC runs `gen/embed.c` to embed [domain.lang](domain.lang) in the
compiler. Every invocation parses and checks these declarations before
the guest file. A guest can use the prelude and add definitions and
laws. It cannot replace the prelude, add a family or postulate an axiom.

- `Trunc1 A` has points `trunc1 A x` and a path
  `fun i => squash1 A u v i` between any two points of this type.
  Eliminating it checks the point and path cases. No other type
  acquires this path rule.
- `Outcome A` separates a result of type `A` from stale input, a tool
  refusal, extraction failure, unsupported semantics or budget
  exhaustion. Constructing one performs no external action.
- The definitions construct transport, substitution, path induction,
  equivalences and univalence. The evaluator uses checked prelude
  operations when filling types and transporting through Glue.

- `Cell` has one unary mark. `CoCell` observes at either word.
  `Quot` stores a complete reading. `descend` checks that choosing a
  representative gives the same answer for every equivalent input.
- `Twisted n` contains the operations on `Fin n` and their laws.
  `Focus` keeps a site in its scope. `Transformation` composes actions
  of checked steps, and `Reversible` and `Independent` witness inverse
  and commuting-square equations on an explicit `Action l F`. The
  prelude contains no external validator.
- [M0](../docs/M0.md) supplies one comparison site and two ordered
  variables. `compareBound` takes a path for those bindings and a
  `CmpOp`. `Pending` retains the exact edit, destination and claim.
  Neither a rule nor a digest issues a receipt.

See the [kernel guide](../docs/KERNEL.md), [data rules](../docs/FORMERS.md),
[cubical laws](../test/s2/) and [observation laws](../test/s3/).
The old kit examples remain as historical inputs.
