/* Slice-2 / Slice-3 W2 evidence-boundary and RFC 9162 receipt verifier (ADR-042, Proposed).
 * Sits cleanly ABOVE the draft waist v1 kernel (src/ac_step.c) without modifying src/waist-v1.abi
 * or tests/vectors/waist-v1.txt. Pure C99: no I/O, no heap allocation, no mutable globals, no
 * recursion.
 *
 * Closes four defense-in-depth gaps identified in the adversarial audit of draft waist v1:
 *   1. Non-canonical unused message fields are rejected before entering the hash chain.
 *   2. Retired, absent, or kind-0 atoms can NEVER be accepted as evidence (even for HALT).
 *   3. RETIRE_SLOT verifies exact post-retirement interval liveness and satisfiability against the
 *      tier's real fault classes (not merely popcount(key_present) >= t + s + 1).
 *   4. Evidence sets are constructed exclusively from provider-verified signatures bound to
 *      SHA-256(pk) == ctx->key[slot] and canonical TBS bytes, plus >= 2 independent-operator
 *      logs with verified RFC 9162 Merkle inclusion proofs when a WIT atom is configured and
 *      presence is absent. */
#ifndef AC_EVIDENCE_H
#define AC_EVIDENCE_H
#include <stddef.h>
#include <stdint.h>
#include "ac_waist.h"

#define AC_TX_CANON_LEN     70u
#define AC_CKPT_CANON_LEN   56u
#define AC_MERKLE_MAX_PATH  64u
#define AC_MIN_INDEP_LOGS   2u
#define AC_MAX_RECEIPTS     8u

/* W2 signature verification provider callback (verify-only). Return 0 iff valid. */
typedef struct {
    uint16_t alg_id;
    uint32_t assumption_labels;
    int (*verify)(void *ops_ctx,
                  const uint8_t *pk, size_t pk_len,
                  const uint8_t *msg, size_t msg_len,
                  const uint8_t *sig, size_t sig_len);
} ac_sig_ops_t;

typedef struct {
    uint8_t        atom;
    const uint8_t *pk;
    size_t         pk_len;
    const uint8_t *sig;
    size_t         sig_len;
} ac_evd_item_t;

/* Canonical checkpoint bytes bound to log signature:
 *   "AC1_CKPT" (8) || be32(log_id) || be32(operator_id) || be64(tree_size) || root_hash (32) */
typedef struct {
    uint32_t       log_id;
    uint32_t       operator_id;
    uint64_t       leaf_index;
    uint64_t       tree_size;
    uint8_t        root_hash[32];
    uint8_t        path_len;
    const uint8_t (*path)[32];
    const uint8_t *checkpoint;
    size_t         checkpoint_len;
    const uint8_t *log_pk;
    size_t         log_pk_len;
    const uint8_t *log_sig;
    size_t         log_sig_len;
} ac_receipt_t;

typedef struct {
    ac_msg_t             msg;
    uint8_t              pres_asserted; /* 1 iff locked stage physically sampled presence */
    uint8_t              n_evd;
    const ac_evd_item_t *evd;
    uint8_t              n_rcpt;
    const ac_receipt_t  *rcpt;
} ac_bundle_t;

/* Exact bitmask of atoms that exist AND currently hold verifiable evidence capability:
 *   present & (PRES | WIT | (SIG & key_present)). */
uint8_t ac_live_evidence_mask(const ac_ctx_t *ctx);

/* Canonical AC1 transition serialization (identical to ac_step.c serialise_tx). */
void ac_canonical_tx_bytes(uint8_t out[AC_TX_CANON_LEN], const ac_msg_t *m);

/* Returns 1 iff all fields unused by m->kind / m->action are identically zero. */
int ac_msg_unused_fields_zero(const ac_msg_t *m);

/* Canonical checkpoint framing helper (for tests and log bridges). */
void ac_encode_checkpoint(uint8_t out[AC_CKPT_CANON_LEN],
                          uint32_t log_id, uint32_t operator_id,
                          uint64_t tree_size, const uint8_t root_hash[32]);

/* Bitmask of tiers (bit t for t in 0..AC_TIER_N-1) that remain valid under `live_mask`:
 *   tier 0 (HALT): at least one live SIG or PRES atom exists in `live_mask`.
 *   tiers 1..3:    projected table lies in [Lo, U] computed with absent = ~live_mask and
 *                  expo = WIT(live_mask) | ~live_mask (and Lo <= U). */
uint8_t ac_tier_health_mask(const ac_ctx_t *ctx, uint8_t live_mask);

/* RFC 9162 section 2.1 leaf hash: SHA-256(0x00 || data). */
void ac_merkle_leaf_hash(const uint8_t *data, size_t len, uint8_t out[32]);

/* Iterative RFC 9162 section 2.1.1 inclusion-proof verifier. Returns 0 iff valid, -1 otherwise. */
int ac_merkle_verify_rfc9162(const uint8_t leaf_hash[32],
                             uint64_t leaf_index, uint64_t tree_size,
                             const uint8_t (*path)[32], size_t path_len,
                             const uint8_t root_hash[32]);

/* Verify a set of receipts for `leaf_data` against >= 2 distinct logs and >= 2 distinct operators
 * (REQ-PUB-01). Returns 0 iff satisfied, -1 otherwise. */
int ac_receipts_verify_pub01(const uint8_t *leaf_data, size_t leaf_len,
                             const ac_receipt_t *rcpt, size_t n_rcpt,
                             const ac_sig_ops_t *log_sig_ops, void *ops_ctx);

/* Fail-closed guarded entry point wrapping ac_step (W1). On any rejection, ctx is byte-identical. */
ac_status_t ac_verify_and_step(ac_ctx_t *ctx,
                               const ac_bundle_t *bundle,
                               const ac_sig_ops_t *sig_ops,
                               const ac_sig_ops_t *log_sig_ops,
                               void *ops_ctx,
                               ac_effects_t *out,
                               size_t *needed);

#endif
