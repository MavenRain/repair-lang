---
name: repair-lang
description: Check a repair-lang guest, prove a precise Path or PathP, format checked source, or prepare a scoped edit for a pinned repair fixture. Use for bounded computations and repairs with explicit obligations.
---

# Check a repair

Use this skill when a caller can state the required behavior, the
allowed edits and the evidence needed to accept one. For process or
file automation use Errand. For a source change with no claim to
check, use an editor. See the [task table](README.md#when-to-use-repair-lang).

Run `make build` at the repository root with [the pinned tools](PIN).
Use this checkout's `build/langc`. A different language may install
a command with the same name. For inline source use the three local
[stdio tools](docs/MCP.md).

1. Write the precise type and a placeholder body. State the claim
   before implementing the behavior. Put it below every definition
   it uses. Bundle related observations under one outer `Path`.
   Use `PathP` for a varying family.
2. Check the intended refusal. For example,
   `build/langc check --json test/s15/partial.lang` exits 1 at
   `refused` with `PATH_END`. Four declarations parsed. Two checked.
   One earlier path passed. Fix the implementation and preserve the claim.
3. Read the exit status and the [diagnostic](SPEC.md#compiler-interface-and-adoption-r9).
   A passed path establishes its stated endpoints under its parameters.
   Consult [store obligations](docs/STORE.md) for open requirements.
4. Run `build/langc fmt FILE` and review stdout before saving it.
   Formatting drops comments and regenerates local names. Keep the
   input separate from the output. Use `fmt --check` on the saved result.

## 1. Saturating subtraction

[spare.lang](examples/skill/spare.lang) uses `natSub`. The path checks
both orders of the same two numbers in a product. Try the first one.

```text
build/langc check --json examples/skill/spare.lang
build/langc eval examples/skill/spare.lang spare 10 4
```

Expect two typed definitions, one proof and the word `6`. The reverse
order gives `0`. These endpoints cover two inputs.

## 2. A checked increment

[advance.lang](examples/skill/advance.lang) obtains `AddFits n 1`
before adding. The result type `Option Nat` keeps overflow distinct
from any word.

```text
build/langc check --json examples/skill/advance.lang
```

Expect two typed definitions and one proof. The two observations are
`some 42` and `none` at the largest word. Keep the option inside the
guest. The scalar evaluator accepts word arguments and results.

## 3. Discharge a condition for any fallback

[divide.lang](examples/skill/divide.lang) introduces a `NonZero Nat`
only in the branch where division is defined. Its ordinary definition
`division` concludes in a path for every fallback. The two numerator
and divisor pairs remain fixed.

```text
build/langc check --json examples/skill/divide.lang
build/langc eval examples/skill/divide.lang divideOr 17 0 9
```

Expect two typed definitions, one proof and the fallback `9`.

## 4. Preserve a repair site

[proposal.lang](examples/skill/proposal.lang) takes any `CmpOp` to
an `Edit rust m0Source`. Its `Binding` groups the context, type,
site key and replacement syntax. The path checks them together for
every operator. Look for four typed definitions and one proof.

```text
build/langc check --json examples/skill/proposal.lang
build/langc fmt examples/skill/proposal.lang
```

The type fixes the revision. The site key uses the domain's `Bytes`.
No operator has been selected or applied. To assess a patch, follow
[the M0 checks](docs/M0.md) or the [compiled search](docs/TARGETS.md).
Keep independent tests and prior answers out of synthesis. Review
requirements before search. Use fresh outputs, replay and report the
scope of each proof, finite check and unresolved obligation separately.
