/* Strict, bounded, allocation-free, recursion-free RFC 8949 section 4.2.1 canonical CBOR decoder
 * and AC1 transition-bundle projection into ac_bundle_t / ac_msg_t (Slice 2).
 *
 * Rejects:
 *   - truncated inputs and trailing bytes
 *   - indefinite-length items (ai == 31) and reserved additional info (28..30)
 *   - non-minimal integer encodings
 *   - floats, simple values (major 7), and tags (major 6)
 *   - duplicate, unsorted, or unknown map keys
 *   - non-canonical unused fields inside the projected ac_msg_t
 *
 * Wire schema (matches models/wire_format.py encode_ac1_bundle):
 *   ac1-bundle = {
 *     1: 2,                               ; format version
 *     2: bstr .size 70,                   ; canonical AC1 tx bytes (ac_canonical_tx_bytes)
 *     3: bstr,                            ; action payload (optional context, zero-copy)
 *     4: [* [uint .le 7, bstr, bstr]],    ; evidence: [atom, pk, sig]
 *     5: [* ac1-receipt],                 ; 0..AC_MAX_RECEIPTS receipts
 *     ? 6: uint .le 1                     ; optional presence hint (never authoritative alone)
 *   }
 *   ac1-receipt = {
 *     1: uint (u32 log_id),
 *     2: uint (u32 operator_id),
 *     3: uint (u64 leaf_index),
 *     4: uint (u64 tree_size),
 *     5: bstr .size 32 (root_hash),
 *     6: [* bstr .size 32] (audit path),
 *     7: bstr .size 56 (canonical AC1_CKPT),
 *     8: bstr (log_pk),
 *     9: bstr (log_sig)
 *   } */
#ifndef AC_CBOR_H
#define AC_CBOR_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

#define AC_CBOR_MAX_EVD 8u

enum {
    AC_CBOR_OK      =  0,
    AC_CBOR_E_TRUNC = -1,
    AC_CBOR_E_CANON = -2, /* non-canonical integer, indefinite length, unsorted/dup key */
    AC_CBOR_E_TYPE  = -3, /* unexpected major type or field type */
    AC_CBOR_E_RANGE = -4, /* value, array length, or key out of range */
    AC_CBOR_E_TRAIL = -5  /* trailing bytes after root object */
};

typedef struct {
    ac_evd_item_t evd[AC_CBOR_MAX_EVD];
    ac_receipt_t  rcpt[AC_MAX_RECEIPTS];
    uint8_t       paths[AC_MAX_RECEIPTS][AC_MERKLE_MAX_PATH][32];
} ac_cbor_scratch_t;

typedef struct {
    const uint8_t *payload;
    size_t         payload_len;
} ac_cbor_meta_t;

/* Decode a canonical CBOR AC1 bundle into `out_bundle` (using `scratch` for arrays, zero-copy
 * pointers into `buf` for pk/sig/checkpoint/payload). Returns AC_CBOR_OK or negative error. */
int ac_cbor_decode_bundle(const uint8_t *buf, size_t len,
                          ac_bundle_t *out_bundle,
                          ac_cbor_scratch_t *scratch,
                          ac_cbor_meta_t *meta);

#endif
