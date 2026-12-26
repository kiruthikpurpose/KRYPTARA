/* Unit tests for Slice-3 / Slice-4 C modules:
 *   src/ac_shake256.c, src/ac_provider_shake.c, src/ac_provider_slhdsa.c, src/ac_provider_mldsa.c,
 *   src/ac_catchup.c, src/ac_snapshot.c, src/ac_waist_v2.c. */
#include <stdio.h>
#include <string.h>
#include "../src/ac_step.c"
#include "../src/ac_evidence.c"
#include "../src/ac_provider_lms.c"
#include "../src/ac_shake256.c"
#include "../src/ac_provider_shake.c"
#include "../src/ac_provider_slhdsa.c"
#include "../src/ac_provider_mldsa.c"
#include "../src/ac_catchup.c"
#include "../src/ac_snapshot.c"
#include "../src/ac_waist_v2.c"
#include "../src/prototypes/c/lms.c"
#include "../src/prototypes/c/sha256.c"

#define PAGE_SZ 1024u
typedef struct {
    uint8_t mem[2u * PAGE_SZ];
    int fail_next_prog;
} sim_flash_t;

static int fl_read(void *c, uint32_t a, uint8_t *d, uint32_t n) {
    sim_flash_t *f = (sim_flash_t *)c;
    if (a + n > sizeof f->mem) return -1;
    memcpy(d, f->mem + a, n);
    return 0;
}
static int fl_prog(void *c, uint32_t a, const uint8_t *s, uint32_t n) {
    sim_flash_t *f = (sim_flash_t *)c;
    if (f->fail_next_prog) { f->fail_next_prog = 0; return -1; }
    if ((a | n) & 3u || a + n > sizeof f->mem) return -1;
    for (uint32_t i = 0; i < n; i++) f->mem[a + i] &= s[i];
    return 0;
}
static int fl_erase(void *c, uint32_t a) {
    sim_flash_t *f = (sim_flash_t *)c;
    if (a != 0 && a != PAGE_SZ) return -1;
    memset(f->mem + a, 0xff, PAGE_SZ);
    return 0;
}

static void ref_genesis(ac_genesis_t *g) {
    static const uint8_t base[12] = { 1, 2, 4, 8, 16, 32, 64, 3, 12, 48, 0x15, 0x2A };
    static const uint8_t loss_const[9] = { 1, 2, 4, 8, 16, 32, 3, 12, 48 };
    static const uint8_t loss_rec[11] = { 1, 2, 4, 8, 16, 32, 3, 12, 48, 0x15, 0x2A };
    memset(g, 0, sizeof *g);
    g->present = 0xff; g->key_present = 0x3f; g->halt_budget = 2;
    for (int i = 0; i < 6; i++) { g->kinds[i] = 1; memset(g->key[i].h, 0x10 + i, 32); }
    g->kinds[6] = 2; g->kinds[7] = 3;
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

int main(void) {
    int bad = 0;

    /* 1. FIPS 202 SHAKE256("") first 32 bytes KAT:
     *    46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762f */
    static const uint8_t shake_empty_32[32] = {
        0x46, 0xb9, 0xdd, 0x2b, 0x0b, 0xa8, 0x8d, 0x13,
        0x23, 0x3b, 0x3f, 0xeb, 0x74, 0x3e, 0xeb, 0x24,
        0x3f, 0xcd, 0x52, 0xea, 0x62, 0xb8, 0x1b, 0x82,
        0xb5, 0x0c, 0x27, 0x64, 0x6e, 0xd5, 0x76, 0x2f
    };
    uint8_t s_out[32];
    ac_shake256((const uint8_t *)"", 0, s_out, 32);
    bad += memcmp(s_out, shake_empty_32, 32) != 0;

    /* 2. SLH-DSA and ML-DSA adapter metadata + fail-closed NULL backend */
    size_t pk_l = 0, sig_l = 0; uint32_t ass = 0;
    bad += ac_slh_param_info(AC_SLH_SHA2_128S, &pk_l, &sig_l, &ass) != 0 || pk_l != 32 || sig_l != 7856 || ass != AC_ASSUMP_H_SHA256;
    bad += ac_slh_param_info(AC_SLH_SHA2_192S, &pk_l, &sig_l, &ass) != 0 || ass != (AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512);
    bad += ac_mldsa_param_info(AC_MLDSA_44, &pk_l, &sig_l, &ass) != 0 || pk_l != 1312 || sig_l != 2420 || ass != (AC_ASSUMP_LATTICE | AC_ASSUMP_H_SHAKE);
    ac_slh_provider_t sp; ac_sig_ops_t sops;
    bad += ac_slh_provider_init(&sp, AC_SLH_SHA2_128S, NULL, NULL, &sops) != 0;
    bad += sops.verify(&sp, s_out, 32, s_out, 32, s_out, 32) == 0; /* NULL backend fails closed */

    /* 3. Stale gate (REQ-STALE-01) */
    bad += ac_stale_gate(0, 0, 10, 1, 1) != 0;
    bad += ac_stale_gate(1, 5, 10, 1, 0) != 1;
    bad += ac_stale_gate(1, 15, 10, 1, 0) != 0;
    bad += ac_stale_gate(1, 15, 10, 1, 1) != 1;
    bad += ac_stale_gate(1, 15, 10, 0, 0) != 1;

    /* 4. DECLARE_CLASS_DEAD & LABEL_DECLARE & Waist v2 step */
    ac_genesis_t g; ac_ctx_t ctx; ac_effects_t fx; size_t need = 0;
    ref_genesis(&g);
    bad += ac_genesis(&ctx, &g) != AC_OK;

    uint32_t dead_bits = 0;
    bad += ac_declare_class_dead(&ctx, 1u << 4, 0x89, &dead_bits) != AC_OK;
    bad += ac_declare_class_dead(&ctx, 1u << 5, 0x89, &dead_bits) != AC_E_NOCLASS; /* would drop to 2 groups */

    ac_label_decl_t ld; memset(&ld, 0, sizeof ld);
    ld.present = 0x03; ld.kinds[0] = 1; ld.kinds[1] = 1;
    ld.alg_id[0] = AC_ALG_LMS_SHA256; ld.alg_id[1] = AC_ALG_LMS_SHAKE256;
    ld.declared_labels[0] = 0xffffu | (0x01u << 16);
    ld.declared_labels[1] = 0xffffu | (0x02u << 16);
    bad += ac_label_declare(&ctx, 0x47, &ld) != AC_OK;
    bad += (ld.out_labels[0] & 0xffffu) != AC_ASSUMP_H_SHA256;
    bad += (ld.out_labels[1] & 0xffffu) != AC_ASSUMP_H_SHAKE;

    /* Waist v2 rejects retired slot 4 on HALT and non-canonical unused fields */
    ac_msg_t m; memset(&m, 0, sizeof m);
    m.kind = AC_MSG_HALT; m.atom = 4; m.evidence = 0x10;
    bad += ac_step_v2(&ctx, &m, &fx, &need) != AC_E_AUTH;

    /* 5. Snapshot journal ping-pong rollover + flash-failure atomicity */
    sim_flash_t sf; memset(&sf, 0, sizeof sf); memset(sf.mem, 0xff, sizeof sf.mem);
    ac_snap_flash_t fl = { &sf, PAGE_SZ, fl_read, fl_prog, fl_erase };
    ac_snap_journal_t j; ac_ctx_t sctx;
    ref_genesis(&g); bad += ac_genesis(&sctx, &g) != AC_OK;
    bad += ac_snap_format(&j, &fl, 0, PAGE_SZ, &sctx) != AC_SNAP_OK;

    memset(&m, 0, sizeof m);
    m.kind = AC_MSG_PROPOSE_TX; m.action = AC_ACT_ADVANCE_EPOCH; m.evidence = 0x89;
    bad += ac_snap_step_and_commit(&j, &sctx, &m, &fx, &need) != AC_OK;
    bad += ac_snap_step_and_commit(&j, &sctx, &m, &fx, &need) != AC_OK; /* triggers ping-pong erase */
    ac_ctx_t before = sctx;
    sf.fail_next_prog = 1;
    bad += ac_snap_step_and_commit(&j, &sctx, &m, &fx, &need) != AC_E_STATE;
    bad += memcmp(&sctx, &before, sizeof sctx) != 0;

    ac_ctx_t reopened;
    bad += ac_snap_open(&j, &fl, 0, PAGE_SZ, &reopened) != AC_SNAP_OK;
    bad += reopened.seq != 2 || reopened.epoch != 2 || memcmp(reopened.head, sctx.head, 32) != 0;

    printf("test_slice3_4 failures=%d\n", bad);
    return bad ? 1 : 0;
}
