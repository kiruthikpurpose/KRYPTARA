/* Tests for src/ac_evidence.c (Slice 2/3 W2 evidence boundary and RFC 9162 verifier).
 * Modes:
 *   evidence_test self     unit & adversarial regression tests for ac_verify_and_step,
 *                          ac_tier_health_mask, ac_msg_unused_fields_zero, and REQ-PUB-01.
 *   evidence_test merkle   stdin lines driven by models/evidence_check.py:
 *                          "<leaf_hex> <idx> <size> <root_hex> <path_len> <path_hex...>" */
#include <stdio.h>
#include <string.h>
#include "../src/ac_step.c"
#include "../src/ac_evidence.c"
#include "../src/prototypes/c/sha256.c"

/* Deterministic test-only MAC-like tag using SHA-256(pk || msg) to simulate a pluggable W2
 * signature verifier WITHOUT inventing a cryptographic primitive. Never used outside tests. */
static int test_sig_verify(void *ops_ctx,
                           const uint8_t *pk, size_t pk_len,
                           const uint8_t *msg, size_t msg_len,
                           const uint8_t *sig, size_t sig_len) {
    (void)ops_ctx;
    if (!pk || !msg || !sig || sig_len != 32) return -1;
    uint8_t expect[32];
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, pk, pk_len);
    sha256_update(&c, msg, msg_len);
    sha256_final(&c, expect);
    return eq32(expect, sig) ? 0 : -1;
}

static void test_sign(const uint8_t *pk, size_t pk_len,
                      const uint8_t *msg, size_t msg_len,
                      uint8_t out_sig[32]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, pk, pk_len);
    sha256_update(&c, msg, msg_len);
    sha256_final(&c, out_sig);
}

static void sha256_bytes(const uint8_t *p, size_t n, uint8_t out[32]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final(&c, out);
}

static void ref_genesis_with_keys(ac_genesis_t *g, const uint8_t pks[6][32]) {
    static const uint8_t base[12] = { 1, 2, 4, 8, 16, 32, 64, 3, 12, 48, 0x15, 0x2A };
    static const uint8_t loss_const[9] = { 1, 2, 4, 8, 16, 32, 3, 12, 48 };
    static const uint8_t loss_rec[11] = { 1, 2, 4, 8, 16, 32, 3, 12, 48, 0x15, 0x2A };
    memset(g, 0, sizeof *g);
    g->present = 0xff;
    g->key_present = 0x3f;
    g->halt_budget = 2;
    for (int i = 0; i < 6; i++) {
        g->kinds[i] = 1;
        sha256_bytes(pks[i], 32, g->key[i].h);
    }
    g->kinds[6] = 2;
    g->kinds[7] = 3;
    for (int t = 0; t < AC_TIER_N; t++) {
        ac_budget_t *b = &g->bud[t];
        b->xc_a = b->xc_b = b->xl_a = b->xl_b = 0xff;
        b->nfc = 12; memcpy(b->fc, base, 12); b->t = 1;
        b->nfl = 12; memcpy(b->fl, base, 12); b->s = 1;
    }
    g->bud[AC_T2_CONST].t = 2; g->bud[AC_T2_CONST].nfl = 9; memcpy(g->bud[AC_T2_CONST].fl, loss_const, 9);
    g->bud[AC_T2_RECOVERY].s = 2; g->bud[AC_T2_RECOVERY].nfl = 11; memcpy(g->bud[AC_T2_RECOVERY].fl, loss_rec, 11);
    g->bud[AC_T2_RECOVERY].xl_a = 9; g->bud[AC_T2_RECOVERY].xl_b = 10;
    uint8_t at[AC_ACT_N] = { 0, 1, 1, 1, 1, 1, 3, 3 };
    memcpy(g->action_tier, at, AC_ACT_N);
    for (unsigned S = 0; S < 256; S++) {
        unsigned K = (unsigned)__builtin_popcount(S & 0x3f);
        unsigned C = !!(S & 3) + !!(S & 12) + !!(S & 48);
        unsigned F = !!(S & 0x15) + !!(S & 0x2A);
        unsigned p = !!(S & 0x40), w = !!(S & 0x80);
        if (K >= 1) ts(&g->table[AC_T0_HALT], S);
        if ((w && C >= 2 && (F >= 2 || p)) || (p && C >= 2 && F >= 2)) ts(&g->table[AC_T1_OPERATE], S);
        if (p && F >= 2 && ((C >= 2 && w) || C >= 3)) ts(&g->table[AC_T2_CONST], S);
        if (p && K >= 2 && (w || C >= 2)) ts(&g->table[AC_T2_RECOVERY], S);
    }
}

static void compute_link_and_tbs(const ac_ctx_t *c, const ac_msg_t *m,
                                 uint8_t link[32], uint8_t tbs[32]) {
    unsigned act = (m->kind == AC_MSG_HALT) ? AC_ACT_HALT : m->action;
    uint8_t tx[AC_TX_CANON_LEN];
    ac_canonical_tx_bytes(tx, m);
    ac_chain_hash(link, (const uint8_t *)EVD_TAG[act].s, EVD_TAG[act].len, c->head, tx, AC_TX_CANON_LEN);
    static const uint8_t tbs_dom[] = "AC1_TBS";
    ac_chain_hash(tbs, tbs_dom, sizeof tbs_dom - 1u, link, tx, 0);
}

static void build_single_leaf_receipt(ac_receipt_t *r, uint8_t ckpt[AC_CKPT_CANON_LEN],
                                      uint8_t sig[32], uint32_t log_id, uint32_t op_id,
                                      const uint8_t log_pk[32], const uint8_t link[32]) {
    memset(r, 0, sizeof *r);
    r->log_id = log_id;
    r->operator_id = op_id;
    r->leaf_index = 0;
    r->tree_size = 1;
    ac_merkle_leaf_hash(link, 32, r->root_hash);
    r->path_len = 0;
    r->path = NULL;
    ac_encode_checkpoint(ckpt, log_id, op_id, 1, r->root_hash);
    r->checkpoint = ckpt;
    r->checkpoint_len = AC_CKPT_CANON_LEN;
    r->log_pk = log_pk;
    r->log_pk_len = 32;
    test_sign(log_pk, 32, ckpt, AC_CKPT_CANON_LEN, sig);
    r->log_sig = sig;
    r->log_sig_len = 32;
}

static int self_test(void) {
    int bad = 0;
    uint8_t pks[6][32];
    uint8_t log_pk1[32], log_pk2[32], log_pk3[32];
    for (int i = 0; i < 6; i++) memset(pks[i], 0x20 + i, 32);
    memset(log_pk1, 0x91, 32);
    memset(log_pk2, 0x92, 32);
    memset(log_pk3, 0x93, 32);

    ac_sig_ops_t ops = { 0, 0x01, test_sig_verify };
    ac_genesis_t g;
    ac_ctx_t ctx;
    ac_effects_t fx;
    size_t need = 0;
    ref_genesis_with_keys(&g, pks);
    bad += ac_genesis(&ctx, &g) != AC_OK;

    /* A: initial live mask and tier health mask */
    bad += ac_live_evidence_mask(&ctx) != 0xffu;
    bad += ac_tier_health_mask(&ctx, 0xffu) != 0x0fu;

    /* B: valid ACTIVATE_IMAGE with atoms {0, 3} + 2 independent logs (REQ-PUB-01) */
    ac_bundle_t b;
    memset(&b, 0, sizeof b);
    b.msg.kind = AC_MSG_PROPOSE_TX;
    b.msg.action = AC_ACT_ACTIVATE_IMAGE;
    b.msg.bundle = 2;
    b.msg.evidence = 0x89; /* atom 0 (OEM1/H1), atom 3 (OWN2/H2), atom 7 (WIT) */
    memset(b.msg.digest, 0x55, 32);

    uint8_t link[32], tbs[32], sig0[32], sig3[32], ck1[AC_CKPT_CANON_LEN], ck2[AC_CKPT_CANON_LEN], ls1[32], ls2[32];
    compute_link_and_tbs(&ctx, &b.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    test_sign(pks[3], 32, tbs, 32, sig3);
    ac_evd_item_t ev[2] = {
        { 0, pks[0], 32, sig0, 32 },
        { 3, pks[3], 32, sig3, 32 }
    };
    ac_receipt_t rc[2];
    build_single_leaf_receipt(&rc[0], ck1, ls1, 1, 100, log_pk1, link);
    build_single_leaf_receipt(&rc[1], ck2, ls2, 2, 200, log_pk2, link);
    b.n_evd = 2; b.evd = ev;
    b.n_rcpt = 2; b.rcpt = rc;

    /* B1: non-canonical unused field (tier != 0 on ACTIVATE_IMAGE) rejected */
    ac_bundle_t b_malleated = b;
    b_malleated.msg.tier = 1;
    ac_ctx_t before = ctx;
    bad += ac_verify_and_step(&ctx, &b_malleated, &ops, &ops, NULL, &fx, &need) != AC_E_BADMSG;
    bad += memcmp(&ctx, &before, sizeof ctx) != 0;

    /* B2: duplicate log_id rejected */
    ac_receipt_t rc_dup[2] = { rc[0], rc[0] };
    ac_bundle_t b_dup = b; b_dup.rcpt = rc_dup;
    bad += ac_verify_and_step(&ctx, &b_dup, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B3: same operator_id across two logs rejected */
    ac_receipt_t rc_sameop[2];
    uint8_t ck3[AC_CKPT_CANON_LEN], ls3[32];
    rc_sameop[0] = rc[0];
    build_single_leaf_receipt(&rc_sameop[1], ck3, ls3, 3, 100, log_pk3, link);
    ac_bundle_t b_sameop = b; b_sameop.rcpt = rc_sameop;
    bad += ac_verify_and_step(&ctx, &b_sameop, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B4: Sybil log_pk reused under different log_id and operator_id rejected */
    ac_receipt_t rc_sybil[2];
    rc_sybil[0] = rc[0];
    build_single_leaf_receipt(&rc_sybil[1], ck3, ls3, 3, 300, log_pk1, link);
    ac_bundle_t b_sybil = b; b_sybil.rcpt = rc_sybil;
    bad += ac_verify_and_step(&ctx, &b_sybil, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B5: missing receipts when PRES absent rejected (REQ-PUB-01) */
    ac_bundle_t b_norcpt = b; b_norcpt.n_rcpt = 0; b_norcpt.rcpt = NULL;
    bad += ac_verify_and_step(&ctx, &b_norcpt, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B6: forged signature rejected */
    uint8_t bad_sig[32]; memcpy(bad_sig, sig0, 32); bad_sig[0] ^= 1u;
    ac_evd_item_t ev_bad[2] = { { 0, pks[0], 32, bad_sig, 32 }, ev[1] };
    ac_bundle_t b_bad = b; b_bad.evd = ev_bad;
    bad += ac_verify_and_step(&ctx, &b_bad, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B7: wrong public key (hash mismatch) rejected */
    ac_evd_item_t ev_wpk[2] = { { 0, pks[1], 32, sig0, 32 }, ev[1] };
    ac_bundle_t b_wpk = b; b_wpk.evd = ev_wpk;
    bad += ac_verify_and_step(&ctx, &b_wpk, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    /* B8: duplicate atom index in evd[] rejected */
    ac_evd_item_t ev_dup[2] = { ev[0], ev[0] };
    ac_bundle_t b_dupa = b; b_dupa.evd = ev_dup;
    bad += ac_verify_and_step(&ctx, &b_dupa, &ops, &ops, NULL, &fx, &need) != AC_E_BADMSG;

    /* B9: valid ACTIVATE_IMAGE accepted */
    bad += ac_verify_and_step(&ctx, &b, &ops, &ops, NULL, &fx, &need) != AC_OK;
    bad += ac_ack(&ctx, ctx.seq) != AC_OK;

    /* B10: valid BOOT of committed digest, invalid digest rejected */
    ac_bundle_t bb; memset(&bb, 0, sizeof bb);
    bb.msg.kind = AC_MSG_BOOT; memset(bb.msg.digest, 0x55, 32);
    bad += ac_verify_and_step(&ctx, &bb, &ops, &ops, NULL, &fx, &need) != AC_OK;
    bb.msg.digest[0] ^= 1u;
    bad += ac_verify_and_step(&ctx, &bb, &ops, &ops, NULL, &fx, &need) != AC_E_IMAGE;

    /* C: valid PROPOSE_TX using physical PRES without receipts (atoms 0, 3, 6) */
    memset(&b, 0, sizeof b);
    b.msg.kind = AC_MSG_PROPOSE_TX;
    b.msg.action = AC_ACT_ADVANCE_EPOCH;
    b.msg.evidence = 0x49;
    b.pres_asserted = 1;
    compute_link_and_tbs(&ctx, &b.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    test_sign(pks[3], 32, tbs, 32, sig3);
    ev[0].sig = sig0; ev[1].sig = sig3;
    b.n_evd = 2; b.evd = ev;
    bad += ac_verify_and_step(&ctx, &b, &ops, &ops, NULL, &fx, &need) != AC_OK;
    bad += ac_ack(&ctx, ctx.seq) != AC_OK;

    /* D: BUG-3 regression! Retire ESC1 (slot 4) succeeds (3 groups remain, though T2_RECOVERY
     * drops out of health mask); then retiring ESC2 (slot 5) is REFUSED with AC_E_NOCLASS! */
    memset(&b, 0, sizeof b);
    b.msg.kind = AC_MSG_PROPOSE_TX;
    b.msg.action = AC_ACT_RETIRE_SLOT;
    b.msg.atom = 4;
    b.msg.evidence = 0x49;
    b.pres_asserted = 1;
    compute_link_and_tbs(&ctx, &b.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    test_sign(pks[3], 32, tbs, 32, sig3);
    b.n_evd = 2; b.evd = ev;
    bad += ac_verify_and_step(&ctx, &b, &ops, &ops, NULL, &fx, &need) != AC_OK;
    bad += ac_ack(&ctx, ctx.seq) != AC_OK;

    uint8_t hm_after_esc1 = ac_tier_health_mask(&ctx, ac_live_evidence_mask(&ctx));
    bad += !(hm_after_esc1 & (1u << AC_T1_OPERATE));
    bad += !(hm_after_esc1 & (1u << AC_T2_CONST));
    bad += !!(hm_after_esc1 & (1u << AC_T2_RECOVERY)); /* double-group-loss liveness already lost */

    /* Attempt to retire ESC2 (slot 5): leaves 4 slots >= 3, yet only 2 groups -> MUST REFUSE! */
    b.msg.atom = 5;
    compute_link_and_tbs(&ctx, &b.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    test_sign(pks[3], 32, tbs, 32, sig3);
    before = ctx;
    bad += ac_verify_and_step(&ctx, &b, &ops, &ops, NULL, &fx, &need) != AC_E_NOCLASS;
    bad += memcmp(&ctx, &before, sizeof ctx) != 0;

    /* E: BUG-2 regression! Retired slot 4 can NEVER issue HALT or be used as evidence! */
    ac_bundle_t bh; memset(&bh, 0, sizeof bh);
    bh.msg.kind = AC_MSG_HALT;
    bh.msg.atom = 4;
    bh.msg.bundle = 0;
    bh.msg.evidence = 0x10;
    compute_link_and_tbs(&ctx, &bh.msg, link, tbs);
    uint8_t sig4[32]; test_sign(pks[4], 32, tbs, 32, sig4);
    ac_evd_item_t ev4[1] = { { 4, pks[4], 32, sig4, 32 } };
    bh.n_evd = 1; bh.evd = ev4;
    before = ctx;
    bad += ac_verify_and_step(&ctx, &bh, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;
    bad += memcmp(&ctx, &before, sizeof ctx) != 0;

    /* E2: active slot 0 CAN issue HALT without receipts */
    bh.msg.atom = 0; bh.msg.evidence = 0x01;
    compute_link_and_tbs(&ctx, &bh.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    ev4[0].atom = 0; ev4[0].pk = pks[0]; ev4[0].sig = sig0;
    bad += ac_verify_and_step(&ctx, &bh, &ops, &ops, NULL, &fx, &need) != AC_OK;
    bad += ac_ack(&ctx, ctx.seq) != AC_OK;

    /* F: ADR-041 check order preserved: unauthenticated RETIRE_SLOT on empty slot 4 returns AUTH, not STATE */
    memset(&b, 0, sizeof b);
    b.msg.kind = AC_MSG_PROPOSE_TX;
    b.msg.action = AC_ACT_RETIRE_SLOT;
    b.msg.atom = 4;
    b.msg.evidence = 0x41; /* OEM1 + PRES only: insufficient for T1_OPERATE */
    b.pres_asserted = 1;
    compute_link_and_tbs(&ctx, &b.msg, link, tbs);
    test_sign(pks[0], 32, tbs, 32, sig0);
    b.n_evd = 1; b.evd = ev4;
    bad += ac_verify_and_step(&ctx, &b, &ops, &ops, NULL, &fx, &need) != AC_E_AUTH;

    printf("evidence self failures=%d\n", bad);
    return bad;
}

static int unhex(const char *s, uint8_t *o, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        if (sscanf(s + 2 * i, "%2x", &v) != 1) return -1;
        o[i] = (uint8_t)v;
    }
    return 0;
}

static int merkle_mode(void) {
    char lh[80], rh[80], ph[80];
    unsigned long long idx = 0, sz = 0;
    unsigned plen = 0;
    while (scanf("%79s %llu %llu %79s %u", lh, &idx, &sz, rh, &plen) == 5) {
        uint8_t leaf[32], root[32], path[AC_MERKLE_MAX_PATH][32];
        if (unhex(lh, leaf, 32) || unhex(rh, root, 32) || plen > AC_MERKLE_MAX_PATH) return 2;
        for (unsigned i = 0; i < plen; i++) {
            if (scanf("%79s", ph) != 1 || unhex(ph, path[i], 32)) return 2;
        }
        int r = ac_merkle_verify_rfc9162(leaf, (uint64_t)idx, (uint64_t)sz,
                                         plen ? path : NULL, plen, root);
        printf("%d\n", r);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "self")) return self_test() ? 1 : 0;
    if (!strcmp(argv[1], "merkle")) return merkle_mode();
    return 2;
}
