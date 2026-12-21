/* The operator issues the grants. The service can only redeem them. */
#ifndef REPAIR_HTTP_LEDGER_H
#define REPAIR_HTTP_LEDGER_H

#include <sqlite3.h>
#include "store/hash.h"

typedef struct { StoreHash digest; } RequestKey;
typedef struct { StoreHash digest; } Receipt;
typedef enum { PREVIEW, FIXTURE, PREPAID } Mode;
typedef struct { sqlite3 *db; Mode mode; int broken; } Ledger;
typedef enum { INVALID_RECEIPT, ALREADY_USED, RESERVED, LEDGER_ERROR } Admission;

int ledger_open(Ledger *ledger, const char *path);
int ledger_close(Ledger *ledger);
const char *mode_name(Mode mode);
Admission reserve(Ledger *ledger, const Receipt *receipt, const RequestKey *key);
int finish_report(Ledger *ledger, int complete);

#endif
