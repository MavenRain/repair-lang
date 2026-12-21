-- Empty, private operator ledger. Never run this on a definition store.
-- A trusted issuer sets the profile once and inserts only settled grants.
CREATE TABLE profile (
  singleton INTEGER PRIMARY KEY CHECK (singleton = 1),
  mode TEXT NOT NULL CHECK (mode IN ('fixture', 'prepaid'))
) STRICT;

CREATE TABLE receipt (
  receipt_hash TEXT PRIMARY KEY CHECK (
    length(receipt_hash) = 71 AND octet_length(receipt_hash) = 71 AND
    substr(receipt_hash, 1, 7) = 'sha256:' AND
    NOT (substr(receipt_hash, 8) GLOB '*[^0-9a-f]*')
  ),
  operation TEXT NOT NULL,
  currency TEXT NOT NULL,
  cents INTEGER NOT NULL CHECK (cents > 0),
  valid_until INTEGER NOT NULL,
  request_hash TEXT UNIQUE CHECK (
    length(request_hash) = 71 AND octet_length(request_hash) = 71 AND
    substr(request_hash, 1, 7) = 'sha256:' AND
    NOT (substr(request_hash, 8) GLOB '*[^0-9a-f]*')
  )
) STRICT;
