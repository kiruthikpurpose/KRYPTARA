/* W2 adapter for NIST FIPS 205 SLH-DSA parameter sets (verify-only).
 * Never substitutes an unreviewed implementation: binds exact FIPS 205 key/signature sizes and
 * SHA-256 / SHA-512 / SHAKE256 assumption labels, and delegates verification to an external
 * audited backend callback (fails closed if backend == NULL). */
#ifndef AC_PROVIDER_SLHDSA_H
#define AC_PROVIDER_SLHDSA_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

typedef enum {
    AC_SLH_SHA2_128S  = 0,
    AC_SLH_SHA2_128F  = 1,
    AC_SLH_SHA2_192S  = 2,
    AC_SLH_SHA2_192F  = 3,
    AC_SLH_SHA2_256S  = 4,
    AC_SLH_SHA2_256F  = 5,
    AC_SLH_SHAKE_128S = 6,
    AC_SLH_SHAKE_128F = 7,
    AC_SLH_SHAKE_192S = 8,
    AC_SLH_SHAKE_192F = 9,
    AC_SLH_SHAKE_256S = 10,
    AC_SLH_SHAKE_256F = 11,
    AC_SLH_PARAM_N    = 12
} ac_slh_param_t;

typedef int (*ac_slh_backend_verify_fn)(ac_slh_param_t param,
                                        void *backend_ctx,
                                        const uint8_t *pk, size_t pk_len,
                                        const uint8_t *msg, size_t msg_len,
                                        const uint8_t *sig, size_t sig_len);

typedef struct {
    ac_slh_param_t           param;
    size_t                   pk_len;
    size_t                   sig_len;
    uint32_t                 assumption_labels;
    ac_slh_backend_verify_fn backend;
    void                    *backend_ctx;
} ac_slh_provider_t;

int ac_slh_param_info(ac_slh_param_t param, size_t *pk_len, size_t *sig_len, uint32_t *assump);
int ac_slh_provider_init(ac_slh_provider_t *p, ac_slh_param_t param,
                         ac_slh_backend_verify_fn backend, void *backend_ctx,
                         ac_sig_ops_t *out_ops);

#endif
