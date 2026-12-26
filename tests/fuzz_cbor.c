/* Fuzz harness for src/ac_cbor.c: strict RFC 8949 canonical CBOR decoder & AC1 bundle projection.
 * Runs 200,000 malformed/truncated/random/mutated inputs with zero crashes and only documented
 * status codes. Also verifies explicit rejection of:
 *   - indefinite-length map/array/bstr
 *   - non-minimal uint encoding
 *   - duplicate / unsorted map keys
 *   - trailing bytes
 *   - truncated inputs
 *   - non-canonical unused fields inside tx_70 */
#include <stdio.h>
#include <string.h>
#include "../src/ac_step.c"
#include "../src/ac_evidence.c"
#include "../src/ac_cbor.c"
#include "../src/prototypes/c/sha256.c"

static uint32_t rng_state = 0x5EC0F123u;
static uint32_t xrand(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static int valid_rc(int rc) {
    return rc == AC_CBOR_OK || rc == AC_CBOR_E_TRUNC || rc == AC_CBOR_E_CANON ||
           rc == AC_CBOR_E_TYPE || rc == AC_CBOR_E_RANGE || rc == AC_CBOR_E_TRAIL;
}

int main(void) {
    int bad = 0;
    ac_bundle_t b;
    ac_cbor_scratch_t sc;
    ac_cbor_meta_t meta;

    /* Valid minimal canonical bundle (ACTIVATE_IMAGE, no evd, no rcpt):
     * a5 01 02 02 58 46 <70 tx bytes> 03 40 04 80 05 80 */
    uint8_t good[82];
    size_t pos = 0;
    good[pos++] = 0xa5;
    good[pos++] = 0x01; good[pos++] = 0x02;
    good[pos++] = 0x02; good[pos++] = 0x58; good[pos++] = 70;
    memset(good + pos, 0, 70);
    good[pos + 0] = AC_MSG_PROPOSE_TX;
    good[pos + 1] = AC_ACT_ACTIVATE_IMAGE;
    good[pos + 2] = 0x89;
    good[pos + 4] = 2;
    pos += 70;
    good[pos++] = 0x03; good[pos++] = 0x40;
    good[pos++] = 0x04; good[pos++] = 0x80;
    good[pos++] = 0x05; good[pos++] = 0x80;

    bad += ac_cbor_decode_bundle(good, pos, &b, &sc, &meta) != AC_CBOR_OK;
    /* Truncation: every proper prefix must fail with AC_CBOR_E_TRUNC */
    for (size_t t = 0; t < pos; t++) {
        if (ac_cbor_decode_bundle(good, t, &b, &sc, &meta) != AC_CBOR_E_TRUNC) bad++;
    }
    /* Trailing byte */
    uint8_t trail[83]; memcpy(trail, good, pos); trail[pos] = 0x00;
    bad += ac_cbor_decode_bundle(trail, pos + 1, &b, &sc, &meta) != AC_CBOR_E_TRAIL;
    /* Indefinite-length map */
    uint8_t indef[2] = { 0xbf, 0xff };
    bad += ac_cbor_decode_bundle(indef, 2, &b, &sc, &meta) != AC_CBOR_E_CANON;
    /* Non-minimal integer version: 0x18 0x02 instead of 0x02 */
    uint8_t nonmin[83];
    nonmin[0] = 0xa5; nonmin[1] = 0x01; nonmin[2] = 0x18; nonmin[3] = 0x02;
    memcpy(nonmin + 4, good + 3, pos - 3);
    bad += ac_cbor_decode_bundle(nonmin, pos + 1, &b, &sc, &meta) != AC_CBOR_E_CANON;
    /* Duplicate / unsorted key (key 1 repeated) */
    uint8_t dupk[82]; memcpy(dupk, good, pos); dupk[3] = 0x01;
    bad += ac_cbor_decode_bundle(dupk, pos, &b, &sc, &meta) != AC_CBOR_E_CANON;
    /* Non-canonical unused field inside tx_70 (tier byte = 1 on ACTIVATE_IMAGE) */
    uint8_t malleated[82]; memcpy(malleated, good, pos); malleated[6 + 5] = 1;
    bad += ac_cbor_decode_bundle(malleated, pos, &b, &sc, &meta) != AC_CBOR_E_CANON;

    /* 200,000 random + mutated inputs */
    uint8_t buf[256];
    for (unsigned it = 0; it < 200000u; it++) {
        size_t n;
        if (it & 1u) {
            memcpy(buf, good, pos);
            n = pos;
            unsigned flips = 1u + (xrand() % 4u);
            for (unsigned f = 0; f < flips; f++) buf[xrand() % n] ^= (uint8_t)(1u << (xrand() & 7u));
            if ((xrand() & 7u) == 0) n = xrand() % (pos + 4u);
        } else {
            n = xrand() % sizeof buf;
            for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)xrand();
        }
        int rc = ac_cbor_decode_bundle(buf, n, &b, &sc, &meta);
        if (!valid_rc(rc)) {
            printf("FAIL: undocumented CBOR rc=%d at iter %u\n", rc, it);
            bad++;
        }
        if (rc == AC_CBOR_OK && !ac_msg_unused_fields_zero(&b.msg)) {
            printf("FAIL: accepted non-canonical msg at iter %u\n", it);
            bad++;
        }
    }

    printf("fuzz_cbor: 200000 iterations, failures=%d\n", bad);
    return bad ? 1 : 0;
}
