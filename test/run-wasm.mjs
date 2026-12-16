// Runs entries of a langc Wasm module and prints each unsigned 64-bit scalar
// result. Exits non-zero on a trap (status 1) or invalid arguments (status 2).
// Usage: node test/run-wasm.mjs FILE NAME [ARGS...]
//        node test/run-wasm.mjs FILE -   (one `NAME [ARGS...]` line on stdin per call)
import { readFileSync } from "node:fs";

const MAX_U64 = 0xffffffffffffffffn;
const U64_RE = /^[0-9]+$/;

const fail = (status, msg) => {
  process.stderr.write(`run-wasm: ${msg}\n`);
  process.exit(status);
};

const [file, name, ...args] = process.argv.slice(2);
if (file === undefined || name === undefined) {
  process.stderr.write("usage: node test/run-wasm.mjs FILE NAME [ARGS...] | FILE -\n");
  process.exit(2);
}
if (name === "-" && args.length > 0) {
  fail(2, "stdin mode '-' takes no extra arguments");
}
const instance = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(file)), {});

const parseWord = (entry, raw) => {
  if (!U64_RE.test(raw)) fail(2, `${entry}: invalid word '${raw}'`);
  const value = BigInt(raw);
  if (value > MAX_U64) fail(2, `${entry}: word out of range '${raw}'`);
  return value;
};

const call = ([entry, ...words]) => {
  if (!Object.hasOwn(instance.exports, entry) || typeof instance.exports[entry] !== "function") {
    fail(2, `no exported entry '${entry}'`);
  }
  const fn = instance.exports[entry];
  if (words.length !== fn.length) {
    fail(2, `${entry}: expected ${fn.length} argument(s), got ${words.length}`);
  }
  const parsed = words.map((w) => parseWord(entry, w));
  try {
    return BigInt.asUintN(64, fn(...parsed)).toString();
  } catch (e) {
    if (e instanceof WebAssembly.RuntimeError) fail(1, `${entry}: trap (${e.message})`);
    throw e;
  }
};

const calls = name === "-"
  ? readFileSync(0, "utf8")
      .split("\n")
      .map((line) => (line.endsWith("\r") ? line.slice(0, -1) : line))
      .filter((line) => line !== "")
      .map((line) => line.split(" "))
  : [[name, ...args]];
process.stdout.write(calls.map((c) => call(c) + "\n").join(""));
