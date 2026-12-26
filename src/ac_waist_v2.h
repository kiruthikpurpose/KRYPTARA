/* Opt-in Waist v2 hardened step (ADR-042).
 * Keeps src/ac_waist.h, src/waist-v1.abi, and tests/vectors/waist-v1.txt completely untouched.
 * Folds three W2 protections directly into the step function:
 *   1. ac_msg_unused_fields_zero (no malleable unused fields in chain hashes)
 *   2. ac_live_evidence_mask     (no absent, retired, or kind-0 atoms in evidence, incl. HALT)
 *   3. ac_tier_health_mask       (RETIRE_SLOT must preserve T1_OPERATE's exact [Lo, U] interval) */
#ifndef AC_WAIST_V2_H
#define AC_WAIST_V2_H
#include <stddef.h>
#include <stdint.h>
#include "ac_waist.h"

#define AC_WAIST_V2_VERSION 2u

ac_status_t ac_step_v2(ac_ctx_t *ctx, const ac_msg_t *in, ac_effects_t *out, size_t *needed);

#endif
