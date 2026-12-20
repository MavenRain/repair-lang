# Checked definitions in SQLite

Use this checkout's TinyCC-built `build/langc`. The host needs
`sqlite3.h` and `-lsqlite3`. The guest has no database or file
effects. Errand owns external tools and orchestration.

## Try it

Start with unused paths under `build`. These commands check a graph
with two independent observations of one word, a test, a contract,
proofs, an open claim and three pins.

```text
make build
build/langc --db build/demo.db update test/s4/checks.lang test checkTest contract checkContract open pending law fixedClaim harness testHarness grammar grammarData
build/langc --db build/demo.db query type boundedIndex
build/langc --db build/demo.db query callers inputValue
build/langc --db build/demo.db query dependents inputValue
build/langc --db build/demo.db rename inputValue newInput
build/langc --db build/demo.db query signature "Fin newInput"
build/langc --db build/demo.db query obligations open
build/langc --db build/demo.db query pins
build/langc --db build/demo.db snapshot build/revision.db
build/langc --db build/revision.db verify
```

For a second update, put this declaration in a new guest file and
pass its path to `update`.

```text
def newInput : Nat := 5
```

This advances the content revision from 1 to 2. In the
[example](../test/s4/checks.lang), 9 fails `checkTest`, 8 fails
`checkContract`, 7 fails `checkProof` and 6 fails `ordinaryProof`.
Each refusal keeps revision 2 intact. At 3 even the literal in
`boundedIndex` falls outside its type. Values in this example exercise
the store. The harness and list of finite indices are sample pin
targets. No external adapter, grammar miner or repair search runs.

## Commands

After `--db FILE`, choose one operation.

| Operation | Result |
|---|---|
| `update FILE [ROLE NAME ...]` | Add declarations and replace named definitions in one write transaction. Print the revision and candidate check counts. |
| `rename OLD NEW` | Change one name row. Check the identifier, the closed namespace and the unique index. No caller lookup. |
| `query hash NAME` | Print the tagged content hash. |
| `query type KEY` | Print the declared type and its signature digest. |
| `query callers KEY` | Return direct callers, including type references. |
| `query dependents KEY` | Return every direct and transitive caller once per name. |
| `query signature ARG` | Find definitions with the same checked type encoding. Supply a name, a definition or signature digest, or a type expression. |
| `query obligations open\|passed\|all` | List status, kind, binding and content hash. |
| `query pins` | List pin kind, binding and digest. |
| `query revision` | Print the committed content revision. |
| `query view` | Reconstruct guest declarations with fresh local names. |
| `verify` | Check all stored terms, edges, pins, statuses and the revision digest. |
| `snapshot NEWFILE` | Publish a complete, closed SQLite file at a new path. |

A key is a name or a definition digest. Results use declaration order
and tab-separated columns. A signature matches the checked core type,
including its universe and referenced hashes. A name selects the
type of that definition. Parenthesize a type alias to query the alias
itself. A valid signature with no matches produces no rows.

The view uses the same canonical printer as
[`build/langc fmt FILE`](../SPEC.md#canonical-source). It omits
revision metadata, role assignments and frozen pins. Use a snapshot
for those. Large store views may need splitting at declaration
boundaries. Standalone formatting requires both the original and
its rechecked output to fit in one source file. The [checker report](../SPEC.md#checker-report) counts path proofs by
the same `Path`/`PathP` codomain criterion as the store, except that
store admission and marked laws keep the 320-binder unfolded telescope
limit (`SCOPE_LIMIT`) while the file report unfolds wider aliased
ordinary definitions in a separate reporting arena. A file report has
no open-role ledger.

## What an update checks

The writer takes `BEGIN IMMEDIATE` before loading the active graph.
A new store starts with no program definitions. Each later writer
checks the old graph with the embedded prelude and compares the
results with the stored bytes. Existing declarations retain their
slots. New declarations follow them in file order. An update can
refer to earlier bindings only. Two replacements of the same name
are an error. There is no deletion or automatic reordering.

Names can alias one content hash. Replacing a definition moves all
of its aliases. Incompatible replacements of the same hash in one
update fail. Renaming one alias has no effect on the other aliases,
the content revision or any caller. The time for a rename depends on
the name index and the fixed prelude, independently of caller count.

The checker distinguishes edges from types and bodies. It traverses
the old graph in order and marks the full closure of changes. A
resolved input with the same references can reuse its verified core
at the same slot. A change in a type dependency invalidates the
type. An unchanged type can still check a new body. All affected
bodies, including ordinary proofs, go through the checker. Every
scalar export goes through lowering, Wasm emission and byte
certification. A second image checks room for maximum export names.

| Update role | Rule |
|---|---|
| `test`, `contract` | A closed `Flag` must compute to `flagYes`. The two roles have distinct diagnostics. |
| `open` | Track a `Specification l` as an unresolved claim. No evidence is inferred. |
| `law` | Pin a checked proof ending in `Path` or `PathP`, including a proof under function binders. |
| `harness`, `grammar` | Pin the named checked definition by hash, including its resolved dependencies. |

Use the roles when freezing inputs. A pin follows the content, even
after a rename. An update cannot remove or replace a pin or change
an obligation's role. All checked paths have proof status whether or
not explicitly pinned. Replacing a proof by data is refused.
These checks give no evidence about unconnected source or tools.

The candidate report counts reused types, checked bodies and the
affected tests, contracts and proofs. Open-time validation and the
independent readback are outside those counts. Before commit, a
fresh checker reads the SQL rows without the candidate cache and
must reconstruct the same graph within its own bounds. On failure
the writer rolls back. Each reader holds a single read transaction.
Only the active revision is stored. Keep snapshots for history.

## Store format 1

The [encoder](../src/store/terms.c) and [schema](../src/store/database.c)
define the bytes. Integers are unsigned, big-endian and fixed-width.
Sizes, arities, groups and indices use four bytes. Word labels and
universe levels use eight. A hash is exactly 71 ASCII bytes, the
prefix `sha256:` followed by 64 lowercase hexadecimal digits.

Each SHA-256 input begins with the indicated ASCII domain string
and one zero byte. The kernel digest, when present, comes next as
71 bytes. Each following part has a four-byte length followed by
exactly that many bytes. The domain strings are distinct.

| Domain | Kernel digest | Parts in order |
|---|---|---|
| `repair/library-def/1` | Absent | One part containing level, law flag, checked type and body |
| `repair/library/1` | Absent | The ordered checked library and family table |
| `repair/type/1` | Present | Level followed by checked type, in one part |
| `repair/definition/1` | Present | Level with checked type, checked body, resolved type, resolved body |
| `repair/revision/1` | Present | One part containing revision, binding count and ordered records of definition hash, law flag, role, proof flag and pin kind |

- `meta` holds the format, algorithm, positive revision, checked
  library, library digest and revision digest. The library includes
  the reserved definitions and the closed family telescopes,
  constructor fields, indices, boundaries and private input flags.
- `objects` stores one row per active definition hash. It contains
  the signature digest and all four definition parts. Neither source
  text nor host pointers are replayed. Comments, positions and
  ordinary binder spellings do not enter the hash. Binder groups,
  explicit annotations and proof terms survive. This is a structural
  identity. It makes no claim that all convertible terms hash alike.
- `names` binds a unique name and declaration slot to a hash and
  records roles, checked proof status and the exact pin, if any.
  `edges` relates caller and callee hashes. The mask is 1 for the
  type, 2 for the body and 3 for both.
- The resolved tree has a one-byte tag per node. A local stores
  its de Bruijn index, a program reference its digest, and a closed
  symbol its one-byte length and spelling. An abstraction records
  group size, annotation presence, optional annotation and body.
  A system is a sequence of tagged branches terminated by zero.
  Face keys are checked outside the tube. The anonymous Glue binder
  has a separate tag. A branch cannot capture that dimension. `Sigma`
  and `*` share one resolved tag and canonical printed form
  `(x : A) * B`, while prefix `meet`/`join` on `I` and infix `/\`/`\/`
  retain distinct resolved-term spellings to keep format 1 encodings
  and hashes unchanged.
- The checked core uses zero for an absent child and one plus
  `CoreKind` for a node. A global then carries the referenced hash.
  Other nodes carry index, word, operation byte, instance, field,
  group, both children and a counted argument vector. This keeps
  path endpoints, sort distinctions, implicit evidence and operation
  instances. The order of `CoreKind` and `Op` in [core.h](../src/front/core.h)
  is part of this format. A change to the wire rules requires a new
  format. The loader refuses incompatible formats and libraries.

S5 adds checked declarations to the closed library. Its digest changes.
The wire format stays at 1. The host checks the embedded prelude with
an empty guest and compares both the digest and the entire encoded
library before decoding stored terms. This includes verification,
queries, updates and snapshot export. Rename checks the same header
without reading objects or edges. Writers check it before enabling
WAL on an existing store and repeat the check under the lock.
A mismatched library gives `STORE_DOMAIN`. Open older files with
their matching checker. Recheck source and any pins in a new store
to use the new library. No old proof or status carries over.

The content hash stays SHA-256. The S8 and S9 proofs use SHA-512
in separate domains. Neither changes a stored identity. An independent
trusted digest is needed to authenticate a file from another party.

## Bounds and copying

The [kernel limits](KERNEL.md#the-wasm-boundary) still apply. The store
allows 512 program bindings and 255 bytes per identifier. It caps
term depth at 384, scope at 512, one encoded part at 8 MiB, the
encoded graph at 32 MiB and the main database at 128 MiB. SQLite
uses a progress callback with a budget of 100,000 callbacks per
connection at 1,000 virtual machine instructions per callback. The
checker has a 1 GiB arena. A cold readback or snapshot check can use
a second such arena. The compatibility check releases its separate
128 MiB arena before guest loading. No guest instruction performs I/O.

The live store uses WAL. A main-file copy can miss a commit even
when SQLite reports integrity `ok`. The [exporter](../src/store/snapshot.c)
uses the backup API inside the read transaction, switches the
private copy to DELETE mode, closes it and clears private scratch
files. It verifies the file alone, including all bindings, before
linking it into place. Use a directory supporting hard links. An
existing output, destination sidecar or failed check prevents
publication. Copy only a completed snapshot.

Exit 0 means success. Exit 1 reports a compiler, obligation or
store-content refusal with a check code and the definition when
applicable. Exit 2 reports usage or an outside failure, such as an
unreadable file, SQLite error or occupied destination. The checker
does not turn these into a passed proof or an open claim.
