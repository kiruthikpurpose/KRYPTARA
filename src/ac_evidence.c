/* Slice-2 / Slice-3 W2 evidence-boundary and RFC 9162 receipt verifier.
 * Standalone translation unit: link with ac_step.c (or compile tests that include both) and
 * prototypes/c/sha256.c. Zero heap, zero I/O, zero mutable globals, zero recursion. */
#include "ac_evidence.h"
#include "prototypes/c/sha256.h"
#include <string.h>

/* Forward declarations of pure functions provided by ac_step.c / policy8.c / policy8_prov.c. */
extern int ac_tbl_monotone(const ac_tbl_t *t);
extern int ac_tbl_within(const ac_tbl_t *t, const ac_tbl_t *U, const ac_tbl_t *L);
extern void ac_tbl_project(ac_tbl_t *out, const ac_tbl_t *t, uint8_t present);
extern int ac_tbl_dual_consistent(const ac_tbl_dual_t *d);
extern uint8_t ac_expo_from_kinds(const uint8_t kind[8], uint8_t present);
extern int ac_tbl_upper(ac_tbl_t *U, const uint8_t *f, unsigned nf, unsigned k,
                        uint8_t expo, const uint32_t *excl);
extern int ac_tbl_lower(ac_tbl_t *L, const uint8_t *f, unsigned nf, unsigned k,
                        uint8_t absent, const uint32_t *excl);
extern int ac_chain_hash(uint8_t out[32], const uint8_t *domain, size_t dlen,
                         const uint8_t prev[32], const uint8_t *payload, size_t plen);
extern int ac_engine_authorise(const ac_engine_t *e, unsigned tier, uint8_t S);

static int eq32(const uint8_t a[32], const uint8_t b[32]) {
    uint8_t d = 0;
    for (unsigned i = 0; i < 32; i++) d |= (uint8_t)(a[i] ^ b[i]);
    return d == 0;
}

static void put_le32(uint8_t *o, uint32_t v) {
    o[0] = (uint8_t)v;
    o[1] = (uint8_t)(v >> 8);
    o[2] = (uint8_t)(v >> 16);
    o[3] = (uint8_t)(v >> 24);
}

static void put_be32(uint8_t *o, uint32_t v) {
    o[0] = (uint8_t)(v >> 24);
    o[1] = (uint8_t)(v >> 16);
    o[2] = (uint8_t)(v >> 8);
    o[3] = (uint8_t)v;
}

static void put_be64(uint8_t *o, uint64_t v) {
    o[0] = (uint8_t)(v >> 56);
    o[1] = (uint8_t)(v >> 48);
    o[2] = (uint8_t)(v >> 40);
    o[3] = (uint8_t)(v >> 32);
    o[4] = (uint8_t)(v >> 24);
    o[5] = (uint8_t)(v >> 16);
    o[6] = (uint8_t)(v >> 8);
    o[7] = (uint8_t)v;
}

static ac_status_t evd_reject(ac_effects_t *o, int32_t code) {
    if (o) {
        memset(o, 0, sizeof *o);
        o->n = 1;
        o->it[0].kind = AC_INT_REJECT;
        o->it[0].seq = 0;
        o->it[0].code = code;
    }
    return code;
}

static int is_zero(const uint8_t *p, size_t n) {
    uint8_t acc = 0;
    for (size_t i = 0; i < n; i++) acc |= p[i];
    return acc == 0;
}

static int tbl_is_zero(const ac_tbl_t *t) {
    uint32_t acc = 0;
    for (unsigned i = 0; i < 8; i++) acc |= t->w[i];
    return acc == 0;
}

uint8_t ac_live_evidence_mask(const ac_ctx_t *ctx) {
    uint8_t mask = 0;
    if (!ctx || ctx->version != AC_WAIST_VERSION) return 0;
    for (unsigned i = 0; i < 8; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if (!(ctx->present & bit)) continue;
        if (ctx->kinds[i] == 2 || ctx->kinds[i] == 3) {
            mask |= bit;
        } else if (ctx->kinds[i] == 1 && (ctx->key_present & bit)) {
            mask |= bit;
        }
    }
    return mask;
}

static uint8_t kinds_mask(const ac_ctx_t *ctx, uint8_t live_mask, uint8_t want_kind) {
    uint8_t m = 0;
    for (unsigned i = 0; i < 8; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if ((live_mask & bit) && ctx->kinds[i] == want_kind) m |= bit;
    }
    return m;
}

void ac_canonical_tx_bytes(uint8_t out[AC_TX_CANON_LEN], const ac_msg_t *m) {
    out[0] = m->kind;
    out[1] = m->action;
    out[2] = m->evidence;
    out[3] = m->atom;
    out[4] = m->bundle;
    out[5] = m->tier;
    memcpy(out + 6, m->digest, 32);
    for (unsigned i = 0; i < 8; i++) put_le32(out + 38 + 4u * i, m->table.w[i]);
}

int ac_msg_unused_fields_zero(const ac_msg_t *m) {
    if (!m) return 0;
    if (m->kind == AC_MSG_BOOT) {
        return m->action == 0 && m->evidence == 0 && m->atom == 0 &&
               m->bundle == 0 && m->tier == 0 && tbl_is_zero(&m->table);
    }
    if (m->kind == AC_MSG_HALT) {
        return m->action == 0 && m->tier == 0 &&
               is_zero(m->digest, 32) && tbl_is_zero(&m->table);
    }
    if (m->kind != AC_MSG_PROPOSE_TX) return 0;
    switch (m->action) {
    case AC_ACT_RESUME:
        return m->atom == 0 && m->tier == 0 && is_zero(m->digest, 32) && tbl_is_zero(&m->table);
    case AC_ACT_ACTIVATE_IMAGE:
        return m->atom == 0 && m->tier == 0 && tbl_is_zero(&m->table);
    case AC_ACT_TIGHTEN_TABLE:
    case AC_ACT_INSTALL_TABLE:
        return m->atom == 0 && m->bundle == 0 && is_zero(m->digest, 32);
    case AC_ACT_ADVANCE_EPOCH:
        return m->atom == 0 && m->bundle == 0 && m->tier == 0 &&
               is_zero(m->digest, 32) && tbl_is_zero(&m->table);
    case AC_ACT_RETIRE_SLOT:
        return m->bundle == 0 && m->tier == 0 && is_zero(m->digest, 32) && tbl_is_zero(&m->table);
    case AC_ACT_KEY_INSTALL:
        return m->bundle == 0 && m->tier == 0 && tbl_is_zero(&m->table);
    default:
        return 0;
    }
}

void ac_encode_checkpoint(uint8_t out[AC_CKPT_CANON_LEN],
                          uint32_t log_id, uint32_t operator_id,
                          uint64_t tree_size, const uint8_t root_hash[32]) {
    static const uint8_t tag[8] = { 'A', 'C', '1', '_', 'C', 'K', 'P', 'T' };
    memcpy(out, tag, 8);
    put_be32(out + 8, log_id);
    put_be32(out + 12, operator_id);
    put_be64(out + 16, tree_size);
    memcpy(out + 24, root_hash, 32);
}

uint8_t ac_tier_health_mask(const ac_ctx_t *ctx, uint8_t live_mask) {
    uint8_t ok = 0;
    if (!ctx || ctx->version != AC_WAIST_VERSION) return 0;
    if ((kinds_mask(ctx, live_mask, 1) | kinds_mask(ctx, live_mask, 2)) != 0) ok |= 1u;

    uint8_t absent = (uint8_t)~live_mask;
    uint8_t expo = (uint8_t)(ac_expo_from_kinds(ctx->kinds, live_mask) | absent);
    for (unsigned tier = 1; tier < AC_TIER_N; tier++) {
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[tier])) continue;
        const ac_budget_t *b = &ctx->bud[tier];
        uint32_t xc[AC_MAX_CLASSES];
        uint32_t xl[AC_MAX_CLASSES];
        memset(xc, 0, sizeof xc);
        memset(xl, 0, sizeof xl);
        if (b->xc_a != 0xff) {
            if (b->xc_a >= AC_MAX_CLASSES || b->xc_b >= AC_MAX_CLASSES) continue;
            xc[b->xc_a] |= 1u << b->xc_b;
        }
        if (b->xl_a != 0xff) {
            if (b->xl_a >= AC_MAX_CLASSES || b->xl_b >= AC_MAX_CLASSES) continue;
            xl[b->xl_a] |= 1u << b->xl_b;
        }
        ac_tbl_t U, L, proj;
        if (ac_tbl_upper(&U, b->fc, b->nfc, b->t, expo, xc) != 0) continue;
        if (ac_tbl_lower(&L, b->fl, b->nfl, b->s, absent, xl) != 0) continue;
        if (!ac_tbl_within(&U, &U, &L)) continue;
        ac_tbl_project(&proj, &ctx->eng.tier[tier].t, live_mask);
        if (ac_tbl_monotone(&proj) && ac_tbl_within(&proj, &U, &L)) {
            ok |= (uint8_t)(1u << tier);
        }
    }
    return ok;
}

void ac_merkle_leaf_hash(const uint8_t *data, size_t len, uint8_t out[32]) {
    sha256_ctx c;
    uint8_t pfx = 0x00u;
    sha256_init(&c);
    sha256_update(&c, &pfx, 1);
    if (len > 0) sha256_update(&c, data, len);
    sha256_final(&c, out);
}

static void merkle_node_hash(const uint8_t left[32], const uint8_t right[32], uint8_t out[32]) {
    sha256_ctx c;
    uint8_t pfx = 0x01u;
    sha256_init(&c);
    sha256_update(&c, &pfx, 1);
    sha256_update(&c, left, 32);
    sha256_update(&c, right, 32);
    sha256_final(&c, out);
}

static uint64_t largest_pow2_lt(uint64_t n) {
    /* Caller guarantees n >= 2. Portable, overflow-free for all uint64_t values. */
    uint64_t v = n - 1u;
    uint64_t k = 1u;
    while ((v >>= 1u) != 0u) k <<= 1u;
    return k;
}

int ac_merkle_verify_rfc9162(const uint8_t leaf_hash[32],
                             uint64_t leaf_index, uint64_t tree_size,
                             const uint8_t (*path)[32], size_t path_len,
                             const uint8_t root_hash[32]) {
    if (!leaf_hash || !root_hash) return -1;
    if (tree_size == 0 || leaf_index >= tree_size) return -1;
    if (path_len > AC_MERKLE_MAX_PATH) return -1;
    if (path_len > 0 && !path) return -1;

    uint8_t was_left[AC_MERKLE_MAX_PATH];
    size_t depth = 0;
    uint64_t m = leaf_index;
    uint64_t n = tree_size;
    while (n > 1u) {
        if (depth >= AC_MERKLE_MAX_PATH) return -1;
        uint64_t k = largest_pow2_lt(n);
        if (m < k) {
            was_left[depth++] = 1u;
            n = k;
        } else {
            was_left[depth++] = 0u;
            m -= k;
            n -= k;
        }
    }
    if (depth != path_len) return -1;

    uint8_t cur[32];
    memcpy(cur, leaf_hash, 32);
    for (size_t step = 0; step < depth; step++) {
        uint8_t next[32];
        if (was_left[depth - 1u - step]) {
            merkle_node_hash(cur, path[step], next);
        } else {
            merkle_node_hash(path[step], cur, next);
        }
        memcpy(cur, next, 32);
    }
    return eq32(cur, root_hash) ? 0 : -1;
}

int ac_receipts_verify_pub01(const uint8_t *leaf_data, size_t leaf_len,
                             const ac_receipt_t *rcpt, size_t n_rcpt,
                             const ac_sig_ops_t *log_sig_ops, void *ops_ctx) {
    if (!leaf_data || !rcpt || n_rcpt == 0 || n_rcpt > AC_MAX_RECEIPTS) return -1;
    if (!log_sig_ops || !log_sig_ops->verify) return -1;

    uint8_t leaf_hash[32];
    ac_merkle_leaf_hash(leaf_data, leaf_len, leaf_hash);

    uint32_t seen_logs[AC_MAX_RECEIPTS];
    uint32_t seen_ops[AC_MAX_RECEIPTS];
    uint8_t seen_pkh[AC_MAX_RECEIPTS][32];
    size_t n_logs = 0;
    size_t n_ops = 0;
    size_t n_pkh = 0;

    for (size_t i = 0; i < n_rcpt; i++) {
        const ac_receipt_t *r = &rcpt[i];
        if (!r->checkpoint || r->checkpoint_len != AC_CKPT_CANON_LEN) continue;
        if (!r->log_pk || r->log_pk_len == 0 || !r->log_sig || r->log_sig_len == 0) continue;

        uint8_t expected_ckpt[AC_CKPT_CANON_LEN];
        ac_encode_checkpoint(expected_ckpt, r->log_id, r->operator_id, r->tree_size, r->root_hash);
        uint8_t ck_diff = 0;
        for (size_t j = 0; j < AC_CKPT_CANON_LEN; j++) ck_diff |= (uint8_t)(expected_ckpt[j] ^ r->checkpoint[j]);
        if (ck_diff != 0) continue;

        if (ac_merkle_verify_rfc9162(leaf_hash, r->leaf_index, r->tree_size,
                                     r->path, r->path_len, r->root_hash) != 0) continue;
        if (log_sig_ops->verify(ops_ctx, r->log_pk, r->log_pk_len,
                                r->checkpoint, r->checkpoint_len,
                                r->log_sig, r->log_sig_len) != 0) continue;

        uint8_t lpkh[32];
        sha256_ctx lh;
        sha256_init(&lh);
        sha256_update(&lh, r->log_pk, r->log_pk_len);
        sha256_final(&lh, lpkh);

        int dup_log = 0;
        for (size_t j = 0; j < n_logs; j++) if (seen_logs[j] == r->log_id) dup_log = 1;
        if (dup_log) continue;
        int dup_pk = 0;
        for (size_t j = 0; j < n_pkh; j++) if (eq32(seen_pkh[j], lpkh)) dup_pk = 1;
        if (dup_pk) continue;   /* prevent Sybil log_id/operator_id aliasing one key */
        seen_logs[n_logs++] = r->log_id;
        memcpy(seen_pkh[n_pkh++], lpkh, 32);

        int dup_op = 0;
        for (size_t j = 0; j < n_ops; j++) if (seen_ops[j] == r->operator_id) dup_op = 1;
        if (!dup_op) seen_ops[n_ops++] = r->operator_id;
    }
    return (n_logs >= AC_MIN_INDEP_LOGS && n_ops >= AC_MIN_INDEP_LOGS) ? 0 : -1;
}

static const struct { uint8_t len; const char *s; } EVD_TAG[AC_ACT_N] = {
    { 8,  "AC1_HALT" },
    { 10, "AC1_RESUME" },
    { 18, "AC1_ACTIVATE_IMAGE" },
    { 17, "AC1_TIGHTEN_TABLE" },
    { 17, "AC1_ADVANCE_EPOCH" },
    { 15, "AC1_RETIRE_SLOT" },
    { 17, "AC1_INSTALL_TABLE" },
    { 15, "AC1_KEY_INSTALL" }
};

ac_status_t ac_verify_and_step(ac_ctx_t *ctx,
                               const ac_bundle_t *bundle,
                               const ac_sig_ops_t *sig_ops,
                               const ac_sig_ops_t *log_sig_ops,
                               void *ops_ctx,
                               ac_effects_t *out,
                               size_t *needed) {
    if (needed) *needed = AC_MAX_INTENTS;
    if (!ctx || !bundle || !out) return evd_reject(out, AC_E_BADMSG);
    if (ctx->version != AC_WAIST_VERSION) return evd_reject(out, AC_E_STATE);
    for (unsigned i = 0; i < AC_TIER_N; i++)
        if (!ac_tbl_dual_consistent(&ctx->eng.tier[i])) return evd_reject(out, AC_E_STATE);
    if (!ac_msg_unused_fields_zero(&bundle->msg)) return evd_reject(out, AC_E_BADMSG);

    if (bundle->msg.kind == AC_MSG_BOOT) {
        return ac_step(ctx, &bundle->msg, out, needed);
    }
    if (ctx->seq != ctx->acked) return evd_reject(out, AC_E_BUSY);

    unsigned action;
    if (bundle->msg.kind == AC_MSG_HALT) action = AC_ACT_HALT;
    else if (bundle->msg.kind == AC_MSG_PROPOSE_TX && bundle->msg.action != AC_ACT_HALT &&
             bundle->msg.action < AC_ACT_N) action = bundle->msg.action;
    else return evd_reject(out, AC_E_BADMSG);

    uint8_t live = ac_live_evidence_mask(ctx);
    uint8_t live_pres = kinds_mask(ctx, live, 2);
    uint8_t live_wit = kinds_mask(ctx, live, 3);

    /* Never accept retired, absent, or kind-0 atoms in evidence (audit BUG-2). */
    if ((bundle->msg.evidence & (uint8_t)~live) != 0) return evd_reject(out, AC_E_AUTH);
    if (bundle->n_evd > 8 || (bundle->n_evd > 0 && !bundle->evd)) return evd_reject(out, AC_E_BADMSG);
    if (bundle->n_rcpt > AC_MAX_RECEIPTS || (bundle->n_rcpt > 0 && !bundle->rcpt)) {
        return evd_reject(out, AC_E_BADMSG);
    }

    uint8_t tx[AC_TX_CANON_LEN];
    uint8_t link_hash[32];
    uint8_t tbs[32];
    ac_canonical_tx_bytes(tx, &bundle->msg);
    if (ac_chain_hash(link_hash, (const uint8_t *)EVD_TAG[action].s, EVD_TAG[action].len,
                      ctx->head, tx, AC_TX_CANON_LEN) != 0) {
        return evd_reject(out, AC_E_STATE);
    }
    /* Domain-separate the signed TBS digest from the public chain head produced by ac_step. */
    static const uint8_t tbs_dom[] = "AC1_TBS";
    if (ac_chain_hash(tbs, tbs_dom, sizeof tbs_dom - 1u, link_hash, tx, 0) != 0) {
        return evd_reject(out, AC_E_STATE);
    }

    /* Reconstruct verified_evd solely from verified inputs, never trusting msg.evidence. */
    uint8_t verified_evd = 0;
    uint8_t seen_sig = 0;
    for (unsigned i = 0; i < bundle->n_evd; i++) {
        const ac_evd_item_t *it = &bundle->evd[i];
        if (it->atom >= 8) return evd_reject(out, AC_E_BADMSG);
        uint8_t bit = (uint8_t)(1u << it->atom);
        if (seen_sig & bit) return evd_reject(out, AC_E_BADMSG);
        seen_sig |= bit;
        if (!(live & bit) || ctx->kinds[it->atom] != 1) return evd_reject(out, AC_E_AUTH);
        if (!sig_ops || !sig_ops->verify || !it->pk || it->pk_len == 0 || !it->sig || it->sig_len == 0)
            return evd_reject(out, AC_E_AUTH);
        uint8_t pkh[32];
        sha256_ctx hc;
        sha256_init(&hc);
        sha256_update(&hc, it->pk, it->pk_len);
        sha256_final(&hc, pkh);
        if (!eq32(pkh, ctx->key[it->atom].h)) return evd_reject(out, AC_E_AUTH);
        if (sig_ops->verify(ops_ctx, it->pk, it->pk_len, tbs, sizeof tbs, it->sig, it->sig_len) != 0)
            return evd_reject(out, AC_E_AUTH);
        verified_evd |= bit;
    }

    if (bundle->pres_asserted) verified_evd |= live_pres;

    int rcpt_ok = 0;
    if (bundle->n_rcpt > 0) {
        if (ac_receipts_verify_pub01(link_hash, sizeof link_hash, bundle->rcpt, bundle->n_rcpt,
                                     log_sig_ops, ops_ctx) == 0) {
            rcpt_ok = 1;
            verified_evd |= live_wit;
        } else if (bundle->msg.evidence & live_wit) {
            return evd_reject(out, AC_E_AUTH);
        }
    }

    /* REQ-PUB-01: PROPOSE_TX without physical presence requires verified >=2-log receipt when WIT exists. */
    if (bundle->msg.kind == AC_MSG_PROPOSE_TX && live_wit != 0 &&
        !(verified_evd & live_pres) && !rcpt_ok) {
        return evd_reject(out, AC_E_AUTH);
    }

    /* Every claimed evidence bit must have been cryptographically/physically verified, and no stray
     * mismatch is permitted between the signed tx projection and the verified evidence set. */
    if (verified_evd != bundle->msg.evidence) return evd_reject(out, AC_E_AUTH);

    /* Preserve ADR-041 check order: BADMSG -> AUTH -> action-specific state/class checks. */
    if (!ac_engine_authorise(&ctx->eng, ctx->action_tier[action], verified_evd)) {
        return evd_reject(out, AC_E_AUTH);
    }

    /* Audit BUG-3: RETIRE_SLOT must preserve T1_OPERATE's exact fault-class interval (not just slot count). */
    if (action == AC_ACT_RETIRE_SLOT) {
        if (bundle->msg.atom >= 8) return evd_reject(out, AC_E_BADMSG);
        uint8_t bit = (uint8_t)(1u << bundle->msg.atom);
        if (!(ctx->key_present & bit)) return evd_reject(out, AC_E_STATE);
        uint8_t live_after = (uint8_t)(live & (uint8_t)~bit);
        if (!(ac_tier_health_mask(ctx, live_after) & (uint8_t)(1u << AC_T1_OPERATE))) {
            return evd_reject(out, AC_E_NOCLASS);
        }
    }

    ac_msg_t verified_msg = bundle->msg;
    verified_msg.evidence = verified_evd;
    return ac_step(ctx, &verified_msg, out, needed);
}
