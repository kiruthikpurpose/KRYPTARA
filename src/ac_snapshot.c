/* Slice-4 persistent ping-pong A/B flash snapshot journal for ac_ctx_t. */
#include "ac_snapshot.h"
#include "prototypes/c/sha256.h"
#include <string.h>

extern int ac_tbl_dual_consistent(const ac_tbl_dual_t *d);

static void w32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t r32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const uint8_t SNAP_MAGIC[8] = { 'A', 'C', '1', '_', 'S', 'N', 'A', 'P' };

static void snap_ser(const ac_ctx_t *c, uint8_t r[AC_SNAP_REC_LEN]) {
    memset(r, 0, AC_SNAP_REC_LEN);
    size_t o = 0;
    memcpy(r + o, SNAP_MAGIC, 8); o += 8;
    w32(r + o, c->seq); o += 4;
    w32(r + o, c->epoch); o += 4;
    w32(r + o, c->version); o += 4;
    r[o++] = c->present;
    memcpy(r + o, c->kinds, 8); o += 8;
    r[o++] = c->key_present;
    r[o++] = c->halt_budget;
    r[o++] = c->have_commit;
    for (unsigned i = 0; i < 8; i++) { memcpy(r + o, c->key[i].h, 32); o += 32; }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        for (unsigned i = 0; i < 8; i++) { w32(r + o, c->eng.tier[t].t.w[i]); o += 4; }
    }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        for (unsigned i = 0; i < 8; i++) { w32(r + o, c->eng.tier[t].c.w[i]); o += 4; }
    }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        const ac_budget_t *b = &c->bud[t];
        r[o++] = b->t; r[o++] = b->s; r[o++] = b->nfc; r[o++] = b->nfl;
        r[o++] = b->xc_a; r[o++] = b->xc_b; r[o++] = b->xl_a; r[o++] = b->xl_b;
        memcpy(r + o, b->fc, AC_MAX_CLASSES); o += AC_MAX_CLASSES;
        memcpy(r + o, b->fl, AC_MAX_CLASSES); o += AC_MAX_CLASSES;
    }
    memcpy(r + o, c->action_tier, AC_ACT_N); o += AC_ACT_N;
    r[o++] = (uint8_t)c->halted;
    r[o++] = (uint8_t)(c->halted >> 8);
    memcpy(r + o, c->halt_used, 8); o += 8;
    o += 2; /* reserved zero pad */
    memcpy(r + o, c->committed, 32); o += 32;
    memcpy(r + o, c->head, 32); o += 32;
    w32(r + o, c->acked); o += 4;
    /* o == AC_SNAP_PAYLOAD_LEN (792) */
    uint8_t dg[32];
    sha256(r, AC_SNAP_PAYLOAD_LEN, dg);
    memcpy(r + AC_SNAP_PAYLOAD_LEN, dg, AC_SNAP_DIGEST_LEN);
}

static int snap_deser(const uint8_t r[AC_SNAP_REC_LEN], ac_ctx_t *c) {
    uint8_t dg[32];
    sha256(r, AC_SNAP_PAYLOAD_LEN, dg);
    if (memcmp(dg, r + AC_SNAP_PAYLOAD_LEN, AC_SNAP_DIGEST_LEN) != 0) return 0;
    if (memcmp(r, SNAP_MAGIC, 8) != 0) return 0;

    memset(c, 0, sizeof *c);
    size_t o = 8;
    c->seq = r32(r + o); o += 4;
    if (c->seq == 0xffffffffu) return 0;
    c->epoch = r32(r + o); o += 4;
    c->version = r32(r + o); o += 4;
    if (c->version != AC_WAIST_VERSION) return 0;
    c->present = r[o++];
    memcpy(c->kinds, r + o, 8); o += 8;
    c->key_present = r[o++];
    c->halt_budget = r[o++];
    c->have_commit = r[o++];
    if (c->have_commit > 1u) return 0;
    for (unsigned i = 0; i < 8; i++) { memcpy(c->key[i].h, r + o, 32); o += 32; }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        for (unsigned i = 0; i < 8; i++) { c->eng.tier[t].t.w[i] = r32(r + o); o += 4; }
    }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        for (unsigned i = 0; i < 8; i++) { c->eng.tier[t].c.w[i] = r32(r + o); o += 4; }
    }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        if (!ac_tbl_dual_consistent(&c->eng.tier[t])) return 0;
    }
    for (unsigned t = 0; t < AC_TIER_N; t++) {
        ac_budget_t *b = &c->bud[t];
        b->t = r[o++]; b->s = r[o++]; b->nfc = r[o++]; b->nfl = r[o++];
        b->xc_a = r[o++]; b->xc_b = r[o++]; b->xl_a = r[o++]; b->xl_b = r[o++];
        memcpy(b->fc, r + o, AC_MAX_CLASSES); o += AC_MAX_CLASSES;
        memcpy(b->fl, r + o, AC_MAX_CLASSES); o += AC_MAX_CLASSES;
    }
    memcpy(c->action_tier, r + o, AC_ACT_N); o += AC_ACT_N;
    c->halted = (uint16_t)(r[o] | ((uint16_t)r[o + 1] << 8)); o += 2;
    memcpy(c->halt_used, r + o, 8); o += 8;
    if (r[o] != 0 || r[o + 1] != 0) return 0;
    o += 2;
    memcpy(c->committed, r + o, 32); o += 32;
    memcpy(c->head, r + o, 32); o += 32;
    c->acked = r32(r + o); o += 4;
    return 1;
}

static int is_blank(const uint8_t *r) {
    uint8_t acc = 0xffu;
    for (size_t i = 0; i < AC_SNAP_REC_LEN; i++) acc &= r[i];
    return acc == 0xffu;
}

int ac_snap_format(ac_snap_journal_t *j, const ac_snap_flash_t *fl,
                   uint32_t b0, uint32_t b1, const ac_ctx_t *genesis_ctx) {
    if (!j || !fl || !genesis_ctx || genesis_ctx->version != AC_WAIST_VERSION) return AC_SNAP_E_STATE;
    if (fl->page_size < AC_SNAP_REC_LEN) return AC_SNAP_E_FLASH;
    if (fl->erase(fl->ctx, b0) || fl->erase(fl->ctx, b1)) return AC_SNAP_E_FLASH;
    uint8_t rec[AC_SNAP_REC_LEN];
    snap_ser(genesis_ctx, rec);
    if (fl->prog(fl->ctx, b0, rec, AC_SNAP_REC_LEN)) return AC_SNAP_E_FLASH;
    j->fl = fl;
    j->base[0] = b0;
    j->base[1] = b1;
    j->nslots = (uint16_t)(fl->page_size / AC_SNAP_REC_LEN);
    j->cur = 0;
    j->next = 1;
    j->last_seq = genesis_ctx->seq;
    return AC_SNAP_OK;
}

int ac_snap_open(ac_snap_journal_t *j, const ac_snap_flash_t *fl,
                 uint32_t b0, uint32_t b1, ac_ctx_t *out) {
    if (!j || !fl || !out || fl->page_size < AC_SNAP_REC_LEN) return AC_SNAP_E_STATE;
    uint8_t rec[AC_SNAP_REC_LEN];
    ac_ctx_t s;
    int found = 0;
    uint16_t lastnb[2] = { 0, 0 };

    j->fl = fl;
    j->base[0] = b0;
    j->base[1] = b1;
    j->nslots = (uint16_t)(fl->page_size / AC_SNAP_REC_LEN);

    for (unsigned p = 0; p < 2; p++) {
        for (uint16_t k = 0; k < j->nslots; k++) {
            if (fl->read(fl->ctx, j->base[p] + (uint32_t)k * AC_SNAP_REC_LEN, rec, AC_SNAP_REC_LEN)) {
                return AC_SNAP_E_FLASH;
            }
            if (is_blank(rec)) continue;
            lastnb[p] = (uint16_t)(k + 1u);
            if (!snap_deser(rec, &s)) continue;
            if (!found || s.seq > j->last_seq) {
                *out = s;
                found = 1;
                j->last_seq = s.seq;
                j->cur = (uint8_t)p;
            }
        }
    }
    if (!found) return AC_SNAP_E_CORRUPT;
    j->next = lastnb[j->cur];
    return AC_SNAP_OK;
}

int ac_snap_commit(ac_snap_journal_t *j, const ac_ctx_t *next) {
    if (!j || !j->fl || !next || next->version != AC_WAIST_VERSION) return AC_SNAP_E_STATE;
    if (next->seq <= j->last_seq || next->seq == 0xffffffffu) return AC_SNAP_E_REPLAY;
    uint8_t rec[AC_SNAP_REC_LEN];
    snap_ser(next, rec);

    uint8_t dst;
    uint16_t slot;
    if (j->next < j->nslots) {
        dst = j->cur;
        slot = j->next;
    } else {
        dst = (uint8_t)(j->cur ^ 1u); /* ping-pong: never erase active page first */
        if (j->fl->erase(j->fl->ctx, j->base[dst])) return AC_SNAP_E_FLASH;
        slot = 0;
    }
    uint32_t addr = j->base[dst] + (uint32_t)slot * AC_SNAP_REC_LEN;
    if (j->fl->prog(j->fl->ctx, addr, rec, AC_SNAP_REC_LEN)) return AC_SNAP_E_FLASH;
    j->cur = dst;
    j->next = (uint16_t)(slot + 1u);
    j->last_seq = next->seq;
    return AC_SNAP_OK;
}

ac_status_t ac_snap_step_and_commit(ac_snap_journal_t *j,
                                    ac_ctx_t *ctx,
                                    const ac_msg_t *in,
                                    ac_effects_t *out,
                                    size_t *needed) {
    if (!j || !ctx || !in || !out) return AC_E_BADMSG;
    ac_ctx_t work = *ctx;
    ac_status_t st = ac_step(&work, in, out, needed);
    if (st != AC_OK) return st;
    if (in->kind == AC_MSG_BOOT) return AC_OK;

    ac_ctx_t to_store = work;
    to_store.acked = to_store.seq;
    if (ac_snap_commit(j, &to_store) != AC_SNAP_OK) {
        return AC_E_STATE; /* flash failure: keep *ctx unchanged */
    }
    *ctx = to_store;
    return AC_OK;
}
