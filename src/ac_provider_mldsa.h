/* W2 adapter for NIST FIPS 204 ML-DSA parameter sets (verify-only).
 * Binds exact FIPS 204 key/signature sizes and marks assumption_labels = LATTICE | H_SHAKE
 * (ML-DSA uses SHAKE128/256 internally, so it is never independent of SHAKE-based hash signatures).
 * Delegates cryptographic verification to an audited backend (fails closed if backend == NULL). */
#ifndef AC_PROVIDER_MLDSA_H
#define AC_PROVIDER_MLDSA_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

typedef enum {
    AC_MLDSA_44      = 0,
    AC_MLDSA_65      = 1,
    AC_MLDSA_87      = 2,
    AC_MLDSA_PARAM_N = 3
} ac_mldsa_param_t;

typedef int (*ac_mldsa_backend_verify_fn)(ac_mldsa_param_t param,
                                          void *backend_ctx,
                                          const uint8_t *pk, size_t pk_len,
                                          const uint8_t *msg, size_t msg_len,
                                          const uint8_t *sig, size_t sig_len);

typedef struct {
    ac_mldsa_param_t           param;
    size_t                     pk_len;
    size_t                     sig_len;
    uint32_t                   assumption_labels;
    ac_mldsa_backend_verify_fn backend;
    void                      *backend_ctx;
} ac_mldsa_provider_t;

int ac_mldsa_param_info(ac_mldsa_param_t param, size_t *pk_len, size_t *sig_len, uint32_t *assump);
int ac_mldsa_provider_init(ac_mldsa_provider_t *p, ac_mldsa_param_t param,
                           ac_mldsa_backend_verify_fn backend, void *backend_ctx,
                           ac_sig_ops_t *out_ops);

#endif
