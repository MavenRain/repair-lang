#ifndef REPAIR_M5_EXPERIMENT_H
#define REPAIR_M5_EXPERIMENT_H

#include "m5/walk.h"

typedef enum { SEED, MINED, COMBINED } Arm;
typedef struct { unsigned support[ORDERS]; } Rules;
typedef struct { Proposal edit; unsigned votes; } Choice;
typedef struct { Choice ranked[MAX_EDITS]; unsigned count; } Choices;

M5Status enumerate(Arm, const Rules *, const Readback *, Choices *);
M5Status patch_for(M1Bytes, const Readback *, Proposal, Report *);
M5Status experiment(const char *, const char *, char **, Report *);

#endif
