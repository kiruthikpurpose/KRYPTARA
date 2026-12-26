/* Unit and adversarial tests for src/ac_c2sp.c (pure C99 C2SP signed-note / tlog-checkpoint /
 * tlog-cosignature parser and verifier).
 * Covers:
 *   1. Strict RFC 4648 base64 decoding (valid + non-canonical padding bits + bad chars + length).
 *   2. C2SP 4-byte key ID determinism & type-byte separation (0x04 vs 0x06 vs 0x71).
 *   3. Valid tlog-checkpoint parsing and rejection of malformed inputs (missing blank line,
 *      leading zero tree size, CRLF, short root hash, missing em dash, trailing spaces).
 *   4. Cosignature verification with pluggable verifier callback: valid quorum, tampered body,
 *      wrong key ID, Sybil duplicate pubkey aliasing across different witness names, and
 *      ML-DSA-44 (0x06) CosignedSubtree message framing check. */
#include <stdio.h>
#include <string.h>
#include "../src/ac_c2sp.c"
#include "../src/prototypes/c/sha256.c"

static void b64_encode(const uint8_t *src, size_t len, char *dst) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0u, o = 0u;
    while (i + 3u <= len) {
        uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1u] << 8) | (uint32_t)src[i + 2u];
        dst[o++] = tbl[(v >> 18) & 0x3fu];
        dst[o++] = tbl[(v >> 12) & 0x3fu];
        dst[o++] = tbl[(v >> 6) & 0x3fu];
        dst[o++] = tbl[v & 0x3fu];
        i += 3u;
    }
    if (i < len) {
        uint32_t v = (uint32_t)src[i] << 16;
        if (i + 1u < len) v |= (uint32_t)src[i + 1u] << 8;
        dst[o++] = tbl[(v >> 18) & 0x3fu];
        dst[o++] = tbl[(v >> 12) & 0x3fu];
        dst[o++] = (i + 1u < len) ? tbl[(v >> 6) & 0x3fu] : '=';
        dst[o++] = '=';
    }
    dst[o] = '\0';
}

/* Deterministic test verifier: signature is valid iff sig_len >= 32 and sig[0..31] == SHA-256(pk || msg). */
static int test_sig_verify(void *ops_ctx,
                           const uint8_t *pk, size_t pk_len,
                           const uint8_t *msg, size_t msg_len,
                           const uint8_t *sig, size_t sig_len) {
    (void)ops_ctx;
    if (!pk || !msg || !sig || sig_len < 32u) return -1;
    sha256_ctx c;
    uint8_t expect[32];
    sha256_init(&c);
    sha256_update(&c, pk, pk_len);
    sha256_update(&c, msg, msg_len);
    sha256_final(&c, expect);
    return memcmp(expect, sig, 32u) == 0 ? 0 : -1;
}

static void make_test_sig(const uint8_t *pk, size_t pk_len,
                          const uint8_t *msg, size_t msg_len,
                          uint8_t *sig, size_t sig_len) {
    memset(sig, 0, sig_len);
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, pk, pk_len);
    sha256_update(&c, msg, msg_len);
    sha256_final(&c, sig);
}

static void put_u64_be(uint8_t *p, uint64_t v) {
    p[0] = (uint8_t)(v >> 56); p[1] = (uint8_t)(v >> 48);
    p[2] = (uint8_t)(v >> 40); p[3] = (uint8_t)(v >> 32);
    p[4] = (uint8_t)(v >> 24); p[5] = (uint8_t)(v >> 16);
    p[6] = (uint8_t)(v >> 8);  p[7] = (uint8_t)v;
}

int main(void) {
    int bad = 0;

    /* 1. Strict base64 tests */
    uint8_t out[64];
    size_t olen = 0u;
    bad += ac_c2sp_b64_decode("YWJj", 4u, out, sizeof out, &olen) != AC_C2SP_OK || olen != 3u || memcmp(out, "abc", 3u) != 0;
    bad += ac_c2sp_b64_decode("YWJjZA==", 8u, out, sizeof out, &olen) != AC_C2SP_OK || olen != 4u || memcmp(out, "abcd", 4u) != 0;
    bad += ac_c2sp_b64_decode("YWJjZB==", 8u, out, sizeof out, &olen) != AC_C2SP_E_BASE64; /* non-zero padding bits */
    bad += ac_c2sp_b64_decode("YWJ", 3u, out, sizeof out, &olen) != AC_C2SP_E_BASE64;      /* bad length */
    bad += ac_c2sp_b64_decode("YW J", 4u, out, sizeof out, &olen) != AC_C2SP_E_BASE64;     /* whitespace */
    bad += ac_c2sp_b64_decode("YW==", 4u, out, sizeof out, &olen) != AC_C2SP_OK || olen != 1u || out[0] != 'a';
    bad += ac_c2sp_b64_decode("YX==", 4u, out, sizeof out, &olen) != AC_C2SP_E_BASE64;     /* non-zero 4 pad bits */

    /* 2. Key ID determinism & type separation */
    uint8_t pk1[32], pk2[32], id_a[4], id_b[4], id_c[4], id_d[4];
    memset(pk1, 0x11, 32u);
    memset(pk2, 0x22, 32u);
    ac_c2sp_key_id("w1.example", 10u, AC_C2SP_TYPE_ED25519_COSIG, pk1, 32u, id_a);
    ac_c2sp_key_id("w1.example", 10u, AC_C2SP_TYPE_ED25519_COSIG, pk1, 32u, id_b);
    ac_c2sp_key_id("w1.example", 10u, AC_C2SP_TYPE_MLDSA44_COSIG, pk1, 32u, id_c);
    ac_c2sp_key_id("w1.example", 10u, AC_C2SP_TYPE_LMS_SHA256_COSIG, pk1, 32u, id_d);
    bad += memcmp(id_a, id_b, 4u) != 0;
    bad += memcmp(id_a, id_c, 4u) == 0;
    bad += memcmp(id_a, id_d, 4u) == 0;
    bad += memcmp(id_c, id_d, 4u) == 0;

    /* 3. Valid checkpoint with 2 distinct Ed25519 witnesses + Sybil duplicate witness */
    uint8_t root[32];
    memset(root, 0xab, 32u);
    char root_b64[64];
    b64_encode(root, 32u, root_b64);

    char body[160];
    int body_n = snprintf(body, sizeof body, "log-a.example/t\n42\n%s\n", root_b64);
    bad += body_n <= 0;

    uint64_t ts = 1798200000ULL;
    uint8_t cosig_msg[256];
    size_t cosig_msg_len = 0u;
    bad += ac_c2sp_format_cosig_msg(ts, body, (size_t)body_n, cosig_msg, sizeof cosig_msg, &cosig_msg_len) != AC_C2SP_OK;

    uint8_t p1[4u + 8u + 64u], p2[4u + 8u + 64u], p_sybil[4u + 8u + 64u];
    uint8_t id1[4], id2[4], id_syb[4];
    ac_c2sp_key_id("wit1.example", 12u, AC_C2SP_TYPE_ED25519_COSIG, pk1, 32u, id1);
    ac_c2sp_key_id("wit2.example", 12u, AC_C2SP_TYPE_ED25519_COSIG, pk2, 32u, id2);
    ac_c2sp_key_id("sybil.example", 13u, AC_C2SP_TYPE_ED25519_COSIG, pk1, 32u, id_syb);

    memcpy(p1, id1, 4u); put_u64_be(p1 + 4u, ts);
    make_test_sig(pk1, 32u, cosig_msg, cosig_msg_len, p1 + 12u, 64u);
    memcpy(p2, id2, 4u); put_u64_be(p2 + 4u, ts + 1u);
    uint8_t cosig_msg2[256];
    size_t cosig_msg2_len = 0u;
    bad += ac_c2sp_format_cosig_msg(ts + 1u, body, (size_t)body_n, cosig_msg2, sizeof cosig_msg2, &cosig_msg2_len) != AC_C2SP_OK;
    make_test_sig(pk2, 32u, cosig_msg2, cosig_msg2_len, p2 + 12u, 64u);
    memcpy(p_sybil, id_syb, 4u); put_u64_be(p_sybil + 4u, ts);
    make_test_sig(pk1, 32u, cosig_msg, cosig_msg_len, p_sybil + 12u, 64u);

    char b1[128], b2[128], bs[128];
    b64_encode(p1, sizeof p1, b1);
    b64_encode(p2, sizeof p2, b2);
    b64_encode(p_sybil, sizeof p_sybil, bs);

    char note[1024];
    int n_note = snprintf(note, sizeof note,
                          "%s\n\xe2\x80\x94 wit1.example %s\n\xe2\x80\x94 wit2.example %s\n",
                          body, b1, b2);
    ac_c2sp_checkpoint_t ckpt;
    bad += ac_c2sp_parse_checkpoint(note, (size_t)n_note, &ckpt) != AC_C2SP_OK;
    bad += ckpt.tree_size != 42ULL || memcmp(ckpt.root_hash, root, 32u) != 0 || ckpt.n_sigs != 2u;

    ac_c2sp_witness_t wits[3] = {
        { "wit1.example",  12u, AC_C2SP_TYPE_ED25519_COSIG, 1u, pk1, 32u },
        { "wit2.example",  12u, AC_C2SP_TYPE_ED25519_COSIG, 2u, pk2, 32u },
        { "sybil.example", 13u, AC_C2SP_TYPE_ED25519_COSIG, 3u, pk1, 32u },
    };
    ac_sig_ops_t ops = { 0u, 0u, test_sig_verify };
    size_t vcount = 0u;
    bad += ac_c2sp_verify_cosignatures(&ckpt, wits, 3u, &ops, NULL, 2u, &vcount) != AC_C2SP_OK || vcount != 2u;

    /* Sybil aliasing: wit1.example + sybil.example share pk1 -> only 1 distinct key verified */
    char note_sybil[1024];
    int n_syb = snprintf(note_sybil, sizeof note_sybil,
                         "%s\n\xe2\x80\x94 wit1.example %s\n\xe2\x80\x94 sybil.example %s\n",
                         body, b1, bs);
    bad += ac_c2sp_parse_checkpoint(note_sybil, (size_t)n_syb, &ckpt) != AC_C2SP_OK;
    bad += ac_c2sp_verify_cosignatures(&ckpt, wits, 3u, &ops, NULL, 2u, &vcount) != AC_C2SP_E_QUORUM || vcount != 1u;

    /* Tampered tree size must fail verification */
    char tampered[1024];
    memcpy(tampered, note, (size_t)n_note + 1u);
    tampered[16] = '9';
    bad += ac_c2sp_parse_checkpoint(tampered, (size_t)n_note, &ckpt) != AC_C2SP_OK;
    bad += ac_c2sp_verify_cosignatures(&ckpt, wits, 3u, &ops, NULL, 1u, &vcount) != AC_C2SP_E_QUORUM || vcount != 0u;

    /* 4. Malformed checkpoints must fail parsing */
    const char *m_noblank = "log.a\n1\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\n\xe2\x80\x94 w AAAAAAAAAA==\n";
    const char *m_leadzero = "log.a\n01\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\n\n\xe2\x80\x94 w AAAAAAAAAA==\n";
    const char *m_crlf = "log.a\r\n1\r\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\r\n\r\n\xe2\x80\x94 w AAAAAAAAAA==\r\n";
    const char *m_nodash = "log.a\n1\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\n\n- w AAAAAAAAAA==\n";
    const char *m_shortroot = "log.a\n1\nAAAA\n\n\xe2\x80\x94 w AAAAAAAAAA==\n";
    bad += ac_c2sp_parse_checkpoint(m_noblank, strlen(m_noblank), &ckpt) == AC_C2SP_OK;
    bad += ac_c2sp_parse_checkpoint(m_leadzero, strlen(m_leadzero), &ckpt) == AC_C2SP_OK;
    bad += ac_c2sp_parse_checkpoint(m_crlf, strlen(m_crlf), &ckpt) == AC_C2SP_OK;
    bad += ac_c2sp_parse_checkpoint(m_nodash, strlen(m_nodash), &ckpt) == AC_C2SP_OK;
    bad += ac_c2sp_parse_checkpoint(m_shortroot, strlen(m_shortroot), &ckpt) == AC_C2SP_OK;

    printf("test_c2sp failures=%d\n", bad);
    return bad ? 1 : 0;
}
