/* W2 verify-only LMS-SHA256 provider adapter and versioned v2 assumption registry.
 * Wires src/prototypes/c/lms.c behind ac_sig_ops_t (src/ac_evidence.h) without altering
 * src/policy8_prov.c's legacy v1 provider IDs (ADR-042).
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#ifndef AC_PROVIDER_LMS_H
#define AC_PROVIDER_LMS_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

/* Assumption-family bitmask (v2 registry, aligned with FIPS 203/204/205 and SP 800-208). */
#define AC_ASSUMP_H_SHA256       0x01u
#define AC_ASSUMP_H_SHAKE        0x02u
#define AC_ASSUMP_LATTICE        0x04u
#define AC_ASSUMP_H_SHA512       0x10u
#define AC_ASSUMP_CLASSICAL_DL   0x20u
#define AC_ASSUMP_CLASSICAL_FACT 0x40u

/* Versioned v2 algorithm identifiers (distinct from v1 AC_PROVIDER_ASSUMPTION indices 0..3). */
enum {
    AC_ALG_LMS_SHA256           = 1u,
    AC_ALG_LMS_SHAKE256         = 2u,
    AC_ALG_SLH_DSA_SHA2_128     = 3u, /* FIPS 205: all core funcs SHA-256 */
    AC_ALG_SLH_DSA_SHA2_192_256 = 4u, /* FIPS 205: SHA-256 + SHA-512 mix */
    AC_ALG_SLH_DSA_SHAKE        = 5u, /* FIPS 205: SHAKE256 */
    AC_ALG_ML_DSA               = 6u, /* FIPS 204: lattice + internal SHAKE128/256 */
    AC_ALG_ML_KEM_768           = 7u, /* FIPS 203: lattice + internal SHA3/SHAKE */
    AC_ALG_ECDSA_P256           = 8u,
    AC_ALG_RSA_PSS              = 9u,
    AC_ALG_HYBRID_MLDSA_ECDSA   = 10u /* RFC 10073/10082: union of component assumptions */
};

/* Returns the device-derived assumption bitmask for a v2 alg_id, or 0 for unknown IDs. */
uint32_t ac_provider_v2_assumption(uint16_t alg_id);

/* Verify-only W2 ops table backed by src/prototypes/c/lms.c (RFC 8554 SHA-256/M32, H5/H10 x W4/W8). */
extern const ac_sig_ops_t AC_SIG_OPS_LMS_SHA256;

#endif
