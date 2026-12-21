# Validation

## S16 discovery and usage

Use the [pinned tools](../PIN) in a fresh private checkout. Run
`make check-s16` with TinyCC, then `make check-s16-sanitize` with
Clang and UBSan. Both tests use loopback. No account, purchase,
model call or network service is needed.

### Discovery checks

The [discovery test](../test/s16/discovery.c) reads the JSON records
with SQLite, rejects duplicate keys and compares the [MCP record](../server.json)
to `initialize` and `tools/list`. It checks the HTTP operation and
prices, sponsor destination, missing release and payment values,
and [llms.txt](../llms.txt) sections and links. The owner repository
and [sponsor link](../AGENTS.md) identify the same account. Both the
manual setup page and sponsor URL returned HTTP 200 during review.
The [funding file](../.github/FUNDING.yml) follows
[GitHub's sponsor button format](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/displaying-a-sponsor-button-in-your-repository).
There is no separate content site or donation address in this checkout.

For the independent schema check, save the three linked documents.
Use `check-jsonschema --no-cache --schemafile SCHEMA FILE` once
per row. Version 0.37.4 passed each check. Resolving the published
schema references can require network access.

| File | Schema |
|---|---|
| `server.json` | [MCP registry 2025-12-11](https://static.modelcontextprotocol.io/schemas/2025-12-11/server.schema.json) |
| `openapi.json` | [OpenAPI 3.2 structure](https://spec.openapis.org/oas/3.2/schema/2026-11-12) |
| `openapi.json` | [OpenAPI 3.2 with the base dialect](https://spec.openapis.org/oas/3.2/schema-base/2026-11-12) |

The description targets [OpenAPI 3.2.1](https://spec.openapis.org/oas/v3.2.1.html).
The [llms.txt proposal](https://llmstxt.org/) allows relative links.
These checks say nothing about registry acceptance or deployment.

### Price measurement

Ruling 14 left USD 0.01 to 0.20 open. The service quotes USD 0.01
for one complete report. A refusal supplies the checked prefix and
the first diagnostic, so it has the same price as acceptance.
Checking one bounded input needs no candidate search or execution
proof. The local observations below support starting at the low end.

Run `/usr/bin/time -l build/langc check --json FILE` for each row.
These are single local runs including process startup. The first
four exited 0. The last exited 1 with `PATH_END`.

| File | Elapsed seconds | User seconds | System seconds | Peak RSS in bytes |
|---|---:|---:|---:|---:|
| `examples/checked.lang` | 0.07 | 0.03 | 0.02 | 88670208 |
| `test/s15/forms.lang` | 0.08 | 0.03 | 0.02 | 87851008 |
| `examples/skill/proposal.lang` | 0.06 | 0.04 | 0.01 | 89047040 |
| `examples/bounded.lang` | 0.38 | 0.16 | 0.13 | 386072576 |
| `test/s15/partial.lang` | 0.05 | 0.03 | 0.01 | 87638016 |

These samples exclude delivery, payment processing and hosting.
They establish neither a cost floor nor a latency bound.
[Source lengths](TOKENS.md) measure a separate property.

### Receipt and usage checks

The [guest](../test/s16/use.lang) discharges three paths over
admission, report completion and ledger commit outcomes, with
positive USD cents refined at the type level. The
[C test](../test/s16/http.c) starts the actual service and compares
complete HTTP reports with the file driver, including a refused guest
with a checked prefix. For each build it checks startup refusals
(occupied port and incomplete ledger), schema digest checks and 47
requests with the exact usage records.

| Mode | Requests | Bad | Unpaid | Invalid receipt | Conflict | Accepted | Refused | Unavailable | Uses |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Preview | 27 | 24 | 2 | 1 | 0 | 0 | 0 | 0 | 0 |
| Fixture | 18 | 1 | 1 | 6 | 4 | 3 | 1 | 2 | 4 |
| Fixture restart | 2 | 0 | 0 | 0 | 2 | 0 | 0 | 0 | 0 |

The fixture saw four new keys and thirteen repeated keys before
restart on the same port. Its four uses agree with four distinct
committed rows. The test checks expiry, price, currency, operation,
a busy writer, a reader blocking commit, rollback, retry and conflict
after restart. Read the [delivery and trust limits](HTTP.md) before
interpreting a use. All credentials were synthetic. Live traffic,
payments, unique agents and revenue remain unknown.

## S15 compiler tools

Use the [pinned tools](../PIN) in a fresh private checkout. Run
`make check-s15`, `make check-s15-sanitize` and `make check-roundtrip`.
Use the compiler at `build/langc`. Follow the [four examples](../SKILL.md)
and the [stdio exchange](MCP.md#connect) to try the commands directly.

### Source and progress

The [store test](../test/storecases.c) processed 71 guests. For each
one, `fmt` matched the format 1 view byte for byte and `fmt --check`
accepted that output. Importing it into a second database reproduced
the checked objects, names and dependency edges. The JSON counts
matched the number of names and the sum of the checked proof flags.
The [formatter](../src/format.c) also checks the resolved terms,
typed cores, signatures and identities before writing output.

The [command test](../test/s15/commands.c) reads JSON with SQLite,
compares the plain check and exercises both formatting modes. Run
`build/langc check --json FILE` with these files under `test/s15/`.

| File | Parsed | Typed | Laws discharged | Result |
|---|---:|---:|---:|---|
| `forms.lang` | 10 | 10 | 2 | A path behind an alias and a dependent path |
| `mixed.lang` | 3 | 3 | 0 | Accepted, original spelling needs formatting |
| `lex.lang` | 0 | 0 | 0 | `LEX_CHAR` before parsing |
| `parse.lang` | 1 | 0 | 0 | `PARSE_EXPECT` after one declaration |
| `partial.lang` | 4 | 2 | 1 | `PATH_END` at the third declaration |

The [residual option](../test/s2/refuse/residual-option.lang) gave
3 parsed, 3 typed and 1 proof before `REFUSE_TARGET`. Path reversal
reported `DIM_KIND` at line 2, byte column 24. For 185 refusals from
S2, S3 and S6, we read the compiler's complete declarations and
accepted definitions directly and counted paths with the store's
classifier. The reports matched. Both formatting modes gave the
plain diagnostic and printed no source. Other controls cover empty input,
comments, alias choice, a colliding binder prefix, file and name
limits, grouping, long alias chains, malformed arguments and an
exhausted reporting budget. See the [counting rules](../SPEC.md#compiler-interface-and-adoption-r9)
for incomplete reports and open obligations.

All four examples passed with one proof each. The first three have
two declarations apiece. The last has four. Its path preserves the
binding of a proposed edit for every comparison operator. It makes
no choice and establishes no repaired behavior. The [token counts](TOKENS.md)
measure function text separately from laws.

### Stdio and regression checks

The [protocol test](../test/s15/protocol.c) checked negotiation,
notifications, the three schemas, ping, method and argument errors,
Unicode, invalid frames, input limits, recovery and EOF. SQLite
decoded the replies. For each tool the returned text and error flag
matched the compiler on both `forms.lang` and `partial.lang`.
The documented exchange also ran against the TinyCC executable.

Serial `make check` and `make check-sanitize` passed with and without
the vendor parser. Only the vendor run includes the parser adapter
checks. Both builds passed all 34 recorded controls including the
expected type and role argument refusals. The 154 retained M4 and
M5 guest results matched when checked outside search. This adds no
new Telcoin measurement.

Both [M2](M2.md) runs replayed on the planted case and ten held-out
cases. Across 31 units the sources and graphs were byte-identical.
Charon recorded the output path and varied the order of `short_names`.
Every name entry matched by key. Recomputing the affected hashes and
adding the recorded vectors reproduced each rank request exactly.
The held-out cases had two rank refusals and seven repair refusals
in each run. No model ran during synthesis or validation.

With all six [reviewed M4 duties](M4.md), search again selected
`<`. With one duty the partial case stayed open at (0,2).
History, compiled search, the independent engine and reference checks
agreed on the planted edit.
Fresh STARK and Ligero proofs verified against separately retained
pins for that indexed S7 execution. Both private comparisons matched
42 frames, 21 engine calls and six candidates. Both indexes are spent.
The two retained scalar proof pairs below verified with the original
pins. Private replay required the original recorder. The S15 recorder
reproduced both readings in fresh recordings without issuing scalar
proofs. No execution proof covers the full M6 case.

The [M6 replay](M6.md#reproduce) reproduced the two edits and the
checked guest. In each run we checked the baseline, all 36 plans and
the selected pair again outside search. Only ordinal 35 met all the
decisions and walks. Ordinal 31 met all the walks and missed four
decisions. The separate Lean proof covers both decision bits for
all `UInt32` inputs. The Rust and walk checks are finite. General
equivalence and Telcoin resolution remain open.

## S14 coordinated Rust and Lean repair

Run the [M6 commands](M6.md#reproduce) on a fresh private checkout.
Use the [shared tools](../PIN) and the [M6 pins](../m6/PIN).
The authored source pair has one root, two guards and a third helper
of the same shape outside the dependency closure. M5's result is
unchanged. This case earns no benchmark credit. No model ran during
synthesis or validation.

### Inputs and source binding

The compiled graph fixture at `f60c998` came from `0e3bbea`. In a
separate checkout both graph test modes passed 10 of 10 cases. Lean
4.33.1 reproduced seven compiled files for Base, Main and Legacy,
including the server and private portions. The fixture graph had
three modules, 118 symbols, 745 symbol edges, 351 call edges and
47 external symbols. This checks graph extraction only. The M6
module was compiled separately for every source pair.

A wrong approval stopped with `stale-input` before the baseline.
The live and replay packets both matched the reviewed bytes.
The [adapter tests](../test/s14/adapter.c) exercise the schedule,
stale source and revision, overlap, type, binding and report checks.
The four [guest refusals](../test/s14/refuse/) gave `TYPE_MISMATCH`
for the wrong revision, type, subtree or scope.
The [locator tests](../test/s14/Bindings.lean) matched the original
sites and refused nine changes to the graph, import, signature or
syntax. The separate harness tests checked the pending fifth height.

### Results

The control missed entry at (1,1), (2,2) and `(u32::MAX,u32::MAX)`.
It also went past the endpoint from (3,2). Ordinal 35 changed
`initial` from `>` to `>=` and `further` from `>=` to `>` in both
files. The original and all ten single-site changes failed. Of 25
two-site changes, 24 failed. Only plan 35 passed. Both patched
files preserved the spare helper, comments and all bytes outside
those tokens. The generated plan was 3097 bytes and the diff 874.

Each plan had 15 decision pairs and eight bounded walks. All 36
plans, candidates, observation digests and records were distinct.
The repair evaluator and Wasmtime agreed on 540 calls per table
and on the four out-of-domain refusals in each run. LLBC, the native
Rust harness, the Lean module and the repair guest agreed on the shared
observations. The Lean kernel checked both named finite results
with no axioms. The 35 counterexamples are refutations on this
domain. No row was unresolved. The unique match required no
abstention. General equivalence remains open. Multi-site S7 roles
are unsupported.

Across the table, 351 of 540 pairs and 165 of 288 walks disagreed
with the request. The rejected plans missed two to 14 pairs each.
Plan 31 used `>=` for entry and `!=` for continuation. It passed
all eight walks. It still set the continuation bit for four
inputs below the limit, including (2,3). A walk starting there
makes no visits. Checking the decisions separately exposed this
error.

[Independent Rust tests](../test/s14/Independent.rs) used interval
length at 65,536 byte pairs and 121 boundary pairs. They compared
the prefix through a possible fifth visit on the byte pairs and 80
more inputs, counting repeats. All three tests failed on the
original and passed on both re-applied patches.
The [separate Lean theorem](../test/s14/Independent.lean)
proves both result bits for arbitrary UInt32 inputs on the repaired
source. It uses `propext`, `Classical.choice` and `Quot.sound`.
Kernel reduction refuted the original at (65536,65536). The theorem
does not cover Rust, full walks or extraction.

### Replay and cost

Three earlier comparisons exhausted the Errand interpreter arena.
One attempt timed out in the Lean locator at row 0. A fifth
replay rejected the root directory argument of a scalar worker.
The driver now runs each group of scalar checks and the final
comparison in separate processes. It checks both directory
arguments against their exact locations in each run. The five
failed attempts took 4038.05 seconds elapsed and 1345.57 CPU
seconds, with peak RSS 1799274496 bytes. None earned a replay
verdict. The 180-second command limit and both proof obligations
stayed fixed.

The measurements below are individual runs on one host. Clock
and CPU times are in seconds from `time -l`. RSS is the highest
process peak in bytes. Search and replay include all tool starts,
the control, the 36 candidates, application and recheck. The
separate tests and proof backends ran outside those passes.

| Run | Elapsed | User | System | RSS |
|---|---:|---:|---:|---:|
| Review | 91.37 | 25.86 | 7.15 | 107659264 |
| Search | 875.93 | 192.97 | 146.79 | 1794113536 |
| Replay | 488.53 | 171.04 | 111.09 | 1800110080 |
| Independent tests on search | 9.34 | 0.92 | 1.32 | 419250176 |
| Independent tests on replay | 1.71 | 0.78 | 0.37 | 422428672 |

The completed replay repeated all 36 plans and matched the table,
selection, sources, diff, compiled Lean module and receipts. Of
1875 search records and 1945 replay records, 38 per run had
exit 1. These were the control, 35 rejected guest checks and two
commands producing diffs. Every other exit was zero. A separate
build of `langc` reproduced the codes and both streams for all 38
guest files on each side. A second count from raw streams confirmed
the mismatch totals. Rebuilding from names and original source text
matched all 152 Rust and Lean files across the two runs. Changing
one untouched comment in a test copy caused a refusal.

The exact digests apply to this tool and path profile. Review the
inputs again in a new checkout. Compare the two runs from that
checkout.

| Artifact | SHA-256 |
|---|---|
| `review.txt` | `7cfebbe0fcc9237b037060fe031253921c9d57013306a2eebb61d38ddc5591f0` |
| `selected.json` | `d332ff8c39b9fd0c7f2b5dabb1ed89278c66416cffe0db26271ca46d700e58a7` |
| `selected.diff` | `d6a161f244ca8911dc71ccd9fa06d8dc7e507ed0c17ea2c3bbb641b77dbef3cd` |
| `comparison.tsv` | `989509e483b1db0447a00cfe7c3692aaff664e69d669b10d0bff9c0708d4b02f` |
| `selected/patched/Range.olean` | `7663502c94d8d7cc24421fe570a26f4b403b8b7de4e8346942cd4e6c6f0c3e51` |

These digests record the completed validation run prior to post-review
hardening of wire framing, close-time manifest regeneration, locator
checks and replay checks. Review and compare fresh runs in your checkout.

The selected guest checked 80 definitions and 11 proofs in store
format 1. Two builds verified the snapshot. Updating the same store
with row 0 returned `ALIAS_CONFLICT`. The snapshots before and
after that refusal were byte-identical.

### Execution proofs and limits

The evaluator and Wasmtime returned 2 for `rangeGate 0 1 2 2`.
The reviewed requirement at (2,2) is 1. This frame shows that a
valid proof of execution can record a wrong decision. Both returned
4 for `rangeGate 6 0 0 0`, the refusal for an invalid first tag.
Fresh [S8](STARK.md) and [S9](LIGERO.md) proofs for each frame
verified against separately saved pins. The verifiers agreed on
claim and verdict. Each pair passed 23 negative controls.
All four indexes are spent. The proofs were 14,869,952
bytes for STARK and 3,975,424 for Ligero. Across the two pairs,
peak RSS was 218,808,320 bytes.

| Frame | Ligero prove / verify (s) | STARK prove / verify (s) |
|---|---:|---:|
| Decision | 17.33 / 0.69 | 32.21 / 0.34 |
| Invalid tag | 8.24 / 0.66 | 44.55 / 0.29 |

The S7 checks used new recordings before and after the tool
manifest changed. All four S7 indexes are spent. The final pair
matched 42 frames, 21 engine calls and six candidates. The paired
check passed 23 refusals, the public checks 36 for STARK and 53
for Ligero, and both private checks 21 each. Ligero took 4.59 s to
prove and 0.53 s to verify. STARK took 14.90 s and 0.41 s. Peak
RSS across the final proof and control runs was 1051787264 bytes.

These checks establish execution of the indexed computations.
The compiler, recorder, source adapters, toolchain, retained pins,
private traces and the interpretation of observations remain in
their [respective trust boundaries](EXECUTION.md).

### Regression checks

Clean builds passed `make check` and `make check-sanitize` with
and without the parser vendor. The portable build skipped the
parser-dependent cases. Each pair reported 48 checks and included
the four guest refusals and 14 malformed word controls.

The S6 and S7 searches, Wasmtime comparison, M3 transfer,
M4 full and partial cases and links passed. All 693 records
matched their stream digests. The 74 nonzero exits reproduced
the earlier refutations and diffs. M4 kept the partial case open
at (0,2). Direct guest checks matched all 154 earlier M4 and M5
compiler outcomes. We did not rerun the M5 cohorts.

The M2 case suite reproduced nine expected refusals in 219
records. The offline survey and the survey with frozen
CodeRankEmbed-Q8 vectors each verified 282 records. Both ranked
the file first on 9/10, the definition on 8/10 and the exact node
on 8/10. At cutoffs three and five each score was 9/10. Ranking
declined 2/10 and repair declined 7/10. The separate plant scored
1/1 throughout. Both link checks matched six edits and their
candidate bytes across four passes.

## S13 held-out Telcoin changes

The [local evaluation](M5.md) records the snapshot, protocol,
denominators, timings and replay steps. The 100 distinct changes
and 100 recent issues share 44 issues. Of the 156 in their union,
104 have a reference change. All 156 have an exact base and issue
text. The 52 ungraded issues belong to the recent set. Keep them
in the recent report. Neither cohort yielded a repair.

The [guest checks](../test/s13/laws.lang) cover time and ancestry,
shared schedules, pending claims, cohort membership, vocabulary and
stop decisions. The [scoring laws](../test/s13/scoring.lang) separate
path, shape and issue evidence. Run `make check` and
`make check-sanitize` with `M1_VENDOR` for the full gates. Without
the parser, the combined guest, six Errand checks and formatting,
and [grading controls](../test/s13/grade.c) still run. With it,
include [adapter controls](../test/s13/controls.c) for stale source,
scope, history, ordering, edits and replay.

The literal frontend admitted no issue. The only reviewed diagnostic
was #1909. On each of two passes, 31 guest programs passed vocabulary
and typing checks. Adding the unchanged [claim](../m5/claim.lang)
gave 31 `PATH_END` refusals at `positiveEndpoint`. This includes the
three base controls. The following rows cover every distinct source.
Only the indicated `<` changed. The guest compares all eight stop
decisions together. The witness column gives one failing input as
(number, end_number). A, B, C and D are separate [Rust tests](../test/s13/native.rs).

| Seed row | Guard | Token | Witness | A | B | C | D |
|---|---|---|---|---|---|---|---|
| 00 | Unchanged | `<` | Continue (0,0) | Fail | Pass | Pass | Pass |
| 01 | Entry | `!=` | Continue (0,0) | Fail | Fail | Pass | Fail |
| 02 | Entry | `<=` | Continue (0,0) | Fail | Pass | Fail | Pass |
| 03 | Entry | `==` | Continue (0,0) | Fail | Pass | Fail | Pass |
| 04 | Entry | `>` | Continue (0,0) | Fail | Fail | Fail | Fail |
| 05 | Entry | `>=` | Continue (0,0) | Fail | Fail | Fail | Fail |
| 06 | Continue | `!=` | Continue (0,0) | Fail | Fail | Pass | Pass |
| 07 | Continue | `<=` | Continue (2,2) | Pass | Fail | Pass | Fail |
| 08 | Continue | `==` | Continue (2,2) | Pass | Fail | Fail | Fail |
| 09 | Continue | `>` | Continue (0,0) | Fail | Fail | Fail | Fail |
| 10 | Continue | `>=` | Continue (2,1) | Fail | Fail | Fail | Fail |

- A requests heights 6 down to 1 for a lower bound of zero.
- B requests 9 down to 6 inclusive. Both rows passing A omit 6.
- C checks a singleton at the u64 maximum and an empty range.
- D checks a retry yielding 8, 8, 7 and an abort yielding just 8.

Every suite exited 101 with a named failure. Two runs in separate
copies agreed on all 44 results. The controlled peer has a request
limit and an immediate timer. Only one poll is allowed. The tests
exercise the extracted async declaration with these substitutes.
Separately, all 11 full sources passed a locked package build and
workspace check. Neither gate exercises a live network.

[Replay](../test/s13/replay.lang) checked all 188 recorded calls per
pass, the saved and recomputed profiles against a separate approval,
and the plans, patches, terms, diagnostics and native joins.
The [result reader](../test/s13/results.lang) checked the native
commands, outputs and statuses. Changing the approved profile, a
material pin or the expected build command caused a refusal.
So did using an edit as the base or swapping two named test outcomes
while keeping the failure count unchanged.
Independent guest checks reproduced all 124 M5 compiler outcomes.
The [trust limits](M5.md#what-was-checked) apply throughout.

The format 1 store accepted the M5 guest with 203 definitions and
13 proofs, including the inherited laws. A second database stored
seed row 07 through the vocabulary checks. Adding the issue law
failed at `positiveEndpoint`. Before and after snapshots matched
byte for byte, with revision 1 and 172 definitions. A fresh load
of the earlier M4 checked guest reproduced its content digest.

The S6 and S7 searches, engine comparison, M2 surveys, M3 transfer
and M4 full and partial replays also ran. The fresh STARK and Ligero
proofs agreed on the indexed S7 execution. Both indexes are spent.
Neither proof covers Telcoin, native compilation or the issue law.

## S12 reviewed requirements

[Run M4](M4.md#run-the-checks) on the [planted issue](../test/s12/issue.txt).
The [review](../test/s12/approved.txt) accepts one synthetic suggestion
and rejects one. It cites six duties on five pairs. MAX is 4294967295.
The first pair must return MAX without panic. The second must return
5. The third must preserve 8. The fourth must return at most 8. The
last must return 0.

| Edit | (MAX, MAX) | (4, 8) | (9, 8) | (8, 8) | (0, 0) | Result |
|---|---|---|---|---|---|---|
| `<` | MAX | 5 | 8 | 8 | 0 | Checked observation |
| `<=` | panic | 5 | 8 | 9 | 1 | Counterexample on the base |
| `>` | MAX | 8 | 10 | 8 | 0 | Counterexample |
| `>=` | panic | 8 | 10 | 9 | 1 | Counterexample |
| `==` | panic | 8 | 8 | 9 | 1 | Counterexample |
| `!=` | MAX | 5 | 10 | 8 | 0 | Counterexample to preservation |

Before either search the unchanged base failed with `PATH_END` at
`lawBounded`. The binding law passed. Both passes selected the same
one-token edit. Both reapplied it and checked the patched program.
The candidate SHA-256 is
`da0ce9babf89bf44e5b3d2daac74da0b5ac5bcd0395bb0d673ee5a9e58c31590`.
The [readback](../test/s12/replay.lang) checks both sets of stored
results and links the common inputs, operations, sources and patches
to S6 and S7. Only the three shared inputs have that comparison.

The [partial case](../test/s12/partial/issue.txt) admits `<`, `>`
and `!=`. At (0, 2) the first returns 1 and the second returns 2.
A requirement of 7 at (4, 8) admits no operator. Both cases replay
without selecting a patch. The [conflict](../test/s12/conflict.txt)
requires 10 at (9, 8) and preservation of 8. The
[feature](../test/s12/feature.txt) lacks `reset_counter`. The
[open question](../test/s12/unclear.txt) lacks an answer at (8, 8).
Those cases stop before search, as do a passing base, an old panic
needed for preservation and a stale approval.

The [guest laws](../test/s12/laws.lang) cover required returns,
preservation, missing readings, revision indices and open claims.
A [wrong revision](../test/s12/refuse.lang) gives `TYPE_MISMATCH`.
The [host controls](../test/s12/controls.c) cover quotes, suggestions,
conflicts, bounds and mismatched receipts. The readback accepted
three intact recordings and refused 19 altered copies.

- Changed issue text, suggestions, decisions or approvals broke
  agreement with the saved review.
- Substituting the tool manifest, parent profile, base terms, base
  check or edit command broke a binding.
- Swapping readings, receipt, source, graph, LLBC, diagnostic or
  checked guest failed. So did swapping the data and guest together.
- The selected source and diff had to match the patch records.
  Replacing the same diff in both passes still failed.

On the pinned AArch64 Darwin setup the full search and replay took
74.93 s with peak RSS of 197607424 bytes. The partial case took
70.08 s and 197640192 bytes. A separate run at the limit of 12
duties and 15 calls chose the same edit twice. A thirteenth duty
stopped the draft before approval with a budget refusal.

These are bounded checks under the [recorded assumptions](../m4/assumptions.txt).
No held-out Telcoin change contributes to these results.

## S11 grammar mining

[Run M3](M3.md#run-the-checks) on the [ordered sample](../m3/history.txt).
The exclusive cutoff is 2026-01-01 UTC. The tip is
`b74d6d426f3eae64d977c613953f30b8c3fbd118`. The manifest retains
each parent and both whole-source hashes. The recorder reads only
the specified Git objects and their ancestry. Neither the target
nor an earlier result enters the training packet.

| Earlier commit | Path | Aligned change |
|---|---|---|
| [df9becd7](https://github.com/commonwarexyz/monorepo/commit/df9becd768fd9efde9890b4b19911239a7320244) | `storage/src/adb/current.rs` | `end_loc >= op_count` became `end_loc > op_count`. |
| df9becd7 | `storage/src/mmr/verification.rs` | Two loops changed `<=` to `<` for the range and subrange bounds. |
| [f0f4bd1d](https://github.com/commonwarexyz/monorepo/commit/f0f4bd1da1da6586a7cf4cf1466547b6dd3c5efc) | `storage/src/adb/sync/target.rs` | `lower_bound > upper_bound` became `lower_bound >= upper_bound`. |

The [freeze](../test/s11/history.freeze) contains four SHA-256
digests. Independent mining reproduced the packet, ordered ledger
with all provenance, typed grammar and shapes byte for byte. Each
rule cost one and had one supporting commit. In order the changes
were `<=` to `<`, `>` to `>=` and `>=` to `>`. The two loop changes
share a rule and keep separate evidence.

The [frequency baseline](M3.md#historical-shapes) kept 54 of 61
hunks. For an old binary expression, one commit voted for replacement
with no new named material. The other split its vote between a binary
expression and a call. The first shape won with half the mass. It
describes the disappearance of the equals sign but supplies no
operator or binding. The grammar supplies both.

### Unseen file

The source SHA-256 was
`3cc0f2dbbbdda2eaad25e7a2278fc0925aeb92776cab9fd8d24ea5b92a36bd2d`.
The only match at `counter.rs`, function `bounded`, used two distinct
`u32` parameters. It replaced bytes [171,173) of the expression at
[169,179). The checked output SHA-256 was
`da0ce9babf89bf44e5b3d2daac74da0b5ac5bcd0395bb0d673ee5a9e58c31590`.
The original failed `lawBounded`. The candidate and the file made
by applying the unified diff passed the [M1 checks](M1.md) on the
three frozen input pairs. All other inputs remain open.

This is a planted transfer check on a supplied function. It establishes
no localization rate, general repair rate or held-out Telcoin score.
The Boolean and argument examples below are synthetic. Neither
execution proof backend attests to historical inference or to Rust
semantics.

### Refusals and coverage

The kernel refused the incomplete binding, repeated-variable,
predicate, call, cost, match-order and freshness laws. It also
refused a changed cost, a missing origin, the wrong replacement
operator and an incompatible parameter in generated terms.
The [guest laws](../test/s11/laws.lang) distinguish bare `i32`
literals from contextual `u32` literals. The latter allow 4294967295.
Two bare decimal operands stop at 2147483647.

The [syntax controls](../test/s11/controls.c) cover changed owners,
conflicting declarations, ambiguous alignment, repeated and distinct
bindings, a missing name, shadowing, a wrong callee, literal overflow,
stale source and weighted votes. The [packet controls](../test/s11/packet.c)
load additional comparison, predicate and argument rules without
changing the compiler. They check overlap, changed blobs, malformed
order, truncated frames, extra answers, altered rules, substituted
plans, wrong diff paths, file mode and changed witnesses. The Errand
paths check framing, history order, Git options, refusal categories,
frozen summaries, trial identity and the comparison of completed runs.
Swapping the reference run into the compiled slot fails.

### Repeated runs

The table gives wall time and peak resident bytes from `time -l` on
the pinned AArch64 Darwin host. The two mining rows each include
local Git reads, parsing, grouping, guest checking and writing the
results to a new directory. The live gate includes its own two
mining runs and two transfers. The independent searches ran afterward.
These are observations on this sample.

| Check | Seconds | Peak resident bytes |
|---|---:|---:|
| First mining run | 1.11 | 97566720 |
| Second mining run | 0.93 | 97206272 |
| `check-m3-live` | 60.65 | 631046144 |
| `check-s7-live` | 80.26 | 631095296 |
| `check-s7-engine` | 5.66 | 374177792 |
| `check-m1-live` | 67.41 | 631078912 |
| `check-m3-link` | 0.26 | 62930944 |
| `check` with the Rust parser | 304.04 | 913932288 |
| `check-sanitize` with the Rust parser | 193.98 | 923041792 |

All checks passed. The live gate recorded 112 commands. Both baseline
law failures and both nonempty diffs returned 1. The other 108
commands returned 0. The two generated guests matched byte for byte.
The receipts agree on the candidate, syntax, profile, harness, law
and observation. Each run binds its own command record. Both passes
of each independent search selected the same edit, candidate bytes,
readings and patch. A format 1 update checked 109 definitions and
four laws. The standalone snapshot passed independent verification.

## S10 issue localization

[Run M2](M2.md) with the same read-only inputs as M1. The private
survey freezes three synthetic source files, ten issue texts, the plant,
its issue and both label files before ranking. It runs the two
encoders separately. CodeRankEmbed uses the pinned Q8_0 model and
frozen signed rows. The offline run uses `subword-v1`. Neither sees
an answer path, a function field, a supplied edit or a prior winner.

The [scorer](../test/s10/recall.c) checks all eleven command results,
the current inputs, the saved ranking packets and both reports before
it reads the [synthetic labels](../test/s10/labels.tsv) or the
[separate plant](../test/s10/plant.tsv). It derives the byte ranges
by looking up each unique literal inside its declared function. It
uses no ranking or parser code. A file hit requires the path and file
digest. A definition hit requires that path, function, range and
declaration digest. Exact node hits require the right function,
declaration, expression range, kind, file and expression hashes.

### Recall

Both encoders produced these ranks. Intervals include ties. Count a
hit at cutoff k only if the score is positive and the entire interval
ends at or before k. Count refusals in the denominator. An asterisk
marks zero evidence, which always misses. Origin refers to the target
file. Ready means the anchor can reach M1. It says nothing about
whether an edit satisfies a requirement.

| Issue | Origin | File | Definition | Exact node | Decision | M1 |
|---|---|---:|---:|---:|---|---|
| 01 | discovered | 1 | 1 | 1 | unique | ready |
| 02 | discovered | 1 | 1 | 1 | unique | ready |
| 03 | discovered | 1 | 2 | 1 | unique | ready |
| 04 | cited | 1 | 1 | 1 | unique | unsupported |
| 05 | discovered | 1 | 1 | 1 | unique | unsupported |
| 06 | cited | 1 | 1 | 1 | unique | unsupported |
| 07 | cited | 1 | 1 | 1-2 | ambiguous | ambiguous |
| 08 | discovered | 1-3\* | 1-10\* | 1-11\* | no evidence | no evidence |
| 09 | discovered | 1 | 1 | 1 | unique | unsupported |
| 10 | discovered | 1 | 1 | 1 | unique | unsupported |

| Level | Top 1 | Misses | Top 3 | Misses | Top 5 | Misses |
|---|---:|---:|---:|---:|---:|---:|
| File | 9/10 | 1 | 9/10 | 1 | 9/10 | 1 |
| Definition | 8/10 | 2 | 9/10 | 1 | 9/10 | 1 |
| Exact node | 8/10 | 2 | 9/10 | 1 | 9/10 | 1 |

Across the seven uncited targets the first ranks gave 6/7, 5/7 and
6/7 respectively. For the three cited targets the figures were 3/3,
3/3 and 2/3. In 03, `write_receipt` ranked above `deliver`. The
typed call led to the top comparison in `deliver`. In 07 both
comparisons shared first place. In 08 no node had evidence.
Ranking declined 2/10 and repair declined 7/10 including five sites
outside the M1 profile. These small constructed examples measure
fixture recall. They cannot establish an advantage for either model.

The plant was a separate 1/1 at every level and cutoff, with zero
misses and zero refusals. The issue gave no path or function. Its
first comparison was [169,179) in `bounded`, with operator [171,173).
None of these examples count toward a Telcoin benchmark.

### Checks and limits

The kernel refused the incomplete admission, ambiguity, budgeted
routing and obligation laws at `PATH_END`. The completed
[guest](../targets/locate.lang) checks with this checkout's
`build/langc`. The Errand tests include changed observations, model
selection, tool identity, typed graph projection, command results
and comparison of independently obtained edits. The TinyCC and
Clang UBSan [controls](../test/s10/controls.c) cover stale and
overlapping nodes, malformed inputs, altered revisions and graphs,
quote filtering, model and vector mismatches, oversized inputs,
opaque edges, depth and seed ties. They also cover key words inside
other words, a graph tag that changes under a correct packet digest,
an edit to a second root after bind, a frame length that wraps past
2^64, a digest match against NULL and inputs exactly at each size
limit next to their +1 twins.

`check-m2-cases` ran both routes, a fresh replay and six refusals.
A newline outside the node made the recorded source stale. A changed
graph disagreed with its original capture and regeneration. The other
refusals covered ambiguity, zero evidence, unsupported syntax and an
explicit empty vector table. All 219 command records had the expected
status and matching stream digests. The two surveys each had 282
zero exits. TinyCC and UBSan agreed on all recall rows. An incomplete
survey was refused before scoring.

In the final private runs the live cases took 229.10 s. The learned
survey with frozen vectors took 291.07 s and the offline survey took
586.05 s. Their peak resident sizes were 197804032, 197853184 and
197509120 bytes respectively. These elapsed times include building
and replay. Other checks shared the host. Encoding is separate and
these figures cannot compare encoder speeds.

The M2 plan commits its own input digest. After substituting only
the run profile field, all six operations and candidate bytes from
each plant route matched the two passes of the compiled search and
the two reference passes. Wasmtime matched the 21 frames and three
controls. The selected diff and the patched bytes matched on all
four passes. Only `<` passed the three unchanged observations.
The obligation stays open for other inputs. Neither the checker nor
the two [proof backends](#s9-paired-execution-proofs) certify ranking
quality, tool correctness or the sufficiency of the law.

## S9 paired execution proofs

The [Ligero argument](LIGERO.md) and the [STARK](STARK.md) share
one [RXT1 file](EXECUTION.md#private-format-rxt1) per recording. Each
public result below requires its own verifier success against a pin
retained from the trusted recorder before proving. The results cover
indexed arithmetic on committed values. They rely on the checker,
compiler, input reader, recorder, hash model and pin delivery. Rust,
extraction, host tool correctness and law adequacy remain external.

### Commitment measurements

The [cost program](../test/s9/cost.c) uses a separate hash domain and
a 12,296-gate synthetic relation. Each process generates new randomness,
indexes, proves and verifies its own 3,975,424-byte proof. Proving
includes the private index check. TinyCC built both suites on AArch64
Darwin with [the pinned libcrypto](../PIN). After a pilot pair, ten
pairs alternated which hash ran first. The first series preceded the
production choice. The second used the final proof sources. Each time
is a median in CPU seconds. RSS is the highest process peak in bytes.

| Series | Suite | Index | Prove | Verify | Peak RSS |
|---|---|---:|---:|---:|---:|
| Initial | SHA-512 | 0.853231 | 3.831315 | 0.3064335 | 77234176 |
| Initial | BLAKE2b-512 | 0.8787385 | 3.8563225 | 0.322322 | 77938688 |
| Repeat | SHA-512 | 0.9542465 | 4.2347250 | 0.3444825 | 77774848 |
| Repeat | BLAKE2b-512 | 1.0235275 | 4.3238005 | 0.3390345 | 82231296 |

SHA-512 had the lower median index and proof time in both series.
BLAKE2b verified slightly faster in the repeat. The ranges overlap.
The choice of SHA-512 applies to this profile. It leaves the format 1
store and all S8 identities intact.

### Gates and independent execution

Both `make check` and `make check-sanitize` passed with the pinned
`M1_VENDOR`. Both passed without it and printed the explicit M1 adapter
skip. The guest checks covered 54 inputs and the refusal sets. All
61 canonical views round-tripped. The [argument test](../test/s9/arguments.c)
used a valid proof before each bad selector, copy, verdict, code, zero
or sum test. Its synthetic rows go through `lg_prepare`. Live indexing
also requires `lg_bind` to consume the exact private tape.

The [compiled search and Wasmtime replay](TARGETS.md#build-and-run)
and [reference search](M1.md#run-the-checks) used three fresh absolute
directories. No prior result went into a search. The four independent
baseline commands failed at `lawBounded` with distinct command digests.
Each pass tried all six edits in order, including the unchanged second
row once. Only the first passed. Results, selected diffs and freshly
patched files matched byte for byte. Wasmtime matched 21 live frames
and three controls. In separate checks it matched the Errand model
on the five role fixtures below. Both the evaluator and Wasmtime
returned 777 on the scalar overflow input.

### Fresh pairs

The trusted recorder issued separate pins from one private trace per
case. Each pin was saved outside the recording before either proof.
The private replay and both proof runs used the original bytes.
Each verifier received its retained pin, the shared claim and its own
proof, in that order. A role failure leaves the Rust obligation open.

| Input | RXT1 bytes | STARK accepted | Ligero accepted |
|---|---:|---|---|
| Overflow | 52519 | scalar returned | scalar returned |
| Short search | 192016 | budget exhausted | budget exhausted |
| Extraction | 195949 | extraction failed | extraction failed |
| Two winners | 212028 | ambiguous result | ambiguous result |
| Changed vote | 212028 | stale input | stale input |
| High word | 192412 | malformed input | malformed input |
| Full search | 2997946 | whole search replayed | whole search replayed |
| Full repeat | 2997946 | whole search replayed | whole search replayed |

An independent C reader with no project dependencies checked the
claim bytes, all wire references, gate equations, verdict, tape
framing and exact length of all eight traces. Each full run had
15,402 gates, 11,754 values and 597 records in 2,457,529 tape bytes.
The two recordings used different pins. Trace, claim and pin hashes
stayed fixed across both proof issuances within each recording.

The [read counters](../test/s9/reads.c) saw a 64-byte pin, a
513-byte claim and exactly one proof per reader. They checked EOF
and close on all three. The instrumented reader opened no fourth file.
These counts exclude library and operating system activity. The proof
lengths were 14,869,952 bytes for STARK and 3,975,424 for Ligero,
about 73.3 percent fewer bytes for Ligero.

Each row below is one run. Times are seconds from the host's
`time -l`. CPU adds user and system time. RSS is the process peak
in bytes. The recorder built both indices before timing either prover.
Ligero ran first. Host load varied. These observations give local
costs, with no claim about general performance.

| Input | Backend | Prove elapsed | Prove CPU | Prove RSS | Verify elapsed | Verify CPU | Verify RSS |
|---|---|---:|---:|---:|---:|---:|---:|
| Overflow | STARK | 16.77 | 13.04 | 218054656 | 0.42 | 0.16 | 18939904 |
| Overflow | Ligero | 4.16 | 3.88 | 74137600 | 0.56 | 0.32 | 12402688 |
| Short search | STARK | 20.55 | 14.45 | 218775552 | 0.17 | 0.16 | 18808832 |
| Short search | Ligero | 5.35 | 4.52 | 71598080 | 0.42 | 0.37 | 12582912 |
| Extraction | STARK | 16.11 | 13.82 | 217415680 | 0.18 | 0.17 | 19038208 |
| Extraction | Ligero | 6.28 | 4.42 | 71647232 | 0.34 | 0.33 | 12435456 |
| Two winners | STARK | 22.65 | 14.61 | 219103232 | 0.18 | 0.17 | 19021824 |
| Two winners | Ligero | 7.70 | 4.81 | 70090752 | 0.85 | 0.40 | 12730368 |
| Changed vote | STARK | 32.05 | 15.11 | 218103808 | 0.22 | 0.20 | 18743296 |
| Changed vote | Ligero | 12.38 | 4.86 | 70139904 | 0.64 | 0.41 | 12746752 |
| High word | STARK | 27.45 | 15.19 | 217612288 | 0.18 | 0.17 | 18857984 |
| High word | Ligero | 11.87 | 4.90 | 70139904 | 0.46 | 0.40 | 12910592 |
| Full search | STARK | 22.34 | 14.39 | 216956928 | 0.54 | 0.20 | 18857984 |
| Full search | Ligero | 8.01 | 4.60 | 72351744 | 0.40 | 0.37 | 12697600 |
| Full repeat | STARK | 25.40 | 16.14 | 217415680 | 0.23 | 0.21 | 18923520 |
| Full repeat | Ligero | 4.16 | 1.43 | 78020608 | 0.92 | 0.11 | 22708224 |

Recording both indices for the full search took 4.46 elapsed seconds
and peaked at 689979392 bytes. The first private replay took 5.45
seconds and peaked at 703152128 bytes. The two [independent checks](../test/s8/independent.c)
each matched 42 frames, 21 Wasmtime calls, six candidates and fresh
patches to the checked recording.

The repeat used a new recording of the completed compiled run.
The recorder, Ligero prover and verifier, Ligero public controls,
both instrumented readers, paired test, independent comparisons and
private controls used Clang with undefined-behavior checks. The
STARK prover, verifier and public controls still used TinyCC. The
same comparisons passed. Use the first full run to compare TinyCC
costs. The repeat mixes builds.

### Refusals

The [paired checks](../test/s9/paired.c) verified both proofs before
each change. They rejected swapped pins or proofs, changed wires,
missing or reordered gates, corrupted tape records and partial inputs.
There were 23 refusals for the scalar, 24 for each single role and
23 for each full search recording. The production Ligero verifier
also rejected both calibration pilots from the repeat. A live scalar
check passed directly before each rejection. Both refusals returned
exit 1 with no standard output.

All eight recordings passed 36 [STARK](../test/s8/controls.c) and
53 [Ligero](../test/s9/controls.c) public refusal checks. These cover
the expected pin, program, library, guards, artifacts, laws, tools,
index, claim, verdict, lengths, coefficients, openings and terminal
checks. The Ligero C check preserved the supplied result on failure.
Both readers also verified all six standalone results under UBSan.

On each full recording the two backends separately rejected all
21 [private changes](../test/s8/records.c),
including a missing row, reordered search, short budget, failed
extraction, changed evidence, selection, diff and patch recheck.
The original proof passed before every change. The original recording
replayed again after the controls.

## S8 indexed executions

See [the private trace and supported entries](EXECUTION.md) and
[the STARK parameters and assumptions](STARK.md). Only the separate
verifier can accept a proof against an independently obtained pin.
It checks repair-lang arithmetic for those committed values. The
compiler, the private input reader and delivery of the expected pin
are trusted. Rust, Charon, other host tools and law adequacy remain
outside that statement.

### Hash choice

Before choosing a hash, the [cost test](../test/s8/cost.c) compared
three matched pairs of prover and verifier runs. TinyCC compiled the
same C99 code on AArch64 Darwin with the pinned libcrypto. It used a
synthetic 12,296-row circuit padded to 16,384. Both proofs were
14,869,952 bytes. Times are median process CPU seconds. Memory is
maximum resident bytes.

| Hash | Index | Prove | Verify | Max RSS |
|---|---:|---:|---:|---:|
| SHA-512 | 1.358739 | 11.895201 | 0.149655 | 217939968 |
| BLAKE2b-512 | 1.671349 | 12.911974 | 0.212844 | 218939392 |

SHA-512 cost less in both proving and verification. The production
suite uses it throughout the proof. Calibration uses a distinct
domain. No timing here establishes a security level. Store format 1
still uses SHA-256.

### Entry checks

Each of these fresh recordings replayed byte for byte. Before proving,
a separate copy of each pin was retained. The matching verifier accepted
each proof and returned the listed verdict. All proofs have the same
length. The private file sizes differ.

| Entry | Verdict | Active rows | Private bytes | Prove user seconds | Verify user seconds |
|---|---|---:|---:|---:|---:|
| Scalar checked sum | Returned | 749 | 52519 | 16.08 | 0.21 |
| Search | Budget exhausted | 181 | 181311 | 15.66 | 0.19 |
| Apply and check | Extraction failed | 291 | 185244 | 15.24 | 0.20 |
| Replay | Ambiguous | 736 | 201323 | 15.31 | 0.19 |

For the [checked sum](../test/s8/scalar.lang), the unsigned maximum
plus one used the fallback 777. Wasmtime and the evaluator both returned
777. The role frames gave 14, 12 and 16 in the independent Wasmtime
engine, the generated Errand program and the byte reader. These are
single calls. A failed extraction in a complete search still prevents
a whole-search proof.

The file tests verified a good proof before each of 18 negative checks.
They rejected truncated, oversized and full-length zero proofs, a wrong
pin, swapped proof and claim files, a directory and an extra argument.
Each spent recording refused a second issuance. Changes to six private
replay inputs failed, including a valid different frame. Both TinyCC
and Clang with undefined-behavior checks accepted the four fresh proofs.
Each proof passed [36 public controls](../test/s8/controls.c), including
re-pinned changes to individual claim fields. The largest prover and
verifier resident sets across the four cases were 217808896 and
19349504 bytes.

After a change to report buffered write errors, the recorder's digest
changed. Fresh recordings used new blinds. The compiler guard, tool
and index commitments differed. The earlier recorder rejected each
new private replay. The remaining claim fields and every gate,
value and tape byte agreed with the earlier run.

The [terminal test](../test/s8/final.c) rebuilt openings for an
incorrect final polynomial. It also used a new pin and fresh transcript
for a false public verdict, while folding the original witness. Both
failed. Disabling just the public verdict term in a separate test build
made that test fail. Reindexing after omitting or moving gates also
invalidated the proof.

### Full search

A fresh [compiled run](TARGETS.md) and an independent [reference
run](M1.md) each made two passes with the frozen Rust claim and
harness. The post-run comparison checked all four failed preflights
and 28 receipt chains. All six operations, candidate bytes, readings,
verdicts and selections matched. The results were the same as in the
S7 table below. Both fresh patch checks in each run passed.
The unchanged candidate remained distinct from the preflight.

The search trace had 15,402 active rows and 11,754 values. Its
2,959,260 bytes included 597 records in a 2,418,843-byte private tape.
The pin was saved before proving. The separate verifier accepted the
proof against that pin with verdict `whole search replayed`. It checks
only the bounded execution described above.

| TinyCC step | Elapsed seconds | User seconds | Max resident bytes |
|---|---:|---:|---:|
| Record and index | 3.38 | 1.83 | 628162560 |
| Private replay | 2.24 | 1.92 | 681754624 |
| Prove | 19.86 | 12.43 | 228917248 |
| Verify | 0.38 | 0.15 | 18759680 |

A separate UBSan recording replayed and its prover took 6.20 seconds
elapsed, 4.44 user and 235634688 resident bytes. Both verifiers
accepted both proofs against their respective pins. A third run using
the Makefile targets and read-only input copies also passed. The
verdict, gate, value and tape bytes matched across all three. A
separate C reader checked the wire ranges, equations, framing and
claim copy without linking the project code.

TinyCC and UBSan both [compared the private tape](../test/s8/independent.c)
against 42 role frames, 21 independent Wasmtime calls, the reference
rows and the newly applied patches. The verifier refused all 36 public
mutations. Both importers rejected [21 private changes](../test/s8/records.c),
including an omission, reordered slots, a shortened budget, failed
extraction, and altered laws, observations, receipts, patch and replay.
Each control required a good verification first.

The public executable linked libSystem and libcrypto. The application
reader consumed 64 bytes of pin, 513 bytes of claim and 14,869,952
bytes of proof. Each read reached EOF. The executable passed with
home-directory data access restricted to itself and these three files.
Denying any one input caused refusal. This check allowed system and
library reads outside that directory. It cannot establish zero knowledge
or a quantum security level.

Both full gates passed with the M1 vendor sources. With that setting
empty both emitted the explicit adapter skip and still ran the other
checks. Each gate covered 61 canonical store round trips, six rejected
trace laws and 800 arithmetic comparisons.

## S7 compiled repair

The [compiled targets](TARGETS.md) ran the same frozen M1 search.
Wasm drove the first pass. Generated Errand drove a fresh pass.
Both checked the broken source separately and saw `PATH_END` at
`lawBounded`. Both found one unchanged row in six proposals.
Each proposal used its own copy, fresh extraction, graph and checks.
The runs stopped after the sixth rule.

| Edit | (4, 8) | (9, 8) | (4294967295, 4294967295) | Fixed claim |
|---|---:|---:|---:|---|
| `<` | 5 | 8 | 4294967295 | Pass |
| `<=` (unchanged) | 5 | 8 | panic | Fail |
| `>` | 8 | 10 | 4294967295 | Fail |
| `>=` | 8 | 10 | panic | Fail |
| `==` | 8 | 8 | panic | Fail |
| `!=` | 5 | 10 | 4294967295 | Fail |

All six operations, bindings, destinations, observations and verdicts
matched. The selected diff changed `n <= limit` to `n < limit`.
Each pass applied the diff to another broken copy and checked it again.
The independent acceptance table passed. All 513 file pins in the
compiled run matched after replay. In a separate check, Wasmtime
matched 21 saved calls. Three [extra calls](../test/s7/engine.lang)
returned 15 for a malformed word, 12 for a failed extraction and
10 for a changed replay row.

A separate live run of the hand-written runner repeated the search.
A post-run check compared all four passes. It verified four failed
preflights and 28 receipt chains, including the four patch checks.
It compared each operation and its bytes under the run's own tool
profile. All 502 file pins in the reference run matched. Both
reference passes matched both compiled passes.

The [role tests](../test/s7/roles.c) checked malformed modules, all
64 patterns of six pass or fail verdicts and a change to each replay
row. Both targets matched [36 independent cases](../test/s7/controls.lang).
The host passed 12 further word and process checks. A stale binding,
a tool refusal, a failed extraction, unsupported semantics and an
exhausted budget each left the claim open.

| Input or output | SHA-256 |
|---|---|
| Shared library | `a1278cc57962791dfc8ff8124507dfcdeaf7045dce9c6edab2bcd5771075642c` |
| Guest | `7425462e2264d1c4f612dd83b1df0bb877eeea670806e9106fce67d5bc52695e` |
| Compiler obligations | `c89d5cc06da12c5b4e192587abd69d734092fa536503becfa65cdc80d12870d2` |
| Search | `a696797dda43c36b23ccb4216d84d407afc5f9883bf644b2d77ee76cf7f12868` |
| Apply and check | `8341d44c2d36a1cd4d88151a0928b95a24e660248d007a80572f0ee5ca97177f` |
| Replay | `0d9f0c30b07217abebf29351455112c81ff40088a06a2759f83f0c2841407eb2` |
| Generated verifier | `6e00c52391f2d0c440e39b2d099bdedfd6aa30f88502bdd04959e8ed387de81e` |
| Compiled profile | `69515d2271982911e3d9b61a6a382bde7144f2d48fa9e238c2e4926a4d92dd79` |
| Reference profile | `bb7f934889587c331a8e7f7b0986feb858b13a245f37170afdd1149679c91149` |
| Ordered plan | `2e38ad1f52567e5d31e35e63c0888c41bb868b6a90e03b2fb76e4682e27079a8` |

The results, selected source and diff have the same hashes as in
[S6](#s6-rust-search-and-replay). Profiles include the deployed tools.
The [external assumptions](TARGETS.md#limits-and-evidence) still apply.
This checks only the three pairs. There is no execution proof or score.

## S6 Rust search and replay

The [M1 run](M1.md) found the comparison in `bounded` from the broken
source. The runner read the claim from the pinned file before checking
the baseline. `lawBounded` failed on the unchanged input. The six rows
then ran in grammar order on separate copies. Each went through a new
parse, Charon extraction, LLBC graph build and Errand proof check.

Only `<` returned 5, 8 and 4294967295 on (4, 8), (9, 8) and
(4294967295, 4294967295). The other five rows failed at `lawBounded`.
The unchanged `<=` row panicked on the last pair. As the
[full table](M1.md#check-every-candidate) shows, `!=` avoided that
panic but returned 10 on (9, 8).
The selected hunk changed `n <= limit` to `n < limit`. Applying it to
a fresh broken copy passed the same checks.

Both searches exhausted the six rules. Replay matched all operations,
candidate hashes, observations, verdicts, selection and applied diffs.
The separate acceptance program checked both results against its own
table. The following SHA-256 values identify the recorded run.

| Artifact | SHA-256 |
|---|---|
| Broken `counter.rs` | `3cc0f2dbbbdda2eaad25e7a2278fc0925aeb92776cab9fd8d24ea5b92a36bd2d` |
| Profile | `09ce09ab19e41aef76acbb4d7107f2edf27e9b0020c5826e0f09e560163cc353` |
| Results | `6756334757958f96f66ec854c7ceffc194d5b67372a1399e47416ccda166d683` |
| Selected source | `da0ce9babf89bf44e5b3d2daac74da0b5ac5bcd0395bb0d673ee5a9e58c31590` |
| Both copies of `selected.diff` | `99fe03af104212fffb319bb6bdc7f52b80efd315d392e131ff2fcac265013879` |

### Gates and refusals

- `make check-s6` passed with 51 positive guests, the earlier refusal
  manifests, four private constructor refusals, five negative overlays
  in both check and build, and three Errand checks. The grammar
  replacement failed at `seedOrder`. The runner, observer and
  acceptance program checked with 288, 27 and 44 definitions.
- `make check-m1` passed. The policy test requires three synthetic
  `PATH_END` refusals at `readDestination`. These are separate from
  the five failures of `lawBounded` in each live search.
- With `M1_VENDOR` set, `make check` and `make check-sanitize` both
  exited 0. Without it, `make check` exited 0 and printed
  `SKIP M1 adapter tests (set M1_VENDOR)`. The live Rust run used
  [`make check-m1-live`](M1.md#run-the-checks) and exited 0.

The checks rely on the [trusted tools](M1.md#trust-and-limits).
They cover three pairs in the supported LLBC fragment. They give no
general Rust proof, execution proof or benchmark result.

## S5 typed comparison

[The M0 example](M0.md) uses the supplied `bounded` site. The entry
checker first refused the [general laws](../test/s5/category.lang)
at `applyIdentity` for the missing interpreter type. It refused
`boundedAlternatives` for the missing candidate type. Separate
checks exposed missing rebinding, receipt reading and pending data.
The first full-declaration comparison hit `EVAL_DEPTH`. A structural
fold now carries the remaining bytes as data. The depth limit stays
in force.

The laws compare identity on the real input, both units as one pair,
associativity at matching revisions and the entire dependent extraction
result. `readWritten` computes on all six comparison tags. Other checks
cover a different valid token, an empty history, missing data, a stale
tree, a bad profile or site, swapped parameters, a changed type and
an unsupported token. `movePending` varies both the destination and
the specification in one dependent path.

### Independent refusals

The [negative inputs](../test/s5/refuse/) run through `check`, `build`
and the checked store. All three commands must name the same failing
definition. The checker diagnoses the first differing index before a
long printed program can obscure it.

| Definition | Diagnostic | Reason |
|---|---|---|
| `wrongOperand` | `TYPE_MISMATCH` | A Boolean comparison was supplied as a `u32` operand. |
| `outsideScope` | `TYPE_MISMATCH` | The variable is a `u32` in another context of the same program. |
| `brokenChain` | `TYPE_MISMATCH` | The second transformation starts at a different revision. |

A fourth input changes only the compiler configuration. Other
controls reject reordered bindings, private constructors, displaced
claims, edits or destinations, short digests and bare bytes.

The first candidate representation admitted a row that paired one
plan with another destination. The [example](../examples/bounded.lang)
now requires agreement over the whole recorded result. The
[store updates](../test/s5/overlays/) try a wrong result, a different
observation, false readbacks, an incorrect correspondence, a proposal
used as evidence and changes to pinned inputs. The C driver compares
the complete saved state with a verified copy after each refusal.

### Source and store checks

`make check-m0` reads the fixed fixture with TinyCC. It checks the
pins, scope, ordered bindings, types and all six output declarations.
It requires one unchanged baseline and a pending obligation on every
row. No source search, Rust proof run or replay takes place.

A library change used to surface as a pin error on a previous store.
A metadata rename could also succeed on that store. The store checks
both the digest and the library bytes before loading guest terms or
switching to WAL. In damaged copies with an incompatible library
and an unreadable term, verify, query, update, snapshot and rename
must all return `STORE_DOMAIN`. There must be no snapshot output or
journal mode change. Normal rename retains the one-row bound.

### Reproducible results

On the pinned host, the two S5 programs add 82 declarations and 21
checked proofs in a fresh store. The commands in [M0](M0.md) produce
11 pins and one open claim. The explicit snapshot verifies by itself.
Rechecking its view with the same roles gives identical names, objects,
edges, library bytes and printed declarations. The new import begins
at revision 1. The original two-update store stays at revision 2.

The gate checks 50 positive guests, 57 canonical round trips, the
existing refusal suites, 14 additional standalone refusals and 14
rejected updates. The Wasm comparisons cover 11,261 calls to existing
scalar entries. Each S5 file builds a validated 20-byte module with
no exports. S5 adds no scalar entry. The three search roles remain
S7 work.

## S4 checked store

`make check` includes the two [store](STORE.md) checks below.
`make check-sanitize` runs them with Clang UBSan. The S4 host uses
the system SQLite library in [PIN](../PIN). The earlier S1 probe
used a separate build.

### Checked revisions

`make check-store` builds [the C database test](../test/storetool.c)
with TinyCC. It calls the actual command driver and opens separate
SQLite readers. The entry driver rejected `--db` with `USAGE`. The
first binding, publication and receipt laws failed at the missing
definitions `relabel`, `publish` and `statusOf`. See the
[guest laws and negative controls](../test/s4/).

- Check SHA-256 against the empty, `abc` and two-block padding
  vectors. Check alias identity across binder spellings. Deny reads
  of objects and edges during a rename with 131 caller hashes.
  Require one changed row and unchanged caller hashes.
- Interrupt the first step of the metadata read. Require an outside
  SQLite error. Check that an ordinary proof under one group of 193
  binders is listed and cannot be replaced by data.
- Resubmit a matching type and body with forbidden binders. Both
  dimension sorts must be checked before local spellings are erased
  for the cache comparison.
- In the [17-binding graph](../test/s4/checks.lang), change 4 to 5.
  The candidate reuses 13 types and checks 10 affected bodies,
  including one test, one contract and two proofs. Change the input
  separately to 9, 8, 7, 6 and 3. Require a failure at the test,
  contract, marked proof, ordinary proof and finite index respectively.
  Check frozen content directly and through its dependencies.
- Hold one read transaction at revision 1 while the writer commits
  revision 2. Compare all four tables with a snapshot of revision 1
  on both sides of the commit. A fresh reader sees 2. Start a second
  reader at revision 1 and delay its backup until after the commit.
  Its export must still match revision 1 in every table. Deny the
  last metadata write of another update after ten binding changes. At
  each write an independent reader must still see all of revision 2.
  Roll back and compare the four tables again after reopening.
- With committed changes in a live WAL, copy the explicit snapshot
  alone to an empty directory. Check for absent sidecars. Compare both
  directions of the row differences, including the checked library,
  all definitions, bindings, edges, pins and statuses. Repeat type,
  caller, dependent, signature and obligation queries after rename,
  commit, refusal and isolated copy. Check occupied outputs, a
  missing directory and a pre-existing sidecar.
- In disposable copies change the format, algorithm, checked bytes,
  resolved references, claims, pins, names, dependencies or schema.
  SQLite integrity must still report `ok`. The store must refuse the
  inconsistent revisions. The tests also cover unsupported residuals,
  an open fold bound, a trap, a forged receipt and the binding cap.

These checks exercise controlled interleavings on one host. They do
not measure concurrency under load, simulate power loss or prove
correctness of the C implementation or the SQLite library.

### Canonical view

`make check-roundtrip` runs [the second C driver](../test/storecases.c).
For every accepted guest it checks the source into one database,
prints the canonical view and checks that view into a new database.
Both must have identical library bytes, resolved inputs, type and
body cores, names, graph and revision digest. S4 covered 48 earlier
programs and seven S4 programs. S5 adds two. The nine S4 refusals
must give the expected diagnostic in both `check` and `update`.

This found two binding errors. Glue requires its anonymous tube
marker. A [shadowed face key](../test/s4/tube.lang) belongs to the
outer scope. The codec preserves both rules. The view carries the
declarations. The checked snapshot also preserves the role metadata.

## S2 kernel and S3 data formers

Run `make check` at the repository root. TinyCC builds the driver,
the embedded [prelude](../domain/domain.lang) and the C tests. Clang
checks the C sources with warnings as errors. `make check-sanitize`
also runs the C checks with Clang's undefined behavior sanitizer.

| Check | Coverage |
|---|---|
| [S2 guests](../test/s2/), [S3 guests](../test/s3/) and two examples | 34 existing and 14 new accepted files |
| [S2 refusals](../test/s2/refuse/expect.txt) | 112 expected diagnostics checked in both `check` and `build` |
| [S3 refusals](../test/s3/refuse/expect.txt) | 69 expected diagnostics checked in both `check` and `build` |
| Previous tests | 9 parser, 19 checker and 14 legacy refusals |
| [Word arithmetic](../test/s2/word.lang) | 5,686 calls across 15 exports |
| [Checked operations](../test/s2/checked-ops.lang) | 3,950 calls across 7 exports |
| [Cell computations](../test/s3/scalar.lang) | 1,625 calls across 4 exports |
| Wasm | Eight guest modules (nine images including `--runtime`) validated with `wasm-validate` and `wasm-objdump -x`, plus runner checks |
| [Arena, lexer and fuel](../test/resourcetool.c) | Refusal below the working budget, stable cost at eight arena offsets, lexer bounds, DAG quote and `sym` fuel caps and `finAll` specialization cost |
| [Dash gate](../test/dashtool.c) | Repository scan refusing U+2013 and U+2014 |

The guest tests cover both dimension sorts, substitution in both
orders, filling, dependent paths and transport, open Glue, a
nontrivial loop in the universe, the fibers of univalence and local
truncation. The [guide](KERNEL.md) explains the computations. The
negative cases include escaped names, wrong sorts, a false equation,
inconsistent walls and caps, a false equivalence and invalid uses of
truncation. A rejection must give the expected diagnostic. The C
driver tests check that rejected builds preserve an existing output.

### S3 observations

The original seven positive files failed on missing names in the
entry checker. One negative file could bind the name `Quot`. The
same positive files now pass and the name is protected. The
[data guide](FORMERS.md) links the examples to the observer sets
and eliminators. The checks include open variables, both duals,
two distinct marks with one reading, disagreement at one field,
two twisted finite monoids and dependent transport of an edit.
A mark observer, missing witness, false twist, unchecked step and
reuse across revisions, scopes, types or specifications all fail.

The [C tests](../test/fronttool.c) check 14 data types and 17 points
through elaboration, evaluation, quotation and conversion. Direct
tests reject raw operations, bad arities, malformed or neutral-bound
indices, invalid marks, impossible arithmetic evidence, mismatched
family parameters or result indices, and `Trunc1` `hcomp` realizations,
and check face restriction of face-valued system environments. The
arena sweep includes quotient elimination at a neutral list and
transport of an indexed context. Non-dependent `map` inference over
`GlueBranchBox` (and nested face-restricted `Glue` types) passes in
[realize tests](../test/s3/realize-context.lang).

### Scalar target

The [arithmetic oracle](../test/vectors.c) computes expected words
independently. Both the evaluator and the generated Wasm must match
those words. For example, subtraction of 2 from 1 gives 0. The
overflow of the largest word plus 1 is a compile-time refusal.
A checked addition can instead take an explicit fallback. Raw Wasm
flags and maximum resource cases have separate expected outputs.
The three comparison grids cover 11,261 calls. In the S3 grid, both
marks preserve all 28 words. Every ordered pair exercises checked
addition and division, including the fallback cases. A tree fold
reads a byte from the left leaf. The four exports occupy 195 bytes
with at most 7 locals, 5 operands, 1 control and 29 instructions.

[Scanner tests](../test/notraptool.c) exercise malformed encodings,
truncated modules, type and index errors, stack and control limits,
unreachable instructions in a branch and unsafe divisors. Writer
tests reject unsupported statements and nonzero heap use. The
scanner covers the closed scalar instruction set. It does not
certify foreign imports or arbitrary Wasm. No search or repair
replay runs as part of this gate.

## S1 record

S1 ran on 2026-12-15 on AArch64 Darwin with the [pinned kit tools](../PIN).
All timings and memory figures are observations from this host.

## S1 kit gate

The gate ran `make clean` followed by `make check`. TinyCC built
`build/domain.c`, `build/langc` and `build/fronttool`. Clang checked
the C sources with warnings treated as errors. The review and domain
regressions passed.

| Check | Observed |
|---|---|
| Sample checks | 10 accepted, 0 failed |
| Expected refusals | 9 parser, 19 checker |
| Evaluations and lowering | 32 evaluations, 10 lowered |
| Wasm | 13 valid modules |
| Evaluator versus Wasm | 813 cases, 0 mismatches |
| Gate | 0 failures |

Matching overflow traps counted as agreement at S1. The kit lexer
refused the Errand interval source at `@` (`LEX_CHAR`) before checking
any cubical law. These observations describe the seed.
The [host report](../probe/CAPABILITY.md) records the separate TinyCC
build, 64-bit arithmetic, memory limits and Wasm measurements.

## Rust comparison fixture

The original six-candidate runner was not located. S1 independently
checked the six supplied comparisons with the existing driver. See
[fixture provenance](../test/fixtures/m1/README.md) for the exact
inputs, changes and digests. No sibling repository was modified.

Use a disposable `rust-llbc-graph` checkout at
`d060dd39b6a63d1069eb986d1e1945f192097b35`. For each operator,
start with a fresh copy of the planted source and replace only the
comparison in `bounded`. From the disposable checkout use the following
command. Substitute the Errand compiler for LANGC, Charon for CHARON,
the candidate path for SOURCE and the unchanged `counter.lang` for LAW.

```text
LANGC run theory/prove.lang rust LANGC CHARON counter SOURCE LAW
```

The fixture check used the installed Errand compiler with SHA-256
`d5efcc6c297462eeb50f0363b5b4957f225513e10c76c098cd0b70d20dcb631f`.
The driver ran Charon 0.1.225 on nightly-2026-06-01 with Rust 2021
and overflow checks on. Each invocation extracted fresh LLBC, rebuilt
the graph and checked the same claims against the candidate. MAX
stands for 4294967295. The law requires the row `5, 8, MAX`.

| Operator | (4, 8) | (9, 8) | (MAX, MAX) | Result at lawBounded |
|---|---|---|---|---|
| `<` | 5 | 8 | MAX | Accepted |
| `<=` | 5 | 8 | panic | PATH_END |
| `>` | 8 | 10 | MAX | PATH_END |
| `>=` | 8 | 10 | panic | PATH_END |
| `==` | 8 | 8 | panic | PATH_END |
| `!=` | 5 | 10 | MAX | PATH_END |

The passing check typed all 414 definitions and exited 0. Each
refusal exited 1 with the named endpoint diagnostic. The largest
sampled process tree used 253.4 MiB. Errand reports `counts.laws = 0`
because that counter tracks `law def` declarations. Here `lawBounded`
is an ordinary definition with an outer `Path`, checked when its
body is typed.

This evidence covers the three inputs in the supported LLBC fragment.
It relies on the extractor, graph builder, interpreter and checker.
S1 supplied the operator and site. [S6](#s6-rust-search-and-replay)
later found the site, emitted and applied the diff and replayed the search.
The planted case is excluded from benchmark scores.

S1 also located the Lean source, compiled fixture and oracle in
`lean4-olean-graph` at `f60c9986cb2735803b620c53e749f3d2fc58b596`.
No Lean check ran in this slice.

## Interval

The [interval probes](../probe/CAPABILITY.md#11-ruled-interval-and-the-errand-boundary)
exercise endpoints, meet, join, filling, reversal of directed pairs,
mixed substitution and composition. The separate Errand checkout
at `4c93b48` checked open equality observations and explicit `hcomp`
fillings using De Morgan `~i` faces. Its internal `transp` and `Glue`
rules also depend on `ival_neg`. It accepted `p @ ~i` and refused the
separate sort `D`. Its surface syntax differs from Vigil's `hcom`. A
spelling refusal alone cannot show that filling is absent.

Vigil `2bf102b` checked the two sorts, a bundled lattice law, explicit
inverse and composition squares, and directed reversal. Substitution
under both orders of equality and directed binders passed. The negative
controls caught a wrong dimension sort, a bad cap, an unbound dimension
name and a false lattice equation. S2 checks the observations in
repair-lang. The new controls also use bound dimensions after their
scope closes and try to reverse an equality position.

## SQLite

TinyCC built the SQLite 3.54.1 amalgamation. Two connections on one
thread observed the following sequence.

| Point in the transaction | Writer | Reader |
|---|---|---|
| After one update | 2,1 | 1,1 |
| Before commit | 2,2 | 1,1 |
| After commit | not queried (committed 2,2) | 1,1 in the open read transaction |
| New read after commit | not queried (committed 2,2) | 2,2 |
| Later partial update and rollback | 3,2 before rollback (not queried after; reopened file is 2,2) | 2,2 before and after rollback |

With a 4152-byte live write-ahead log, a copy of the main file alone
passed the integrity check but reopened at 1,1. A completed backup
closed in DELETE journal mode opened at 2,2 without sidecars. A second
SQLite reader confirmed 2,2 from a copy of that snapshot alone.
The [store probe](../probe/CAPABILITY.md#12-sqlite-and-portable-snapshots)
covers this interleaving and rollback. S4 adds the checked updates
above. The S1 probe did not exercise them.

## S0 gate history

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

S0 recorded the following SHA-256 digests and line counts for the
design text after its headers.

| File | First verbatim line | Lines | SHA-256 |
|---|---|---|---|
| [DESIGN.md](../design/DESIGN.md) | 14 | 132 | `4df7b3e779e78b5c46bc03c25c06e7fd91c04c33ff9be0c9d7d870ea589feae0` |
| [ADOPTION.md](../design/ADOPTION.md) | 10 | 32 | `1cf3a17a0d731a44cedd4a8b39b3a0156811153c9d5480b84ed07d902a37677a` |

The verbatim part of ADOPTION.md differs from the saved request in one
character: U+2013 at line 24 is now U+002D.

The S1 changes leave both design files untouched.
