/* Pure C99 C2SP signed-note / tlog-checkpoint / tlog-cosignature parser and verifier.
 * Zero heap allocation, zero I/O, zero mutable globals, zero recursion. */
#include "ac_c2sp.h"
#include "prototypes/c/sha256.h"
#include <string.h>

static int eq_bytes_ct(const uint8_t *a, const uint8_t *b, size_t n) {
    uint8_t d = 0u;
    for (size_t i = 0; i < n; i++) d |= (uint8_t)(a[i] ^ b[i]);
    return d == 0u;
}

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
    if (c >= 'a' && c <= 'z') return (int)(c - 'a' + 26);
    if (c >= '0' && c <= '9') return (int)(c - '0' + 52);
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int ac_c2sp_b64_decode(const char *src, size_t src_len,
                       uint8_t *dst, size_t dst_cap, size_t *out_len) {
    if (!src || !dst || !out_len) return AC_C2SP_E_BASE64;
    if ((src_len % 4u) != 0u) return AC_C2SP_E_BASE64;
    size_t o = 0u;
    for (size_t i = 0u; i < src_len; i += 4u) {
        unsigned char c0 = (unsigned char)src[i];
        unsigned char c1 = (unsigned char)src[i + 1u];
        unsigned char c2 = (unsigned char)src[i + 2u];
        unsigned char c3 = (unsigned char)src[i + 3u];
        int v0 = b64_val(c0);
        int v1 = b64_val(c1);
        if (v0 < 0 || v1 < 0) return AC_C2SP_E_BASE64;
        int pad2 = (c2 == '=');
        int pad3 = (c3 == '=');
        if (pad2 && !pad3) return AC_C2SP_E_BASE64;
        if ((pad2 || pad3) && (i + 4u != src_len)) return AC_C2SP_E_BASE64;

        if (o >= dst_cap) return AC_C2SP_E_RANGE;
        dst[o++] = (uint8_t)(((unsigned)v0 << 2) | ((unsigned)v1 >> 4));
        if (pad2) {
            if ((v1 & 0x0f) != 0) return AC_C2SP_E_BASE64; /* non-canonical padding */
        } else {
            int v2 = b64_val(c2);
            if (v2 < 0) return AC_C2SP_E_BASE64;
            if (o >= dst_cap) return AC_C2SP_E_RANGE;
            dst[o++] = (uint8_t)((((unsigned)v1 & 0x0fu) << 4) | ((unsigned)v2 >> 2));
            if (pad3) {
                if ((v2 & 0x03) != 0) return AC_C2SP_E_BASE64; /* non-canonical padding */
            } else {
                int v3 = b64_val(c3);
                if (v3 < 0) return AC_C2SP_E_BASE64;
                if (o >= dst_cap) return AC_C2SP_E_RANGE;
                dst[o++] = (uint8_t)((((unsigned)v2 & 0x03u) << 6) | (unsigned)v3);
            }
        }
    }
    *out_len = o;
    return AC_C2SP_OK;
}

void ac_c2sp_key_id(const char *name, size_t name_len,
                    uint8_t key_type,
                    const uint8_t *pubkey, size_t pubkey_len,
                    uint8_t out_id[4]) {
    sha256_ctx c;
    uint8_t nl = (uint8_t)'\n';
    uint8_t digest[32];
    sha256_init(&c);
    if (name_len > 0u) sha256_update(&c, (const uint8_t *)name, name_len);
    sha256_update(&c, &nl, 1u);
    sha256_update(&c, &key_type, 1u);
    if (pubkey_len > 0u) sha256_update(&c, pubkey, pubkey_len);
    sha256_final(&c, digest);
    memcpy(out_id, digest, 4u);
}

static int parse_canon_u64(const char *s, size_t n, uint64_t *out) {
    if (n == 0u) return AC_C2SP_E_SYNTAX;
    if (n > 1u && s[0] == '0') return AC_C2SP_E_SYNTAX; /* reject leading zeros */
    uint64_t v = 0u;
    for (size_t i = 0u; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch < '0' || ch > '9') return AC_C2SP_E_SYNTAX;
        uint64_t d = (uint64_t)(ch - '0');
        if (v > (UINT64_MAX - d) / 10u) return AC_C2SP_E_RANGE;
        v = v * 10u + d;
    }
    *out = v;
    return AC_C2SP_OK;
}

static int valid_origin(const char *s, size_t n) {
    if (n == 0u || s[0] == '/') return 0;
    for (size_t i = 0u; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c <= 0x20u || c == 0x7fu) return 0;
    }
    return 1;
}

static size_t find_char(const char *s, size_t len, char target) {
    for (size_t i = 0u; i < len; i++) {
        if (s[i] == target) return i;
    }
    return len;
}

int ac_c2sp_parse_checkpoint(const char *text, size_t text_len, ac_c2sp_checkpoint_t *out) {
    if (!text || !out || text_len < 6u) return AC_C2SP_E_SYNTAX;
    memset(out, 0, sizeof *out);

    if (text[text_len - 1u] != '\n') return AC_C2SP_E_SYNTAX;
    for (size_t i = 0u; i < text_len; i++) {
        if (text[i] == '\r' || text[i] == '\0') return AC_C2SP_E_SYNTAX;
    }

    /* Locate "\n\n" separator between note body and signature block. */
    size_t sep = text_len;
    for (size_t i = 0u; i + 1u < text_len; i++) {
        if (text[i] == '\n' && text[i + 1u] == '\n') {
            sep = i;
            break;
        }
    }
    if (sep == text_len || sep == 0u) return AC_C2SP_E_SYNTAX;

    out->body = text;
    out->body_len = sep + 1u; /* includes trailing LF of body */

    /* Line 1: origin */
    size_t l1_end = find_char(text, sep, '\n');
    if (l1_end == sep || !valid_origin(text, l1_end)) return AC_C2SP_E_SYNTAX;
    out->origin = text;
    out->origin_len = l1_end;

    /* Line 2: canonical ASCII decimal tree size */
    size_t p2 = l1_end + 1u;
    size_t l2_rel = find_char(text + p2, sep - p2, '\n');
    if (p2 + l2_rel == sep) return AC_C2SP_E_SYNTAX;
    int rc = parse_canon_u64(text + p2, l2_rel, &out->tree_size);
    if (rc != AC_C2SP_OK) return rc;

    /* Line 3: base64-encoded 32-byte RFC 9162 root hash */
    size_t p3 = p2 + l2_rel + 1u;
    size_t l3_rel = find_char(text + p3, sep - p3, '\n');
    size_t root_len = 0u;
    rc = ac_c2sp_b64_decode(text + p3, l3_rel, out->root_hash, 32u, &root_len);
    if (rc != AC_C2SP_OK) return rc;
    if (root_len != 32u) return AC_C2SP_E_RANGE;

    /* Parse signature block: lines starting with UTF-8 em dash U+2014 + space ("\xe2\x80\x94 "). */
    size_t sp = sep + 2u;
    size_t sig_end = text_len - 1u; /* exclude final LF */
    if (sp >= sig_end) return AC_C2SP_E_SYNTAX;

    while (sp < sig_end) {
        if (out->n_sigs >= AC_C2SP_MAX_SIGS) return AC_C2SP_E_RANGE;
        size_t line_rel = find_char(text + sp, sig_end - sp, '\n');
        const char *line = text + sp;
        if (line_rel < 6u) return AC_C2SP_E_SYNTAX;
        if ((unsigned char)line[0] != 0xe2u ||
            (unsigned char)line[1] != 0x80u ||
            (unsigned char)line[2] != 0x94u ||
            line[3] != ' ') {
            return AC_C2SP_E_SYNTAX;
        }
        const char *rest = line + 4u;
        size_t rest_len = line_rel - 4u;
        size_t space = find_char(rest, rest_len, ' ');
        if (space == 0u || space >= rest_len - 1u) return AC_C2SP_E_SYNTAX;
        const char *b64 = rest + space + 1u;
        size_t b64_len = rest_len - space - 1u;
        if (find_char(b64, b64_len, ' ') != b64_len) return AC_C2SP_E_SYNTAX;

        uint8_t raw[4u + AC_C2SP_MAX_SIG_BYTES];
        size_t raw_len = 0u;
        rc = ac_c2sp_b64_decode(b64, b64_len, raw, sizeof raw, &raw_len);
        if (rc != AC_C2SP_OK) return rc;
        if (raw_len < 5u) return AC_C2SP_E_RANGE;

        ac_c2sp_sig_t *s = &out->sigs[out->n_sigs++];
        s->name = rest;
        s->name_len = space;
        memcpy(s->key_id, raw, 4u);
        s->payload_len = raw_len - 4u;
        memcpy(s->payload, raw + 4u, s->payload_len);

        sp += line_rel + 1u;
    }

    return (out->n_sigs > 0u) ? AC_C2SP_OK : AC_C2SP_E_SYNTAX;
}

static size_t fmt_u64(uint64_t v, char buf[24]) {
    char tmp[24];
    size_t n = 0u;
    if (v == 0u) {
        buf[0] = '0';
        return 1u;
    }
    while (v > 0u) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    for (size_t i = 0u; i < n; i++) buf[i] = tmp[n - 1u - i];
    return n;
}

int ac_c2sp_format_cosig_msg(uint64_t timestamp,
                             const char *body, size_t body_len,
                             uint8_t *out, size_t out_cap, size_t *out_len) {
    static const char pfx[] = "cosignature/v1\ntime ";
    const size_t pfx_len = sizeof pfx - 1u;
    if (!body || !out || !out_len) return AC_C2SP_E_SYNTAX;
    char ts_buf[24];
    size_t ts_len = fmt_u64(timestamp, ts_buf);
    if (pfx_len + ts_len + 1u + body_len > out_cap) return AC_C2SP_E_RANGE;

    size_t o = 0u;
    memcpy(out + o, pfx, pfx_len); o += pfx_len;
    memcpy(out + o, ts_buf, ts_len); o += ts_len;
    out[o++] = (uint8_t)'\n';
    memcpy(out + o, body, body_len); o += body_len;
    *out_len = o;
    return AC_C2SP_OK;
}

static void put_be16(uint8_t *o, uint16_t v) {
    o[0] = (uint8_t)(v >> 8);
    o[1] = (uint8_t)v;
}

static void put_be64(uint8_t *o, uint64_t v) {
    o[0] = (uint8_t)(v >> 56);
    o[1] = (uint8_t)(v >> 48);
    o[2] = (uint8_t)(v >> 40);
    o[3] = (uint8_t)(v >> 32);
    o[4] = (uint8_t)(v >> 24);
    o[5] = (uint8_t)(v >> 16);
    o[6] = (uint8_t)(v >> 8);
    o[7] = (uint8_t)v;
}

static int format_mldsa44_subtree(const char *cosigner, size_t cosigner_len,
                                  const char *origin, size_t origin_len,
                                  uint64_t timestamp, uint64_t tree_size,
                                  const uint8_t root_hash[32],
                                  uint8_t *out, size_t out_cap, size_t *out_len) {
    static const char pfx[] = "c2sp-mldsa44-subtree/v1\n";
    const size_t pfx_len = sizeof pfx - 1u;
    if (!cosigner || !origin || !root_hash || !out || !out_len) return AC_C2SP_E_SYNTAX;
    if (cosigner_len > 65535u || origin_len > 65535u) return AC_C2SP_E_RANGE;
    size_t need = pfx_len + 2u + cosigner_len + 2u + origin_len + 16u + 32u;
    if (need > out_cap) return AC_C2SP_E_RANGE;
    size_t o = 0u;
    memcpy(out + o, pfx, pfx_len); o += pfx_len;
    put_be16(out + o, (uint16_t)cosigner_len); o += 2u;
    memcpy(out + o, cosigner, cosigner_len); o += cosigner_len;
    put_be16(out + o, (uint16_t)origin_len); o += 2u;
    memcpy(out + o, origin, origin_len); o += origin_len;
    put_be64(out + o, timestamp); o += 8u;
    put_be64(out + o, tree_size); o += 8u;
    memcpy(out + o, root_hash, 32u); o += 32u;
    *out_len = o;
    return AC_C2SP_OK;
}

static uint64_t get_be64(const uint8_t *p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48)
         | ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32)
         | ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16)
         | ((uint64_t)p[6] << 8)  | (uint64_t)p[7];
}

int ac_c2sp_verify_cosignatures(const ac_c2sp_checkpoint_t *ckpt,
                                const ac_c2sp_witness_t *witnesses, size_t n_witnesses,
                                const ac_sig_ops_t *sig_ops, void *ops_ctx,
                                size_t min_witnesses,
                                size_t *out_verified) {
    if (out_verified) *out_verified = 0u;
    if (!ckpt || !witnesses || !sig_ops || !sig_ops->verify) return AC_C2SP_E_SIG;
    if (ckpt->n_sigs > AC_C2SP_MAX_SIGS) return AC_C2SP_E_RANGE;

    uint8_t seen_pkh[AC_C2SP_MAX_SIGS][32];
    size_t verified = 0u;

    for (size_t i = 0u; i < ckpt->n_sigs; i++) {
        const ac_c2sp_sig_t *s = &ckpt->sigs[i];
        if (s->payload_len < 9u) continue;

        const ac_c2sp_witness_t *w = NULL;
        for (size_t j = 0u; j < n_witnesses; j++) {
            if (witnesses[j].name &&
                witnesses[j].name_len == s->name_len &&
                memcmp(witnesses[j].name, s->name, s->name_len) == 0) {
                w = &witnesses[j];
                break;
            }
        }
        if (!w || !w->pubkey || w->pubkey_len == 0u) continue;

        uint8_t expect_id[4];
        ac_c2sp_key_id(w->name, w->name_len, w->key_type, w->pubkey, w->pubkey_len, expect_id);
        if (!eq_bytes_ct(expect_id, s->key_id, 4u)) continue;

        if (w->key_type == AC_C2SP_TYPE_ED25519_COSIG && s->payload_len != 8u + 64u) continue;
        if (w->key_type == AC_C2SP_TYPE_MLDSA44_COSIG && s->payload_len != 8u + 2420u) continue;

        uint64_t ts = get_be64(s->payload);
        uint8_t msg[AC_C2SP_MAX_MSG_BYTES];
        size_t msg_len = 0u;
        int mrc;
        if (w->key_type == AC_C2SP_TYPE_MLDSA44_COSIG) {
            mrc = format_mldsa44_subtree(w->name, w->name_len, ckpt->origin, ckpt->origin_len,
                                         ts, ckpt->tree_size, ckpt->root_hash,
                                         msg, sizeof msg, &msg_len);
        } else {
            mrc = ac_c2sp_format_cosig_msg(ts, ckpt->body, ckpt->body_len,
                                           msg, sizeof msg, &msg_len);
        }
        if (mrc != AC_C2SP_OK) continue;
        if (sig_ops->verify(ops_ctx, w->pubkey, w->pubkey_len,
                            msg, msg_len, s->payload + 8u, s->payload_len - 8u) != 0) {
            continue;
        }

        /* Prevent Sybil witness aliasing by deduplicating SHA-256(pubkey). */
        sha256_ctx hc;
        uint8_t pkh[32];
        sha256_init(&hc);
        sha256_update(&hc, w->pubkey, w->pubkey_len);
        sha256_final(&hc, pkh);

        int dup = 0;
        for (size_t k = 0u; k < verified; k++) {
            if (eq_bytes_ct(seen_pkh[k], pkh, 32u)) dup = 1;
        }
        if (dup) continue;
        memcpy(seen_pkh[verified++], pkh, 32u);
    }

    if (out_verified) *out_verified = verified;
    return (verified >= min_witnesses) ? AC_C2SP_OK : AC_C2SP_E_QUORUM;
}
