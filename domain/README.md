# Checked prelude

TinyCC runs `gen/embed.c` to embed [domain.lang](domain.lang) in the
compiler. Every invocation parses and checks these declarations before
the guest file. A guest can use the prelude and add definitions and
laws. It cannot replace the prelude, add a family or postulate an axiom.

- `Trunc1 A` has points `trunc1 A x` and a path `squash1 A u v`
  between any two points of this type. Eliminating it checks the
  point and path cases. No other type acquires this path rule.
- `Outcome A` separates a result of type `A` from stale input, a tool
  refusal, extraction failure, unsupported semantics or budget
  exhaustion. Constructing one performs no external action.
- The definitions construct transport, substitution, path induction,
  equivalences and univalence. The evaluator uses checked prelude
  operations when filling types and transporting through Glue.

See the [kernel guide](../docs/KERNEL.md) and [guest laws](../test/s2/).
S3 must account for all data, including naturals and collections,
through the specified finite observational quotients. The old kit
examples remain as historical inputs. Its sample families are gone.
