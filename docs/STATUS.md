# repair-lang status

S0 supplies the TinyCC Wasm kit, the [domain design](../design/DESIGN.md)
and the [language plan](PLAN.md). Only the arithmetic sample in
[domain](../domain/) runs today. Try the [sample commands](../README.md#try-the-sample).

## What works

- The front end in `src/front/` parses, checks and evaluates the kit
  examples. It lowers eligible entries to a first-order representation.
- `src/wasm.c` writes Wasm modules. The Node runner calls their exports.
  [Validation](VALIDATION.md) records the comparison with the evaluator.

## Limits and next steps

The kit accepts programs that can trap on overflow. The run-time safety
requirement is open. The compiler still needs the safety checks in the
plan. A callable module also leaves the Wasm executable entry and
resource limits open.

The repair domain, the source adapters, the search, the definition
store and the proof systems do not exist yet. The `bounded` repair of
the design has no checked answer. Which single edit repairs the
function, and what shows that the edited program meets `lawBounded`,
are both open. The probe in the design was manual. Its fixtures and
tools are not in this repository.

The cubical kernel, finite observational quotients, checked database,
proof replay and execution provers are future work. The Wasm module for
repairs and the Errand verification program are future work too. The
first checked repair is planned for S5.

S1 starts with the [questions in section 12](PLAN.md#12-questions-for-s1).
It fills [SPEC.md](../SPEC.md) and records [host probes](../probe/CAPABILITY.md).
Both files are templates at S0.
