/* W2 verify-only LMS-SHA256 provider adapter and versioned v2 assumption registry. */
#include "ac_provider_lms.h"
#include "prototypes/c/lms.h"

uint32_t ac_provider_v2_assumption(uint16_t alg_id) {
    switch (alg_id) {
    case AC_ALG_LMS_SHA256:
    case AC_ALG_SLH_DSA_SHA2_128:
        return AC_ASSUMP_H_SHA256;
    case AC_ALG_LMS_SHAKE256:
    case AC_ALG_SLH_DSA_SHAKE:
        return AC_ASSUMP_H_SHAKE;
    case AC_ALG_SLH_DSA_SHA2_192_256:
        return AC_ASSUMP_H_SHA256 | AC_ASSUMP_H_SHA512;
    case AC_ALG_ML_DSA:
    case AC_ALG_ML_KEM_768:
        return AC_ASSUMP_LATTICE | AC_ASSUMP_H_SHAKE;
    case AC_ALG_ECDSA_P256:
        return AC_ASSUMP_CLASSICAL_DL;
    case AC_ALG_RSA_PSS:
        return AC_ASSUMP_CLASSICAL_FACT;
    case AC_ALG_HYBRID_MLDSA_ECDSA:
        return AC_ASSUMP_LATTICE | AC_ASSUMP_H_SHAKE | AC_ASSUMP_CLASSICAL_DL;
    default:
        return 0u;
    }
}

static int lms_sha256_verify_cb(void *ops_ctx,
                                const uint8_t *pk, size_t pk_len,
                                const uint8_t *msg, size_t msg_len,
                                const uint8_t *sig, size_t sig_len) {
    (void)ops_ctx;
    if (!pk || pk_len != LMS_PUB_LEN || !sig || sig_len == 0) return -1;
    if (!msg && msg_len > 0) return -1;
    uint32_t q = 0;
    return lms_verify(pk, msg, msg_len, sig, sig_len, &q) == LMS_OK ? 0 : -1;
}

const ac_sig_ops_t AC_SIG_OPS_LMS_SHA256 = {
    AC_ALG_LMS_SHA256,
    AC_ASSUMP_H_SHA256,
    lms_sha256_verify_cb
};
