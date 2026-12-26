/* Slice-3 governance operations above W1/W2:
 *   - ac_stale_gate         (REQ-STALE-01, ADR-010)
 *   - ac_catch_up           (per-link replay + final witnessed checkpoint + stale gate)
 *   - ac_declare_class_dead (REQ-LIFE-01, ADR-011: tightening + exact tier health check)
 *   - ac_label_declare      (REQ-EVD-02 / REQ-EVD-03 / ADR-017: T2-gated, device-derived assumptions)
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#ifndef AC_CATCHUP_H
#define AC_CATCHUP_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

/* REQ-STALE-01: returns 1 iff authority catch-up may proceed.
 * Clock only restricts: untrusted RTC makes staleness unmeasurable (never grants authority). */
int ac_stale_gate(int ends_at_witnessed_checkpoint,
                  uint64_t age_seconds,
                  uint64_t window_seconds,
                  int rtc_trusted,
                  int pres_asserted);

/* Atomic multi-link catch-up: operates on a local working copy of *ctx and commits only if every
 * link verifies under the policy in force AT THAT LINK, the final state ends at a verified >=2-log
 * witnessed receipt (when WIT exists), and ac_stale_gate passes. */
ac_status_t ac_catch_up(ac_ctx_t *ctx,
                        const ac_bundle_t *chain,
                        size_t n_links,
                        const ac_receipt_t *final_rcpt,
                        size_t n_final_rcpt,
                        uint64_t age_seconds,
                        uint64_t window_seconds,
                        int rtc_trusted,
                        int pres_asserted,
                        const ac_sig_ops_t *sig_ops,
                        const ac_sig_ops_t *log_sig_ops,
                        void *ops_ctx);

/* REQ-LIFE-01: retire every atom in `dead_mask` (tightening-only projection across tiers 1..3).
 * Refuses with AC_E_NOCLASS (ctx unchanged) if T1_OPERATE would fall outside [Lo, U] under the
 * remaining live atoms. Requires T1 evidence. */
ac_status_t ac_declare_class_dead(ac_ctx_t *ctx,
                                  uint8_t dead_mask,
                                  uint8_t evidence,
                                  uint32_t *out_labels_dead_mask);

/* T2-gated label declaration descriptor (device derives bits 0..15 from alg_id, ignoring any
 * caller-supplied bits 0..15 per REQ-EVD-02 / ADR-002). */
typedef struct {
    uint8_t  kinds[8];
    uint16_t alg_id[8];
    uint32_t declared_labels[8];
    uint8_t  present;
    uint32_t out_labels[8];
} ac_label_decl_t;

/* Authorises under ctx->action_tier[AC_ACT_INSTALL_TABLE] (T2), derives assumption bits 0..15
 * strictly from ac_provider_v2_assumption(alg_id), enforces non-zero group bits (16..23) on every
 * present SIG atom, and rejects duplicate keys (REQ-EVD-03). */
ac_status_t ac_label_declare(const ac_ctx_t *ctx,
                             uint8_t evidence,
                             ac_label_decl_t *decl);

#endif
