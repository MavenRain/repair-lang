/* Run the same private controls separately with each matching verifier.
   Each test reads one proof and cannot fall back to the other backend. */
#ifndef TEST_EXECUTION_CHECKED_H
#define TEST_EXECUTION_CHECKED_H
#include "proof/trace.h"
#ifdef S9_LIGERO
#include "ligero/private.h"
#define TEST_PIN "ligero.pin"
#define TEST_PROOF "ligero.proof"
#define TEST_NAME "Ligero"
#define checked_execution ligero_verify
static int checked_replay(Trace *t, const char *dir) {
  return replay_record(t, SHA2_512, dir) && ligero_record(t, dir, 1);
}
#else
#define TEST_PIN "pin"
#define TEST_PROOF "proof"
#define TEST_NAME "STARK"
#define checked_execution verify_execution
static int checked_replay(Trace *t, const char *dir) {
  return replay_record(t, SHA2_512, dir);
}
#endif
#endif
