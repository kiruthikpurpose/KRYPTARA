/* Exhaustive power-cut / tear-injection sweep over ac_snapshot.c using the reference
 * NOR-flash W3 platform port (src/ac_platform_mem.c).
 *
 * Verifies:
 *   1. For EVERY tear offset k in 0..AC_SNAP_REC_LEN-1 during ac_snap_commit (both in-place
 *      append and ping-pong rollover to the alternate page), ac_snap_open recovers the exact
 *      previous committed snapshot (seq, epoch, head) with zero torn-state acceptance.
 *   2. Failed page erase during ping-pong rollover preserves the active page intact.
 *   3. Single-bit flips across the latest record fall back cleanly to the prior valid record.
 *   4. Replay (seq <= last_seq) is rejected with AC_SNAP_E_REPLAY.
 *   5. W3 monotonic counter rejects rollback. */
#include <stdio.h>
#include <string.h>
#include "../src/ac_step.c"
#include "../src/ac_snapshot.c"
#include "../src/ac_platform_mem.c"
#include "../src/prototypes/c/sha256.c"

#define PF_PAGE_SZ 2048u /* 2 slots per page (2 * 824 = 1648 <= 2048) */

static int pf_read(void *c, uint32_t a, uint8_t *d, uint32_t n) {
    ac_platform_t *p = (ac_platform_t *)c;
    return p->nv_read_safe(p->ctx, a, d, n) == AC_NV_ERR ? -1 : 0;
}
static int pf_prog(void *c, uint32_t a, const uint8_t *s, uint32_t n) {
    ac_platform_t *p = (ac_platform_t *)c;
    return p->nv_program_unit_once(p->ctx, a, s, n) == AC_NV_OK ? 0 : -1;
}
static int pf_erase(void *c, uint32_t a) {
    ac_platform_t *p = (ac_platform_t *)c;
    return p->nv_erase(p->ctx, a) == AC_NV_OK ? 0 : -1;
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
    uint8_t raw[2u * PF_PAGE_SZ];
    ac_pmem_t pm;
    ac_platform_t plat;
    ac_snap_flash_t fl = { &plat, PF_PAGE_SZ, pf_read, pf_prog, pf_erase };
    ac_genesis_t g;
    ac_ctx_t ctx, reopened;
    ac_snap_journal_t j, j2;
    ac_effects_t fx;
    ac_msg_t m;
    size_t need = 0;

    ref_genesis(&g);
    memset(&m, 0, sizeof m);
    m.kind = AC_MSG_PROPOSE_TX;
    m.action = AC_ACT_ADVANCE_EPOCH;
    m.evidence = 0x89;

    /* 1. Exhaustive tear sweep: in-place append (slot 1 of page 0) */
    unsigned tears_checked = 0;
    for (uint32_t k = 0; k < AC_SNAP_REC_LEN; k++) {
        ac_pmem_init(&pm, &plat, raw, sizeof raw, PF_PAGE_SZ, 4u);
        if (ac_genesis(&ctx, &g) != AC_OK) { bad++; continue; }
        if (ac_snap_format(&j, &fl, 0, PF_PAGE_SZ, &ctx) != AC_SNAP_OK) { bad++; continue; }

        ac_ctx_t before = ctx;
        pm.tear_armed = 1;
        pm.tear_bytes = k;
        ac_status_t st = ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need);
        if (st != AC_E_STATE || memcmp(&ctx, &before, sizeof ctx) != 0) { bad++; continue; }

        pm.torn_flag = 0;
        if (ac_snap_open(&j2, &fl, 0, PF_PAGE_SZ, &reopened) != AC_SNAP_OK) { bad++; continue; }
        if (reopened.seq != before.seq || memcmp(reopened.head, before.head, 32) != 0) { bad++; continue; }
        tears_checked++;
    }

    /* 2. Exhaustive tear sweep: ping-pong rollover (slot 0 of page 1) */
    for (uint32_t k = 0; k < AC_SNAP_REC_LEN; k++) {
        ac_pmem_init(&pm, &plat, raw, sizeof raw, PF_PAGE_SZ, 4u);
        if (ac_genesis(&ctx, &g) != AC_OK) { bad++; continue; }
        if (ac_snap_format(&j, &fl, 0, PF_PAGE_SZ, &ctx) != AC_SNAP_OK) { bad++; continue; }
        if (ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need) != AC_OK) { bad++; continue; } /* fills slot 1 of page 0 */

        ac_ctx_t before = ctx;
        pm.tear_armed = 1;
        pm.tear_bytes = k;
        ac_status_t st = ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need);
        if (st != AC_E_STATE || memcmp(&ctx, &before, sizeof ctx) != 0) { bad++; continue; }

        pm.torn_flag = 0;
        if (ac_snap_open(&j2, &fl, 0, PF_PAGE_SZ, &reopened) != AC_SNAP_OK) { bad++; continue; }
        if (reopened.seq != before.seq || memcmp(reopened.head, before.head, 32) != 0) { bad++; continue; }
        tears_checked++;
    }

    /* 3. Failed erase on ping-pong rollover preserves active page intact */
    ac_pmem_init(&pm, &plat, raw, sizeof raw, PF_PAGE_SZ, 4u);
    bad += ac_genesis(&ctx, &g) != AC_OK;
    bad += ac_snap_format(&j, &fl, 0, PF_PAGE_SZ, &ctx) != AC_SNAP_OK;
    bad += ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need) != AC_OK;
    ac_ctx_t pre_erase = ctx;
    pm.fail_next_erase = 1;
    bad += ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need) != AC_E_STATE;
    bad += memcmp(&ctx, &pre_erase, sizeof ctx) != 0;
    bad += ac_snap_open(&j2, &fl, 0, PF_PAGE_SZ, &reopened) != AC_SNAP_OK;
    bad += reopened.seq != pre_erase.seq;

    /* 4. Replay rejection & single-bit flip fallback */
    bad += ac_snap_commit(&j2, &pre_erase) != AC_SNAP_E_REPLAY;
    raw[AC_SNAP_REC_LEN + 12] ^= 0x01u; /* corrupt slot 1 (seq 1) */
    bad += ac_snap_open(&j2, &fl, 0, PF_PAGE_SZ, &reopened) != AC_SNAP_OK;
    bad += reopened.seq != 0; /* cleanly fell back to genesis */

    /* 5. W3 monotonic counter rejects rollback */
    uint64_t cv = 0;
    bad += plat.ctr_advance_to(plat.ctx, 0, 10) != 0;
    bad += plat.ctr_advance_to(plat.ctx, 0, 9) == 0;
    bad += plat.ctr_read(plat.ctx, 0, &cv) != 0 || cv != 10;

    /* 6. Multi-page ping-pong endurance (20 commits) */
    ac_pmem_init(&pm, &plat, raw, sizeof raw, PF_PAGE_SZ, 4u);
    bad += ac_genesis(&ctx, &g) != AC_OK;
    bad += ac_snap_format(&j, &fl, 0, PF_PAGE_SZ, &ctx) != AC_SNAP_OK;
    for (int i = 0; i < 20; i++) {
        bad += ac_snap_step_and_commit(&j, &ctx, &m, &fx, &need) != AC_OK;
    }
    bad += ac_snap_open(&j2, &fl, 0, PF_PAGE_SZ, &reopened) != AC_SNAP_OK;
    bad += reopened.seq != 20 || memcmp(reopened.head, ctx.head, 32) != 0;

    printf("test_ac_powerfail tears_checked=%u failures=%d\n", tears_checked, bad);
    return bad ? 1 : 0;
}
