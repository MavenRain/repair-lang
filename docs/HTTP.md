# Check one guest over HTTP

Use this local service when a client needs a checked JSON report
over HTTP. The price is **USD 0.01 per complete report**. This
includes the diagnostic for a refused guest. The [CLI](../SKILL.md)
and [stdio tools](MCP.md) stay free. For private source, prefer
the local CLI.

Five [local measurements](VALIDATION.md#price-measurement) took
0.05 to 0.38 seconds each, including startup. This operation checks
one bounded guest. It does no search and generates no execution
proof. That is why the offer uses the low end of the proposed range.
These times give no estimate of hosting costs or demand.

There is no public endpoint, active issuer or live payment rail.
Do not send funds. GitHub Sponsors supports the project and grants
no service credit.

## Get the offer

From the repository root, use TinyCC and SQLite as in [PIN](../PIN).
Run each command separately.

```text
make build/repair-http
build/repair-http 8080 1
```

The first stdout line gives the bound port and mode. A port of
`0` selects an available port. The second argument limits accepted
connections to a number from 1 through 1024. With no ledger the
service runs in `preview`. Send this request to the printed port.
Use CRLF between header lines and send exactly the declared bytes,
without a newline after the body.

```http
POST /v1/check HTTP/1.1
Host: 127.0.0.1:8080
Content-Type: application/json
Content-Length: 34

{"source":"def word : Nat := 7\n"}
```

The server returns HTTP 402 with this JSON body.

```json
{"error":"payment_required","offer":{"operation":"check_json","method":"POST","path":"/v1/check","currency":"USD","amount":"0.01","unit":"report","includes_refusals":true,"scheme":"prepaid-receipt-v1","mode":"preview"}}
```

See the [OpenAPI contract](../openapi.json). The request takes
one UTF-8 string called `source`. Each call starts a fresh checker.
No path, execution, search, proof issuance or store operation is
available. The compiler checks the program through scalar module
validation. A path covers only its stated endpoints. An example
covers its inputs. The report cannot settle an external obligation.

| HTTP status | Meaning | Receipt use |
|---|---|---|
| 200 | The guest passed. Read the [report](../SPEC.md#checker-report). | One |
| 422 | The guest failed. Earlier declarations and laws may have passed. | One |
| 402 | No receipt or an invalid one. The response includes the offer. | None |
| 409 | The eligible receipt or its request key has already been used. | No second use |
| 400, 404, 405, 408, 413, 415 | Request, path, method, deadline, size or media error. | None |
| 503 | A complete report or the ledger was unavailable. | No new report released |

## Who can authorize a use

[HTTP 402](https://www.rfc-editor.org/rfc/rfc9110#section-15.5.3)
reserves the status code. This application defines its JSON offer
and prepaid receipt protocol. It does not implement
[x402 v2](https://github.com/x402-foundation/x402/blob/main/specs/transports-v2/http.md).
There is no verified settlement network, asset, facilitator or payee
to put in a payment challenge. Do not infer those from a sponsor.

An operator can pass an existing private SQLite ledger as the third
argument. The [schema](receipts.sql) creates empty tables. Keep the
ledger and its journal in a private directory outside the checkout,
with no group or other access to the file. Never use a definition
store. Only a trusted operator may create, supply or update grants.
The service opens a regular file owned by its user, without creating
one. It requires an operator profile with singleton 1. Use `fixture`
for synthetic grants. Reserve `prepaid` for independently confirmed
purchases. The caller cannot change that choice.

A trusted issuer would confirm one payment, issue one random 32-byte
receipt and insert its digest once. The issuer must ensure uniqueness
per purchase and protect delivery. There is no issuer in this checkout.
Each row names `check_json`, `USD`, integer cents `1`, a UTC expiry in
whole Unix seconds and an initially null request hash. Digests use
`sha256:` followed by 64 lowercase hex digits. Hash the ASCII hex
string as sent, without whitespace or LF.

1. Choose a random 16-byte key for the intended use. Send its 32
   lowercase hex digits in `Idempotency-Key`. The key is optional
   for a quote and required with a receipt.
2. Present the 64 lowercase hex digits in `Repair-Receipt`. Treat
   this as a bearer secret. Keep the same key and receipt on retries.
   Avoid command histories, process arguments and access logs.
3. The server takes a writer lock, checks the scoped row and expiry,
   and reserves the unique key digest before checking. A missing,
   malformed or ineligible receipt cannot authorize a compiler call.
   Expiry is checked at admission. The first valid use chooses the source.
4. A complete report commits the redemption before transmission.
   Incomplete counts, host memory or I/O failure and ledger errors
   withhold the report. A retry before expiry returns 409 after a commit, even
   after restart or with changed source. An expired receipt gives 402.
   The service retains no report to resend. A lost reply can leave
   a committed use. Reconcile with the issuer before
   obtaining any replacement.

Use the same trusted ledger for every worker. Restoring a stale copy
or minting two receipts for one purchase defeats the one-use guarantee.
The service trusts the ledger schema, issuer, SQLite durability, system
time, compiler and local OS. A token provided by a caller is never
proof of payment on its own.

## Usage and limits

The service prints one aggregate `repair-usage-v1` JSON line on normal
completion. A stopped process may leave no report. Measure each
invocation separately. Keep preview and fixture runs out of live totals.

- `requests` counts accepted connections, including malformed requests.
  Its disjoint outcomes are `bad_requests`, `unpaid`, `invalid_receipts`,
  `conflicts`, `accepted`, `refused` and `unavailable`.
- For well-formed calls, `first_keys` and `repeat_keys` count first and
  subsequent sightings of a key within this process. A quote and its
  paid retry can share a key. `unkeyed` quotes cannot be deduplicated.
  Only the ledger detects prior redemptions across restarts.
- `redemptions` counts committed accepted and refused reports.
  `write_failures` overlaps the outcomes. A successful write cannot
  establish client receipt.
- `live_requests` and `live_redemptions` are null outside the operator's
  prepaid mode. The latter counts uses of previously issued credit.
  `settlements` is always null. There is no payment event feed,
  revenue measurement or identification of unique agents.

Only digests need to persist for replay protection. No event log holds
source, diagnostics, client addresses, keys or receipts. The server
uses plaintext loopback and accepts only its numeric IPv4 authority.
Do not expose it through a proxy or use it on an untrusted host.
Allow one request per connection, a 60 second idle window, 10 seconds
each to read and write, 8192 header bytes, 8 MiB of JSON and 1 MiB of
decoded source. Send plain ASCII headers, one Content-Length and
`application/json` with no parameters. The endpoint rejects Origin,
Expect, Upgrade and transfer or content encoding. See the
[compiler limits](KERNEL.md#the-wasm-boundary) and [measurements](VALIDATION.md).
