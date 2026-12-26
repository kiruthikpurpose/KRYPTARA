/* W2 verify-only LMS-SHAKE256 provider adapter (NIST SP 800-208, M32).
 * Built over src/ac_shake256.c; pure C99, no heap, no I/O, no mutable globals, no recursion.
 * Supports SP 800-208 SHAKE256/M32 parameter sets:
 *   LMS:   SHAKE_M32_H5 (type 10), SHAKE_M32_H10 (type 11)
 *   LMOTS: SHAKE_M32_W4 (type 15), SHAKE_M32_W8 (type 16) */
#ifndef AC_PROVIDER_SHAKE_H
#define AC_PROVIDER_SHAKE_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

#define AC_LMS_SHAKE_PUB_LEN 56u

enum {
    AC_LMS_SHAKE_OK      =  0,
    AC_LMS_SHAKE_E_LEN   = -1,
    AC_LMS_SHAKE_E_TYPE  = -2,
    AC_LMS_SHAKE_E_INDEX = -3,
    AC_LMS_SHAKE_E_BAD   = -4
};

int ac_lms_shake256_verify(const uint8_t pub[AC_LMS_SHAKE_PUB_LEN],
                           const uint8_t *msg, size_t msglen,
                           const uint8_t *sig, size_t siglen,
                           uint32_t *q_out);

extern const ac_sig_ops_t AC_SIG_OPS_LMS_SHAKE256;

#endif
