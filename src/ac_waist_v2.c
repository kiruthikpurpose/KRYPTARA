/* Opt-in Waist v2 hardened step implementation (ADR-042). */
#include "ac_waist_v2.h"
#include "ac_evidence.h"
#include <string.h>

extern int ac_engine_authorise(const ac_engine_t *e, unsigned tier, uint8_t S);
extern int ac_tbl_dual_consistent(const ac_tbl_dual_t *d);

static ac_status_t v2_reject(ac_effects_t *o, int32_t code) {
    if (o) {
        memset(o, 0, sizeof *o);
        o->n = 1;
        o->it[0].kind = AC_INT_REJECT;
        o->it[0].seq = 0;
        o->it[0].code = code;
    }
    return code;
}

ac_status_t ac_step_v2(ac_ctx_t *ctx, const ac_msg_t *in, ac_effects_t *out, size_t *needed) {
    if (needed) *needed = AC_MAX_INTENTS;
    if (!ctx || !in || !out) return v2_reject(out, AC_E_BADMSG);
    if (ctx->version != AC_WAIST_VERSION) return v2_reject(out, AC_E_STATE);
    for (unsigned i = 0; i < AC_TIER_N; i++) {
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[i])) return v2_reject(out, AC_E_STATE);
    }
    if (!ac_msg_unused_fields_zero(in)) return v2_reject(out, AC_E_BADMSG);
    if (in->kind == AC_MSG_BOOT) return ac_step(ctx, in, out, needed);
    if (ctx->seq != ctx->acked) return v2_reject(out, AC_E_BUSY);

    unsigned action;
    if (in->kind == AC_MSG_HALT) action = AC_ACT_HALT;
    else if (in->kind == AC_MSG_PROPOSE_TX && in->action != AC_ACT_HALT && in->action < AC_ACT_N) {
        action = in->action;
    } else {
        return v2_reject(out, AC_E_BADMSG);
    }

    uint8_t live = ac_live_evidence_mask(ctx);
    if ((in->evidence & (uint8_t)~live) != 0) return v2_reject(out, AC_E_AUTH);
    if (!ac_engine_authorise(&ctx->eng, ctx->action_tier[action], in->evidence)) {
        return v2_reject(out, AC_E_AUTH);
    }
    if (action == AC_ACT_RETIRE_SLOT) {
        if (in->atom >= 8) return v2_reject(out, AC_E_BADMSG);
        uint8_t bit = (uint8_t)(1u << in->atom);
        if (!(ctx->key_present & bit)) return v2_reject(out, AC_E_STATE);
        uint8_t live_after = (uint8_t)(live & (uint8_t)~bit);
        if (!(ac_tier_health_mask(ctx, live_after) & (uint8_t)(1u << AC_T1_OPERATE))) {
            return v2_reject(out, AC_E_NOCLASS);
        }
    }
    return ac_step(ctx, in, out, needed);
}
