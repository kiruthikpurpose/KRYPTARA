/* Strict RFC 8949 section 4.2.1 canonical CBOR decoder and AC1 bundle projection.
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#include "ac_cbor.h"
#include <string.h>

typedef struct {
    const uint8_t *buf;
    size_t         len;
    size_t         pos;
} cbor_cur_t;

static int cur_need(const cbor_cur_t *c, size_t n) {
    return n <= c->len - c->pos;
}

static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* Read CBOR initial byte + canonical integer argument. Rejects reserved ai, indefinite lengths,
 * and non-minimal encodings. */
static int read_head(cbor_cur_t *c, uint8_t *major, uint64_t *val) {
    if (!cur_need(c, 1)) return AC_CBOR_E_TRUNC;
    uint8_t b = c->buf[c->pos++];
    *major = (uint8_t)(b >> 5);
    uint8_t ai = (uint8_t)(b & 0x1fu);

    if (ai < 24u) {
        *val = ai;
        return AC_CBOR_OK;
    }
    if (ai == 24u) {
        if (!cur_need(c, 1)) return AC_CBOR_E_TRUNC;
        uint64_t v = c->buf[c->pos++];
        if (v < 24u) return AC_CBOR_E_CANON;
        *val = v;
        return AC_CBOR_OK;
    }
    if (ai == 25u) {
        if (!cur_need(c, 2)) return AC_CBOR_E_TRUNC;
        uint64_t v = ((uint64_t)c->buf[c->pos] << 8) | (uint64_t)c->buf[c->pos + 1];
        c->pos += 2;
        if (v < 256u) return AC_CBOR_E_CANON;
        *val = v;
        return AC_CBOR_OK;
    }
    if (ai == 26u) {
        if (!cur_need(c, 4)) return AC_CBOR_E_TRUNC;
        uint64_t v = ((uint64_t)c->buf[c->pos] << 24)
                   | ((uint64_t)c->buf[c->pos + 1] << 16)
                   | ((uint64_t)c->buf[c->pos + 2] << 8)
                   | (uint64_t)c->buf[c->pos + 3];
        c->pos += 4;
        if (v < 65536u) return AC_CBOR_E_CANON;
        *val = v;
        return AC_CBOR_OK;
    }
    if (ai == 27u) {
        if (!cur_need(c, 8)) return AC_CBOR_E_TRUNC;
        uint64_t v = ((uint64_t)c->buf[c->pos] << 56)
                   | ((uint64_t)c->buf[c->pos + 1] << 48)
                   | ((uint64_t)c->buf[c->pos + 2] << 40)
                   | ((uint64_t)c->buf[c->pos + 3] << 32)
                   | ((uint64_t)c->buf[c->pos + 4] << 24)
                   | ((uint64_t)c->buf[c->pos + 5] << 16)
                   | ((uint64_t)c->buf[c->pos + 6] << 8)
                   | (uint64_t)c->buf[c->pos + 7];
        c->pos += 8;
        if (v < 0x100000000ULL) return AC_CBOR_E_CANON;
        *val = v;
        return AC_CBOR_OK;
    }
    return AC_CBOR_E_CANON; /* ai in 28..31 (reserved or indefinite) */
}

static int read_uint(cbor_cur_t *c, uint64_t *out) {
    uint8_t mj = 0;
    int rc = read_head(c, &mj, out);
    if (rc != AC_CBOR_OK) return rc;
    if (mj != 0u) return AC_CBOR_E_TYPE;
    return AC_CBOR_OK;
}

static int read_bstr(cbor_cur_t *c, const uint8_t **out_p, size_t *out_n) {
    uint8_t mj = 0;
    uint64_t n = 0;
    int rc = read_head(c, &mj, &n);
    if (rc != AC_CBOR_OK) return rc;
    if (mj != 2u) return AC_CBOR_E_TYPE;
    if (n > (uint64_t)(c->len - c->pos)) return AC_CBOR_E_TRUNC;
    *out_p = c->buf + c->pos;
    *out_n = (size_t)n;
    c->pos += (size_t)n;
    return AC_CBOR_OK;
}

static int read_array_len(cbor_cur_t *c, uint64_t *out_n) {
    uint8_t mj = 0;
    int rc = read_head(c, &mj, out_n);
    if (rc != AC_CBOR_OK) return rc;
    if (mj != 4u) return AC_CBOR_E_TYPE;
    return AC_CBOR_OK;
}

static int read_map_len(cbor_cur_t *c, uint64_t *out_n) {
    uint8_t mj = 0;
    int rc = read_head(c, &mj, out_n);
    if (rc != AC_CBOR_OK) return rc;
    if (mj != 5u) return AC_CBOR_E_TYPE;
    return AC_CBOR_OK;
}

/* Read canonical ascending small unsigned map key (keys 1..9 encode in 1 byte so numeric order
 * equals RFC 8949 encoded-byte order). */
static int read_next_key(cbor_cur_t *c, int have_prev, uint64_t prev, uint64_t *out_k) {
    uint64_t k = 0;
    int rc = read_uint(c, &k);
    if (rc != AC_CBOR_OK) return rc;
    if (k == 0 || k > 23u) return AC_CBOR_E_RANGE;
    if (have_prev && k <= prev) return AC_CBOR_E_CANON; /* unsorted or duplicate */
    *out_k = k;
    return AC_CBOR_OK;
}

static void parse_tx_70(const uint8_t tx[AC_TX_CANON_LEN], ac_msg_t *m) {
    memset(m, 0, sizeof *m);
    m->kind = tx[0];
    m->action = tx[1];
    m->evidence = tx[2];
    m->atom = tx[3];
    m->bundle = tx[4];
    m->tier = tx[5];
    memcpy(m->digest, tx + 6, 32);
    for (unsigned i = 0; i < 8; i++) {
        m->table.w[i] = get_le32(tx + 38 + 4u * i);
    }
}

static int decode_evidence_array(cbor_cur_t *c, ac_evd_item_t out[AC_CBOR_MAX_EVD], uint8_t *out_n) {
    uint64_t n = 0;
    int rc = read_array_len(c, &n);
    if (rc != AC_CBOR_OK) return rc;
    if (n > AC_CBOR_MAX_EVD) return AC_CBOR_E_RANGE;
    for (uint64_t i = 0; i < n; i++) {
        uint64_t elen = 0;
        rc = read_array_len(c, &elen);
        if (rc != AC_CBOR_OK) return rc;
        if (elen != 3u) return AC_CBOR_E_RANGE;
        uint64_t atom = 0;
        rc = read_uint(c, &atom);
        if (rc != AC_CBOR_OK) return rc;
        if (atom >= 8u) return AC_CBOR_E_RANGE;
        const uint8_t *pk = NULL, *sig = NULL;
        size_t pk_len = 0, sig_len = 0;
        rc = read_bstr(c, &pk, &pk_len);
        if (rc != AC_CBOR_OK) return rc;
        rc = read_bstr(c, &sig, &sig_len);
        if (rc != AC_CBOR_OK) return rc;
        out[i].atom = (uint8_t)atom;
        out[i].pk = pk;
        out[i].pk_len = pk_len;
        out[i].sig = sig;
        out[i].sig_len = sig_len;
    }
    *out_n = (uint8_t)n;
    return AC_CBOR_OK;
}

static int decode_receipt(cbor_cur_t *c, ac_receipt_t *r, uint8_t path_buf[AC_MERKLE_MAX_PATH][32]) {
    memset(r, 0, sizeof *r);
    uint64_t mlen = 0;
    int rc = read_map_len(c, &mlen);
    if (rc != AC_CBOR_OK) return rc;
    if (mlen != 9u) return AC_CBOR_E_RANGE;

    uint64_t prev = 0;
    for (uint64_t i = 0; i < 9u; i++) {
        uint64_t k = 0;
        rc = read_next_key(c, i > 0, prev, &k);
        if (rc != AC_CBOR_OK) return rc;
        prev = k;
        if (k != i + 1u) return AC_CBOR_E_RANGE;

        if (k == 1u) {
            uint64_t v = 0;
            rc = read_uint(c, &v);
            if (rc != AC_CBOR_OK) return rc;
            if (v > UINT32_MAX) return AC_CBOR_E_RANGE;
            r->log_id = (uint32_t)v;
        } else if (k == 2u) {
            uint64_t v = 0;
            rc = read_uint(c, &v);
            if (rc != AC_CBOR_OK) return rc;
            if (v > UINT32_MAX) return AC_CBOR_E_RANGE;
            r->operator_id = (uint32_t)v;
        } else if (k == 3u) {
            rc = read_uint(c, &r->leaf_index);
            if (rc != AC_CBOR_OK) return rc;
        } else if (k == 4u) {
            rc = read_uint(c, &r->tree_size);
            if (rc != AC_CBOR_OK) return rc;
        } else if (k == 5u) {
            const uint8_t *p = NULL;
            size_t n = 0;
            rc = read_bstr(c, &p, &n);
            if (rc != AC_CBOR_OK) return rc;
            if (n != 32u) return AC_CBOR_E_RANGE;
            memcpy(r->root_hash, p, 32u);
        } else if (k == 6u) {
            uint64_t plen = 0;
            rc = read_array_len(c, &plen);
            if (rc != AC_CBOR_OK) return rc;
            if (plen > AC_MERKLE_MAX_PATH) return AC_CBOR_E_RANGE;
            for (uint64_t j = 0; j < plen; j++) {
                const uint8_t *node = NULL;
                size_t nlen = 0;
                rc = read_bstr(c, &node, &nlen);
                if (rc != AC_CBOR_OK) return rc;
                if (nlen != 32u) return AC_CBOR_E_RANGE;
                memcpy(path_buf[j], node, 32u);
            }
            r->path_len = (uint8_t)plen;
            r->path = (plen > 0) ? (const uint8_t (*)[32])path_buf : NULL;
        } else if (k == 7u) {
            const uint8_t *p = NULL;
            size_t n = 0;
            rc = read_bstr(c, &p, &n);
            if (rc != AC_CBOR_OK) return rc;
            if (n != AC_CKPT_CANON_LEN) return AC_CBOR_E_RANGE;
            r->checkpoint = p;
            r->checkpoint_len = n;
        } else if (k == 8u) {
            const uint8_t *p = NULL;
            size_t n = 0;
            rc = read_bstr(c, &p, &n);
            if (rc != AC_CBOR_OK) return rc;
            r->log_pk = p;
            r->log_pk_len = n;
        } else if (k == 9u) {
            const uint8_t *p = NULL;
            size_t n = 0;
            rc = read_bstr(c, &p, &n);
            if (rc != AC_CBOR_OK) return rc;
            r->log_sig = p;
            r->log_sig_len = n;
        }
    }
    return AC_CBOR_OK;
}

int ac_cbor_decode_bundle(const uint8_t *buf, size_t len,
                          ac_bundle_t *out_bundle,
                          ac_cbor_scratch_t *scratch,
                          ac_cbor_meta_t *meta) {
    if (!buf || !out_bundle || !scratch) return AC_CBOR_E_TYPE;
    memset(out_bundle, 0, sizeof *out_bundle);
    if (meta) memset(meta, 0, sizeof *meta);

    cbor_cur_t c = { buf, len, 0 };
    uint64_t mlen = 0;
    int rc = read_map_len(&c, &mlen);
    if (rc != AC_CBOR_OK) return rc;
    if (mlen != 5u && mlen != 6u) return AC_CBOR_E_RANGE;

    uint64_t prev = 0;
    for (uint64_t i = 0; i < mlen; i++) {
        uint64_t k = 0;
        rc = read_next_key(&c, i > 0, prev, &k);
        if (rc != AC_CBOR_OK) return rc;
        prev = k;
        if (k != i + 1u) return AC_CBOR_E_RANGE;

        if (k == 1u) {
            uint64_t ver = 0;
            rc = read_uint(&c, &ver);
            if (rc != AC_CBOR_OK) return rc;
            if (ver != 2u) return AC_CBOR_E_RANGE;
        } else if (k == 2u) {
            const uint8_t *tx = NULL;
            size_t txl = 0;
            rc = read_bstr(&c, &tx, &txl);
            if (rc != AC_CBOR_OK) return rc;
            if (txl != AC_TX_CANON_LEN) return AC_CBOR_E_RANGE;
            parse_tx_70(tx, &out_bundle->msg);
            if (!ac_msg_unused_fields_zero(&out_bundle->msg)) return AC_CBOR_E_CANON;
        } else if (k == 3u) {
            const uint8_t *p = NULL;
            size_t n = 0;
            rc = read_bstr(&c, &p, &n);
            if (rc != AC_CBOR_OK) return rc;
            if (meta) {
                meta->payload = p;
                meta->payload_len = n;
            }
        } else if (k == 4u) {
            uint8_t ne = 0;
            rc = decode_evidence_array(&c, scratch->evd, &ne);
            if (rc != AC_CBOR_OK) return rc;
            out_bundle->n_evd = ne;
            out_bundle->evd = ne > 0 ? scratch->evd : NULL;
        } else if (k == 5u) {
            uint64_t nr = 0;
            rc = read_array_len(&c, &nr);
            if (rc != AC_CBOR_OK) return rc;
            if (nr > AC_MAX_RECEIPTS) return AC_CBOR_E_RANGE;
            for (uint64_t j = 0; j < nr; j++) {
                rc = decode_receipt(&c, &scratch->rcpt[j], scratch->paths[j]);
                if (rc != AC_CBOR_OK) return rc;
            }
            out_bundle->n_rcpt = (uint8_t)nr;
            out_bundle->rcpt = nr > 0 ? scratch->rcpt : NULL;
        } else if (k == 6u) {
            uint64_t pres = 0;
            rc = read_uint(&c, &pres);
            if (rc != AC_CBOR_OK) return rc;
            if (pres > 1u) return AC_CBOR_E_RANGE;
            out_bundle->pres_asserted = (uint8_t)pres;
        }
    }

    if (c.pos != c.len) return AC_CBOR_E_TRAIL;
    return AC_CBOR_OK;
}
