/* Pure C99 C2SP signed-note / tlog-checkpoint / tlog-cosignature parser and verifier.
 * Zero heap allocation, zero I/O, zero mutable globals, zero recursion.
 * Mirrors models/c2sp_checkpoint.py for constrained W2 gateways that ingest text checkpoints
 * directly instead of canonical binary AC1_CKPT frames.
 *
 * Supported key types:
 *   0x01  Ed25519 log key
 *   0x04  Ed25519 timestamped witness cosignature (8-byte BE ts + 64-byte sig)
 *   0x06  ML-DSA-44 witness cosignature (8-byte BE ts + 2420-byte sig)
 *   0x71  Local Proposed LMS-SHA256 witness cosignature (NOT IANA/C2SP-assigned) */
#ifndef AC_C2SP_H
#define AC_C2SP_H
#include <stddef.h>
#include <stdint.h>
#include "ac_evidence.h"

#define AC_C2SP_TYPE_ED25519_LOG     0x01u
#define AC_C2SP_TYPE_ED25519_COSIG   0x04u
#define AC_C2SP_TYPE_MLDSA44_COSIG   0x06u
#define AC_C2SP_TYPE_LMS_SHA256_COSIG 0x71u

#define AC_C2SP_MAX_SIGS             8u
#define AC_C2SP_MAX_SIG_BYTES        2560u
#define AC_C2SP_MAX_MSG_BYTES        512u

enum {
    AC_C2SP_OK        =  0,
    AC_C2SP_E_SYNTAX  = -1,
    AC_C2SP_E_BASE64  = -2,
    AC_C2SP_E_RANGE   = -3,
    AC_C2SP_E_SIG     = -4,
    AC_C2SP_E_QUORUM  = -5
};

typedef struct {
    const char    *name;
    size_t         name_len;
    uint8_t        key_id[4];
    uint8_t        payload[AC_C2SP_MAX_SIG_BYTES];
    size_t         payload_len;
} ac_c2sp_sig_t;

typedef struct {
    const char    *body;
    size_t         body_len;
    const char    *origin;
    size_t         origin_len;
    uint64_t       tree_size;
    uint8_t        root_hash[32];
    size_t         n_sigs;
    ac_c2sp_sig_t  sigs[AC_C2SP_MAX_SIGS];
} ac_c2sp_checkpoint_t;

typedef struct {
    const char    *name;
    size_t         name_len;
    uint8_t        key_type;
    uint32_t       operator_id;
    const uint8_t *pubkey;
    size_t         pubkey_len;
} ac_c2sp_witness_t;

/* Compute C2SP 4-byte key ID: SHA-256(name || '\n' || key_type || pubkey)[:4]. */
void ac_c2sp_key_id(const char *name, size_t name_len,
                    uint8_t key_type,
                    const uint8_t *pubkey, size_t pubkey_len,
                    uint8_t out_id[4]);

/* Strict RFC 4648 base64 decode (rejects whitespace, bad chars, and non-zero padding bits). */
int ac_c2sp_b64_decode(const char *src, size_t src_len,
                       uint8_t *dst, size_t dst_cap, size_t *out_len);

/* Parse a C2SP signed-note containing a tlog-checkpoint into `out`.
 * `text` must remain alive while `out->body`, `out->origin`, and `out->sigs[i].name` are read. */
int ac_c2sp_parse_checkpoint(const char *text, size_t text_len, ac_c2sp_checkpoint_t *out);

/* Build C2SP cosignature/v1 message: "cosignature/v1\ntime <ts>\n<body>". */
int ac_c2sp_format_cosig_msg(uint64_t timestamp,
                             const char *body, size_t body_len,
                             uint8_t *out, size_t out_cap, size_t *out_len);

/* Verify witness cosignatures in `ckpt` against `witnesses` using pluggable `sig_ops`.
 * Deduplicates witness names and SHA-256(pubkey) to prevent Sybil witness aliasing.
 * Returns AC_C2SP_OK iff at least `min_witnesses` distinct witnesses verify. */
int ac_c2sp_verify_cosignatures(const ac_c2sp_checkpoint_t *ckpt,
                                const ac_c2sp_witness_t *witnesses, size_t n_witnesses,
                                const ac_sig_ops_t *sig_ops, void *ops_ctx,
                                size_t min_witnesses,
                                size_t *out_verified);

#endif
