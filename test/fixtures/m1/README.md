# Planted comparison fixture

This is a deliberately broken Rust input for [M1](../../../design/DESIGN.md#m1-close-the-proof-loop-on-rust).
Use it only in a disposable workspace. Keep it out of benchmark scores.

## Provenance

The files come from `rust-llbc-graph` at commit
`d060dd39b6a63d1069eb986d1e1945f192097b35`. Both projects carry the
same [MIT](../../../LICENSE-MIT) and [Apache-2.0](../../../LICENSE-APACHE)
license files. The hashes below are SHA-256.

| File | Content | Hash |
|---|---|---|
| Upstream `theory/examples/counter.rs` | Original input | `da0ce9babf89bf44e5b3d2daac74da0b5ac5bcd0395bb0d673ee5a9e58c31590` |
| [counter.rs](counter.rs) | Changed only the strict comparison in `bounded` to `<=` | `3cc0f2dbbbdda2eaad25e7a2278fc0925aeb92776cab9fd8d24ea5b92a36bd2d` |
| [counter.lang](counter.lang) | Unchanged `theory/examples/counter.lang`, including `lawBounded` | `469d3c06c12103b99e4aa89216cc594a6696d1c4199f55765243afeb591db399` |
| Upstream `theory/prove.lang` | External proof driver | `14cec639b62630c62dcddc86cc1210315149a375702d5db8ecfe63c01a2a5d31` |

## Use

Give search the broken source, the function name, the fixed laws and
the seed grammar. Keep this provenance, the original source, the edit
location and any solution diff outside its inputs. Freeze the laws and
harness before search. The only writable input is a disposable copy of
the source.

The claims file depends on a graph and LLBC from the candidate under
test. Use the external driver's `rust` entry with crate name `counter`
and overflow checks enabled. See the [validation record](../../../docs/VALIDATION.md)
for the toolchain and the scope of the three observations.
