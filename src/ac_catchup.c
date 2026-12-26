/* Slice-3 governance operations: stale gate, atomic catch-up, DECLARE_CLASS_DEAD, LABEL_DECLARE. */
#include "ac_catchup.h"
#include "ac_provider_lms.h"
#include <string.h>

extern int ac_engine_authorise(const ac_engine_t *e, unsigned tier, uint8_t S);
extern int ac_tbl_dual_consistent(const ac_tbl_dual_t *d);
extern void ac_tbl_dual_init(ac_tbl_dual_t *d, const ac_tbl_t *t);
extern void ac_tbl_project(ac_tbl_t *out, const ac_tbl_t *t, uint8_t present);
extern int ac_tbl_tighten(const ac_tbl_t *n, const ac_tbl_t *o);
extern int ac_labels_valid(const uint8_t kind[8], const uint32_t lab[8], uint8_t present);
extern int ac_no_duplicate_keys(const uint8_t kind[8], const ac_key_hash_t key[8], uint8_t present);

int ac_stale_gate(int ends_at_witnessed_checkpoint,
                  uint64_t age_seconds,
                  uint64_t window_seconds,
                  int rtc_trusted,
                  int pres_asserted) {
    if (!ends_at_witnessed_checkpoint) return 0;
    if (rtc_trusted && age_seconds > window_seconds) return pres_asserted ? 1 : 0;
    return 1;
}

static uint8_t wit_mask(const ac_ctx_t *ctx, uint8_t live_mask) {
    uint8_t m = 0;
    for (unsigned i = 0; i < 8; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if ((live_mask & bit) && ctx->kinds[i] == 3) m |= bit;
    }
    return m;
}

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
                        void *ops_ctx) {
    if (!ctx || ctx->version != AC_WAIST_VERSION) return AC_E_STATE;
    for (unsigned i = 0; i < AC_TIER_N; i++) {
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[i])) return AC_E_STATE;
    }
    if (n_links > 0 && !chain) return AC_E_BADMSG;
    if (n_final_rcpt > 0 && !final_rcpt) return AC_E_BADMSG;

    ac_ctx_t work = *ctx;
    for (size_t i = 0; i < n_links; i++) {
        ac_effects_t fx;
        size_t need = 0;
        ac_status_t st = ac_verify_and_step(&work, &chain[i], sig_ops, log_sig_ops, ops_ctx, &fx, &need);
        if (st != AC_OK) return st;
        if (chain[i].msg.kind != AC_MSG_BOOT) {
            st = ac_ack(&work, work.seq);
            if (st != AC_OK) return st;
        }
    }

    int ends_witnessed = 0;
    if (n_final_rcpt > 0 && final_rcpt) {
        ends_witnessed = (ac_receipts_verify_pub01(work.head, 32u, final_rcpt, n_final_rcpt,
                                                   log_sig_ops, ops_ctx) == 0);
    } else if (wit_mask(&work, ac_live_evidence_mask(&work)) == 0) {
        ends_witnessed = 1; /* profile has no WIT atom */
    }

    if (!ac_stale_gate(ends_witnessed, age_seconds, window_seconds, rtc_trusted, pres_asserted)) {
        return AC_E_AUTH;
    }

    *ctx = work;
    return AC_OK;
}

ac_status_t ac_declare_class_dead(ac_ctx_t *ctx,
                                  uint8_t dead_mask,
                                  uint8_t evidence,
                                  uint32_t *out_labels_dead_mask) {
    if (!ctx || ctx->version != AC_WAIST_VERSION) return AC_E_STATE;
    for (unsigned i = 0; i < AC_TIER_N; i++) {
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[i])) return AC_E_STATE;
    }
    if (ctx->seq != ctx->acked) return AC_E_BUSY;
    uint8_t live = ac_live_evidence_mask(ctx);
    if ((evidence & (uint8_t)~live) != 0) return AC_E_AUTH;
    if (!ac_engine_authorise(&ctx->eng, AC_T1_OPERATE, evidence)) return AC_E_AUTH;
    if (dead_mask == 0) return AC_E_BADMSG;
    if ((dead_mask & (uint8_t)~live) != 0) return AC_E_STATE;

    uint8_t live_after = (uint8_t)(live & (uint8_t)~dead_mask);
    if (!(ac_tier_health_mask(ctx, live_after) & (uint8_t)(1u << AC_T1_OPERATE))) {
        return AC_E_NOCLASS;
    }

    ac_ctx_t next = *ctx;
    for (unsigned t = 1; t < AC_TIER_N; t++) {
        ac_tbl_t proj;
        ac_tbl_project(&proj, &ctx->eng.tier[t].t, live_after);
        if (!ac_tbl_tighten(&proj, &ctx->eng.tier[t].t)) return AC_E_ADMIT;
        ac_tbl_dual_init(&next.eng.tier[t], &proj);
    }
    next.present = (uint8_t)(next.present & (uint8_t)~dead_mask);
    next.key_present = (uint8_t)(next.key_present & (uint8_t)~dead_mask);
    for (unsigned i = 0; i < 8; i++) {
        if ((dead_mask >> i) & 1u) {
            next.kinds[i] = 0u;
            memset(next.key[i].h, 0, 32u);
        }
    }
    if (out_labels_dead_mask) *out_labels_dead_mask |= (uint32_t)dead_mask;
    *ctx = next;
    return AC_OK;
}

ac_status_t ac_label_declare(const ac_ctx_t *ctx,
                             uint8_t evidence,
                             ac_label_decl_t *decl) {
    if (!ctx || !decl || ctx->version != AC_WAIST_VERSION) return AC_E_STATE;
    for (unsigned i = 0; i < AC_TIER_N; i++) {
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[i])) return AC_E_STATE;
    }
    uint8_t live = ac_live_evidence_mask(ctx);
    if ((evidence & (uint8_t)~live) != 0) return AC_E_AUTH;
    unsigned t2 = ctx->action_tier[AC_ACT_INSTALL_TABLE];
    if (!ac_engine_authorise(&ctx->eng, t2, evidence)) return AC_E_AUTH;

    for (unsigned i = 0; i < 8; i++) {
        if (!((decl->present >> i) & 1u)) {
            decl->out_labels[i] = 0u;
            continue;
        }
        if (decl->kinds[i] > 3u) return AC_E_ADMIT;
        /* REQ-EVD-02: device-derive assumption bits 0..15 from alg_id; mask caller bits 0..15 away. */
        uint32_t assump = (decl->kinds[i] == 1u) ? ac_provider_v2_assumption(decl->alg_id[i]) : 0u;
        if (decl->kinds[i] == 1u && assump == 0u) return AC_E_ADMIT;
        decl->out_labels[i] = assump | (decl->declared_labels[i] & 0xffff0000u);
    }
    if (!ac_labels_valid(decl->kinds, decl->out_labels, decl->present)) return AC_E_ADMIT;
    if (!ac_no_duplicate_keys(decl->kinds, ctx->key, (uint8_t)(ctx->key_present & decl->present))) {
        return AC_E_DUPKEY;
    }
    return AC_OK;
}
