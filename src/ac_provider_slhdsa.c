/* W2 adapter for NIST FIPS 205 SLH-DSA parameter sets (verify-only, pluggable audited backend). */
#include "ac_provider_slhdsa.h"
#include "ac_provider_lms.h"

typedef struct {
    size_t   pk_len;
    size_t   sig_len;
    uint32_t assump;
} slh_meta_t;

static const slh_meta_t SLH_TABLE[AC_SLH_PARAM_N] = {
    { 32u,  7856u, AC_ASSUMP_H_SHA256 },                     /* SHA2-128s */
    { 32u, 17088u, AC_ASSUMP_H_SHA256 },                     /* SHA2-128f */
    { 48u, 16224u, AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512 },/* SHA2-192s */
    { 48u, 35664u, AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512 },/* SHA2-192f */
    { 64u, 29792u, AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512 },/* SHA2-256s */
    { 64u, 49856u, AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512 },/* SHA2-256f */
    { 32u,  7856u, AC_ASSUMP_H_SHAKE },                      /* SHAKE-128s */
    { 32u, 17088u, AC_ASSUMP_H_SHAKE },                      /* SHAKE-128f */
    { 48u, 16224u, AC_ASSUMP_H_SHAKE },                      /* SHAKE-192s */
    { 48u, 35664u, AC_ASSUMP_H_SHAKE },                      /* SHAKE-192f */
    { 64u, 29792u, AC_ASSUMP_H_SHAKE },                      /* SHAKE-256s */
    { 64u, 49856u, AC_ASSUMP_H_SHAKE }                       /* SHAKE-256f */
};

int ac_slh_param_info(ac_slh_param_t param, size_t *pk_len, size_t *sig_len, uint32_t *assump) {
    if ((unsigned)param >= (unsigned)AC_SLH_PARAM_N) return -1;
    if (pk_len) *pk_len = SLH_TABLE[param].pk_len;
    if (sig_len) *sig_len = SLH_TABLE[param].sig_len;
    if (assump) *assump = SLH_TABLE[param].assump;
    return 0;
}

static int slh_verify_cb(void *ops_ctx,
                         const uint8_t *pk, size_t pk_len,
                         const uint8_t *msg, size_t msg_len,
                         const uint8_t *sig, size_t sig_len) {
    const ac_slh_provider_t *p = (const ac_slh_provider_t *)ops_ctx;
    if (!p || !p->backend || !pk || !sig) return -1;
    if (!msg && msg_len > 0) return -1;
    if (pk_len != p->pk_len || sig_len != p->sig_len) return -1;
    return p->backend(p->param, p->backend_ctx, pk, pk_len, msg, msg_len, sig, sig_len) == 0 ? 0 : -1;
}

int ac_slh_provider_init(ac_slh_provider_t *p, ac_slh_param_t param,
                         ac_slh_backend_verify_fn backend, void *backend_ctx,
                         ac_sig_ops_t *out_ops) {
    if (!p || !out_ops || (unsigned)param >= (unsigned)AC_SLH_PARAM_N) return -1;
    p->param = param;
    p->pk_len = SLH_TABLE[param].pk_len;
    p->sig_len = SLH_TABLE[param].sig_len;
    p->assumption_labels = SLH_TABLE[param].assump;
    p->backend = backend;
    p->backend_ctx = backend_ctx;

    out_ops->alg_id = (uint16_t)(param <= AC_SLH_SHA2_128F ? AC_ALG_SLH_DSA_SHA2_128
                      : (param <= AC_SLH_SHA2_256F ? AC_ALG_SLH_DSA_SHA2_192_256
                                                    : AC_ALG_SLH_DSA_SHAKE));
    out_ops->assumption_labels = p->assumption_labels;
    out_ops->verify = slh_verify_cb;
    return 0;
}
