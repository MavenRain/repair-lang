# Check inline repair-lang source

Run `make build`, then configure a client to start this checkout's
`build/langc` with the single argument `mcp`. TinyCC builds the server
into the compiler. It reads one request at a time. It accepts source
text only. No tool takes a path, runs a guest, writes to the store,
starts a search or issues evidence.

The [registry record](../server.json) describes manual installation
from source. Its version `1` matches `initialize`. The
[registry schema](https://static.modelcontextprotocol.io/schemas/2025-12-11/server.schema.json)
and [manual installation rules](https://github.com/modelcontextprotocol/registry/blob/main/docs/reference/server-json/official-registry-requirements.md)
allow a setup page in `websiteUrl`. The publisher metadata describes
the root-relative command, source limit and tool list. No package,
release tag, remote transport or registration is claimed. Publishing
would require the owner's authorization and proof of namespace control.

All three tools are free. The separate [HTTP service](HTTP.md) offers
one compiler operation over loopback. It cannot accept MCP requests.

## Connect

This is a local subset of the
[MCP 2025-11-25 lifecycle](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle)
using [stdio](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)
and [JSON-RPC 2.0](https://www.jsonrpc.org/specification).
Write one UTF-8 JSON object per line. Finish each message with LF.
The server flushes a single reply for each request. Notifications
have no ID and receive no reply. Close stdin to finish.

1. Send `initialize` with a string protocol version, a capabilities
   object and client information with a name and version. The server
   offers `2025-11-25` and the tools capability. If the client cannot
   use that version, close the connection.
2. Send `notifications/initialized`. Repeat initialization is an error.
3. Use `tools/list` for all three schemas in one response, with no cursor.
   Use `tools/call` for an operation. `ping` returns an empty object
   throughout the session. No other capabilities are advertised.

For example, send the first line, check the negotiated version, then
send the remaining lines.

```jsonl
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"example","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"check_json","arguments":{"source":"def word : Nat := 7\n"}}}
{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"fmt","arguments":{"source":"def word : Nat := 007\n"}}}
```

## Read a tool response

Each [tool](https://modelcontextprotocol.io/specification/2025-11-25/server/tools)
has one required string argument, `source`. No extra tool argument
is accepted. The server returns one text item in `result.content`.
Its text includes the compiler's newline when present. Inline source
has the diagnostic label `input`. Each call starts a fresh checker.

| Name | On success | On compiler refusal |
|---|---|---|
| `check` | `ok` | Plain diagnostic |
| `check_json` | [Checker report](../SPEC.md#compiler-interface-and-adoption-r9) | Report with counts and a fix hint |
| `fmt` | Canonical source | Plain diagnostic, no formatted source |

`result.isError` is true for a compiler refusal. In the example,
request 3 has one parsed definition, one typed definition and zero
laws. Request 4 returns the following reply.

```json
{"jsonrpc":"2.0","id":4,"result":{"content":[{"type":"text","text":"def word : Nat := 7\u000a"}],"isError":false}}
```

A checked path proves its declared endpoints. An open specification
still needs its own evidence. Neither the server nor the report
assigns store roles or upgrades a checked example to a general law.

## Errors and limits

Use a fresh plain decimal integer (without `.` or `e`/`E` exponent)
or string ID. The server echoes it without a floating-point conversion.
The client owns ID uniqueness. A batch, a wrong envelope, a null,
fractional, exponent-form or other non-integer/non-string ID, or a call
out of sequence gets `-32600` (echoing a valid request ID when present,
or `null` otherwise). A valid request for an unknown method gets
`-32601` after initialization. Invalid parameters and unknown tools get
`-32602`. A server buffer failure gets `-32603`.

The request limit is 8 MiB before LF, including any CR. The reader
allows 2048 JSON values including the root and depth 32 with root at
one. It rejects duplicate decoded keys, invalid UTF-8, unpaired
surrogates, malformed or incomplete frames and excess input with
`-32700` and null ID. It drains a long line and resumes at the
next one. A final nonempty frame missing LF also fails. The separate
guest limit is 1 MiB of decoded bytes. An oversized guest in a valid
frame produces a tool error. Session exit is 0 on normal EOF and 2
on transport or initial allocation failure.

`make check-s15` drives the stdio command, decodes replies with
SQLite and compares all three tools with the direct driver on
accepted and refused inputs. `make check-s15-sanitize` repeats
the checks with Clang's undefined-behavior sanitizer.
