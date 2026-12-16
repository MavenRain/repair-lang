// Regression tests for test/run-wasm.mjs (argument validation, CRLF, traps,
// compiled langc CLI stdout, and checked/limits Wasm exports).
import { readFileSync, writeFileSync } from "node:fs";
import { spawnSync } from "node:child_process";

const run = (args, input = undefined) =>
  spawnSync(process.execPath, ["test/run-wasm.mjs", ...args], {
    input,
    encoding: "utf8",
  });

const assert = (cond, msg) => {
  if (!cond) {
    process.stderr.write(`FAIL runner-test: ${msg}\n`);
    process.exit(1);
  }
};

// F-03: verify compiled build/langc CLI stdout captured by Makefile check-wasm.
const cliCheck = readFileSync("build/cli-check.got", "utf8");
assert(cliCheck === "ok\n", `cli-check.got: want "ok\\n", got ${JSON.stringify(cliCheck)}`);
const cliEval = readFileSync("build/cli-eval.got", "utf8");
assert(cliEval === "42\n", `cli-eval.got: want "42\\n", got ${JSON.stringify(cliEval)}`);

// S1-3: examples/checked.lang and test/s2/limits.lang Wasm execution.
let r = run(["build/checked.wasm", "priceOr", "19", "23", "0"]);
assert(r.status === 0 && r.stdout === "42\n", `checked.wasm priceOr 19 23 0 -> ${r.status} ${r.stdout}`);
r = run(["build/checked.wasm", "priceOr", "18446744073709551615", "1", "7"]);
assert(r.status === 0 && r.stdout === "7\n", `checked.wasm overflow fallback -> ${r.status} ${r.stdout}`);
r = run(["build/checked-rt.wasm", "priceOr", "19", "23", "0"]);
assert(r.status === 0 && r.stdout === "42\n", `checked-rt.wasm priceOr -> ${r.status} ${r.stdout}`);
r = run(["build/s2-limits.wasm", "sixteen", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"]);
assert(r.status === 0 && r.stdout === "15\n", `s2-limits.wasm sixteen -> ${r.status} ${r.stdout}`);
r = run(["build/s2-limits.wasm", "lastFold"]);
assert(r.status === 0 && r.stdout === "0\n", `s2-limits.wasm lastFold -> ${r.status} ${r.stdout}`);

// S7-1: strict argument validation and CRLF handling.
r = run(["build/word.wasm", "-"], "largest\r\n");
assert(r.status === 0 && r.stdout === "18446744073709551615\n", `CRLF largest -> ${r.status} ${r.stdout} ${r.stderr}`);
for (const [label, args, stdin] of [
  ["double space", ["build/word.wasm", "-"], "keep  5\n"],
  ["trailing space", ["build/word.wasm", "-"], "keep \n"],
  ["extra arg", ["build/word.wasm", "largest", "999"], undefined],
  ["missing arg", ["build/word.wasm", "keep"], undefined],
  ["negative arg", ["build/word.wasm", "keep", "-1"], undefined],
  ["u64 overflow", ["build/word.wasm", "keep", "18446744073709551616"], undefined],
  ["prototype export", ["build/word.wasm", "toString"], undefined],
  ["stdin extra arg", ["build/word.wasm", "-", "extra"], ""],
]) {
  r = run(args, stdin);
  assert(r.status === 2 && r.stdout === "" && r.stderr.length > 0, `${label}: want exit 2, got ${r.status}`);
}

// S7-3: trapping Wasm modules must exit non-zero and report to stderr.
const trapUnreachable = new Uint8Array([
  0, 97, 115, 109, 1, 0, 0, 0,
  1, 6, 1, 96, 1, 126, 1, 126,
  3, 2, 1, 0,
  7, 5, 1, 1, 102, 0, 0,
  10, 5, 1, 3, 0, 0x00, 11,
]);
const trapDivZero = new Uint8Array([
  0, 97, 115, 109, 1, 0, 0, 0,
  1, 6, 1, 96, 1, 126, 1, 126,
  3, 2, 1, 0,
  7, 5, 1, 1, 102, 0, 0,
  10, 9, 1, 7, 0, 0x42, 1, 0x42, 0, 0x80, 11,
]);
writeFileSync("build/trap-unreachable.wasm", trapUnreachable);
writeFileSync("build/trap-div0.wasm", trapDivZero);
for (const path of ["build/trap-unreachable.wasm", "build/trap-div0.wasm"]) {
  r = run([path, "f", "0"]);
  assert(r.status === 1 && r.stdout === "" && r.stderr.includes("trap"), `${path}: want exit 1 trap, got ${r.status} ${r.stdout} ${r.stderr}`);
}
process.stdout.write("Wasm runner checks passed\n");
