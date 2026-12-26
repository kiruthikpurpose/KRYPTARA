/* W2 adapter for NIST FIPS 204 ML-DSA parameter sets (verify-only, pluggable audited backend). */
#include "ac_provider_mldsa.h"
#include "ac_provider_lms.h"

typedef struct { size_t pk_len; size_t sig_len; } mldsa_meta_t;

static const mldsa_meta_t MLDSA_TABLE[AC_MLDSA_PARAM_N] = {
    { 1312u, 2420u }, /* ML-DSA-44 */
    { 1952u, 3309u }, /* ML-DSA-65 */
    { 2592u, 4627u }  /* ML-DSA-87 */
};

int ac_mldsa_param_info(ac_mldsa_param_t param, size_t *pk_len, size_t *sig_len, uint32_t *assump) {
    if ((unsigned)param >= (unsigned)AC_MLDSA_PARAM_N) return -1;
    if (pk_len) *pk_len = MLDSA_TABLE[param].pk_len;
    if (sig_len) *sig_len = MLDSA_TABLE[param].sig_len;
    if (assump) *assump = AC_ASSUMP_LATTICE | AC_ASSUMP_H_SHAKE;
    return 0;
}

static int mldsa_verify_cb(void *ops_ctx,
                           const uint8_t *pk, size_t pk_len,
                           const uint8_t *msg, size_t msg_len,
                           const uint8_t *sig, size_t sig_len) {
    const ac_mldsa_provider_t *p = (const ac_mldsa_provider_t *)ops_ctx;
    if (!p || !p->backend || !pk || !sig) return -1;
    if (!msg && msg_len > 0) return -1;
    if (pk_len != p->pk_len || sig_len != p->sig_len) return -1;
    return p->backend(p->param, p->backend_ctx, pk, pk_len, msg, msg_len, sig, sig_len) == 0 ? 0 : -1;
}

int ac_mldsa_provider_init(ac_mldsa_provider_t *p, ac_mldsa_param_t param,
                           ac_mldsa_backend_verify_fn backend, void *backend_ctx,
                           ac_sig_ops_t *out_ops) {
    if (!p || !out_ops || (unsigned)param >= (unsigned)AC_MLDSA_PARAM_N) return -1;
    p->param = param;
    p->pk_len = MLDSA_TABLE[param].pk_len;
    p->sig_len = MLDSA_TABLE[param].sig_len;
    p->assumption_labels = AC_ASSUMP_LATTICE | AC_ASSUMP_H_SHAKE;
    p->backend = backend;
    p->backend_ctx = backend_ctx;

    out_ops->alg_id = AC_ALG_ML_DSA;
    out_ops->assumption_labels = p->assumption_labels;
    out_ops->verify = mldsa_verify_cb;
    return 0;
}
