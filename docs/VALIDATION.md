# S0 validation

On 2026-12-15, `make check` exited with status 0 on AArch64 Darwin
using the [versions in PIN](../PIN). TinyCC built
`build/langc` and `build/fronttool`. Clang checked both with warnings
treated as errors. A first run reported one failure: an en dash in
[the adoption brief](../design/ADOPTION.md), at line 24. S0 replaced
that one character with an ASCII hyphen. The header of the file says
so. The second run reported no failure.

| Check | Result |
|---|---|
| Sample programs | 10 checked, 0 failures |
| Expected parser refusals | 9 checked |
| Expected checker refusals | 19 checked |
| Evaluations | 32 checked |
| Lowering | 10 cases |
| Wasm modules | 13 validated and inspected |
| Evaluator compared with Wasm | 813 cases, 0 mismatches |
| Dash check | 0 failures |

The first five [README commands](../README.md#try-the-sample) exited
with status 0 in this checkout. The checker printed `ok` and the
compiler wrote `build/entries.wasm`. The evaluator and the Wasm export
both printed `42` for `addPrice 19 23`.

The sample can trap on overflow, so the run-time safety requirement is
open. Matching traps count as agreement in this gate. These tests cover
the kit alone. They check no repair domain, no source adapter, no
search, no definition store, no proof and no repair of `bounded`.

The verbatim part of each design file has this SHA-256 and line count:

| File | First verbatim line | Lines | SHA-256 |
|---|---|---|---|
| [DESIGN.md](../design/DESIGN.md) | 14 | 132 | `4df7b3e779e78b5c46bc03c25c06e7fd91c04c33ff9be0c9d7d870ea589feae0` |
| [ADOPTION.md](../design/ADOPTION.md) | 10 | 32 | `1cf3a17a0d731a44cedd4a8b39b3a0156811153c9d5480b84ed07d902a37677a` |

The verbatim part of ADOPTION.md differs from the saved request in one
character: U+2013 at line 24 is now U+002D.

S0 records the hashes so that a later edit shows. S0 does not compare
them with any other copy of the design.
