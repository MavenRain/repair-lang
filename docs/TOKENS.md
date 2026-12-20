# Source token comparison

These three functions take unsigned 64-bit inputs. The table counts
each named function, signature and final newline. The last column
counts the entire repair-lang file again, including the proof.
Each cell gives **tokens (bytes)**. Totals sum separate inputs.

| Function | repair-lang | Python | Rust | repair-lang with law |
|---|---:|---:|---:|---:|
| Saturating subtraction | 18 (69) | 23 (73) | 29 (74) | 60 (167) |
| Increment or absent on overflow | 44 (121) | 31 (79) | 23 (59) | 106 (262) |
| Divide or use a fallback at zero | 40 (133) | 28 (90) | 38 (96) | 91 (292) |
| Total | 102 (323) | 82 (242) | 90 (229) | 257 (721) |

With this tokenizer, repair-lang uses the fewest tokens for
subtraction and the most for the other two operations. Its checked
increment carries evidence for addition. Division uses a nonzero
divisor. The Python samples assume the input range and use integer
arithmetic with an explicit bound on the increment. Rust uses
`u64` and its library operations. The Python and Rust inputs are
function text only. No language includes a test harness, imports,
a surrounding module, a prompt or a chat template.

## Exact inputs

For the first column take the first block of each linked repair-lang
file through the LF before the first blank line. For the final column
take the whole file. Use every byte of each linked text sample.
All inputs are ASCII with LF endings and one final LF.

| Operation | repair-lang | Python | Rust |
|---|---|---|---|
| Subtraction | [spare](../examples/skill/spare.lang) | [spare](tokens/spare.py.txt) | [spare](tokens/spare.rs.txt) |
| Increment | [advance](../examples/skill/advance.lang) | [advance](tokens/advance.py.txt) | [advance](tokens/advance.rs.txt) |
| Division | [divideOr](../examples/skill/divide.lang) | [divide_or](tokens/divide.py.txt) | [divide_or](tokens/divide.rs.txt) |

## Reproduce

Use the Qwen3 0.6B GGUF vocabulary, SHA-256 of the model file
`7f4030143c1c477224c5434f8272c662a8b042079a0a584f0a27a1684fe2e1fa`.
The local `llama-tokenize` was version 1.1.0, build 12774, commit
`171527522`, Darwin arm64. Its executable SHA-256 was
`887523e42cb4e6510f9aa500d1d021eba63f8f7381fe9bcf8994d615abd88a4d`.

Run this once per input, substituting the two paths.

```text
llama-tokenize -m VOCAB.gguf --no-bos --no-escape --no-parse-special --ids --show-count --binary-file INPUT
```

The binary reader retained the final LF. The reported byte counts
matched the file lengths. A separate Errand reader counted the
nonnegative integer IDs in every JSON array and matched all twelve
reported totals. The tool warned about a control token and the
context size. The samples contain no special tokens, special-token
parsing was off and there was no generation.

These are three small, hand-written examples. Spacing, names,
formatting and vocabulary affect the totals. The proofs cover two
subtractions, two increments and two divisions for every fallback.
There is no corresponding Python or Rust proof in this measurement.
The counts measure source length only. They say nothing about search
success, proof strength, runtime or usage.
