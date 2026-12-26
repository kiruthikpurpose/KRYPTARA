/* W2 verify-only LMS-SHAKE256 (SP 800-208, M32) verifier and ac_sig_ops_t adapter.
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#include "ac_provider_shake.h"
#include "ac_provider_lms.h"
#include "ac_shake256.h"
#include <string.h>

#define D_PBLC 0x8080u
#define D_MESG 0x8181u
#define D_LEAF 0x8282u
#define D_INTR 0x8383u

static uint32_t rd32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void wr32_be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

typedef struct { uint8_t h, w, p, ls; } lms_shake_params_t;

static int parse_params(const uint8_t pub[AC_LMS_SHAKE_PUB_LEN], lms_shake_params_t *pr) {
    uint32_t lt = rd32_be(pub);
    uint32_t ot = rd32_be(pub + 4);
    switch (lt) {
    case 10u: pr->h = 5u; break;
    case 11u: pr->h = 10u; break;
    default: return 0;
    }
    switch (ot) {
    case 15u: pr->w = 4u; pr->p = 67u; pr->ls = 4u; break;
    case 16u: pr->w = 8u; pr->p = 34u; pr->ls = 0u; break;
    default: return 0;
    }
    return 1;
}

static unsigned shake_coef(const uint8_t *S, unsigned i, unsigned w) {
    if (w == 8u) return S[i];
    return (i & 1u) ? (unsigned)(S[i >> 1] & 0x0fu) : (unsigned)(S[i >> 1] >> 4);
}

static uint16_t shake_checksum(const uint8_t Q[32], unsigned w, unsigned ls) {
    unsigned n = 256u / w;
    unsigned s = 0;
    for (unsigned i = 0; i < n; i++) s += ((1u << w) - 1u) - shake_coef(Q, i, w);
    return (uint16_t)((s << ls) & 0xffffu);
}

int ac_lms_shake256_verify(const uint8_t pub[AC_LMS_SHAKE_PUB_LEN],
                           const uint8_t *msg, size_t msglen,
                           const uint8_t *sig, size_t siglen,
                           uint32_t *q_out) {
    if (!pub || (!msg && msglen > 0)) return AC_LMS_SHAKE_E_TYPE;
    lms_shake_params_t pr;
    if (!parse_params(pub, &pr)) return AC_LMS_SHAKE_E_TYPE;
    size_t need_len = (size_t)(8u + 32u + 32u * pr.p + 4u + 32u * pr.h);
    if (!sig || siglen != need_len) return AC_LMS_SHAKE_E_LEN;

    uint32_t q = rd32_be(sig);
    if (q >= (1u << pr.h)) return AC_LMS_SHAKE_E_INDEX;
    uint32_t want_ot = (pr.w == 4u) ? 15u : 16u;
    if (rd32_be(sig + 4) != want_ot) return AC_LMS_SHAKE_E_TYPE;
    if (rd32_be(sig + 40u + 32u * pr.p) != rd32_be(pub)) return AC_LMS_SHAKE_E_TYPE;

    const uint8_t *I = pub + 8;
    const uint8_t *T1 = pub + 24;
    const uint8_t *C = sig + 8;
    const uint8_t *y = sig + 40;
    const uint8_t *path = sig + 40u + 32u * pr.p + 4u;

    uint8_t qb[4], Qc[34], tmp[32], hdr[3];
    wr32_be(qb, q);

    ac_shake256_ctx hc, kc;
    ac_shake256_init(&hc);
    ac_shake256_absorb(&hc, I, 16);
    ac_shake256_absorb(&hc, qb, 4);
    hdr[0] = (uint8_t)(D_MESG >> 8);
    hdr[1] = (uint8_t)D_MESG;
    ac_shake256_absorb(&hc, hdr, 2);
    ac_shake256_absorb(&hc, C, 32);
    if (msglen > 0) ac_shake256_absorb(&hc, msg, msglen);
    ac_shake256_squeeze(&hc, Qc, 32);
    uint16_t ck = shake_checksum(Qc, pr.w, pr.ls);
    Qc[32] = (uint8_t)(ck >> 8);
    Qc[33] = (uint8_t)ck;

    ac_shake256_init(&kc);
    ac_shake256_absorb(&kc, I, 16);
    ac_shake256_absorb(&kc, qb, 4);
    hdr[0] = (uint8_t)(D_PBLC >> 8);
    hdr[1] = (uint8_t)D_PBLC;
    ac_shake256_absorb(&kc, hdr, 2);
    unsigned top = (1u << pr.w) - 1u;
    for (unsigned i = 0; i < pr.p; i++) {
        memcpy(tmp, y + 32u * i, 32);
        unsigned a = shake_coef(Qc, i, pr.w);
        for (unsigned j = a; j < top; j++) {
            ac_shake256_ctx sc;
            hdr[0] = (uint8_t)(i >> 8);
            hdr[1] = (uint8_t)i;
            hdr[2] = (uint8_t)j;
            ac_shake256_init(&sc);
            ac_shake256_absorb(&sc, I, 16);
            ac_shake256_absorb(&sc, qb, 4);
            ac_shake256_absorb(&sc, hdr, 3);
            ac_shake256_absorb(&sc, tmp, 32);
            ac_shake256_squeeze(&sc, tmp, 32);
        }
        ac_shake256_absorb(&kc, tmp, 32);
    }
    ac_shake256_squeeze(&kc, tmp, 32);

    uint32_t node = (1u << pr.h) + q;
    uint8_t nb[4];
    wr32_be(nb, node);
    hdr[0] = (uint8_t)(D_LEAF >> 8);
    hdr[1] = (uint8_t)D_LEAF;
    ac_shake256_init(&hc);
    ac_shake256_absorb(&hc, I, 16);
    ac_shake256_absorb(&hc, nb, 4);
    ac_shake256_absorb(&hc, hdr, 2);
    ac_shake256_absorb(&hc, tmp, 32);
    ac_shake256_squeeze(&hc, tmp, 32);

    for (unsigned i = 0; i < pr.h; i++) {
        wr32_be(nb, node >> 1);
        hdr[0] = (uint8_t)(D_INTR >> 8);
        hdr[1] = (uint8_t)D_INTR;
        ac_shake256_init(&hc);
        ac_shake256_absorb(&hc, I, 16);
        ac_shake256_absorb(&hc, nb, 4);
        ac_shake256_absorb(&hc, hdr, 2);
        if (node & 1u) {
            ac_shake256_absorb(&hc, path + 32u * i, 32);
            ac_shake256_absorb(&hc, tmp, 32);
        } else {
            ac_shake256_absorb(&hc, tmp, 32);
            ac_shake256_absorb(&hc, path + 32u * i, 32);
        }
        ac_shake256_squeeze(&hc, tmp, 32);
        node >>= 1;
    }

    uint8_t diff = 0;
    for (unsigned i = 0; i < 32; i++) diff |= (uint8_t)(tmp[i] ^ T1[i]);
    if (diff) return AC_LMS_SHAKE_E_BAD;
    if (q_out) *q_out = q;
    return AC_LMS_SHAKE_OK;
}

static int lms_shake256_verify_cb(void *ops_ctx,
                                  const uint8_t *pk, size_t pk_len,
                                  const uint8_t *msg, size_t msg_len,
                                  const uint8_t *sig, size_t sig_len) {
    (void)ops_ctx;
    if (!pk || pk_len != AC_LMS_SHAKE_PUB_LEN || !sig || sig_len == 0) return -1;
    uint32_t q = 0;
    return ac_lms_shake256_verify(pk, msg, msg_len, sig, sig_len, &q) == AC_LMS_SHAKE_OK ? 0 : -1;
}

const ac_sig_ops_t AC_SIG_OPS_LMS_SHAKE256 = {
    AC_ALG_LMS_SHAKE256,
    AC_ASSUMP_H_SHAKE,
    lms_shake256_verify_cb
};
