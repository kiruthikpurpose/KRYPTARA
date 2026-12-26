/* Minimal FIPS 202 Keccak-f[1600] and SHAKE256.
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#include "ac_shake256.h"
#include <string.h>

#define ROL64(x, n) (((x) << (n)) | ((x) >> (64u - (n))))

static const uint64_t RC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL
};

static const uint8_t RHO[24] = {
    1,  3,  6, 10, 15, 21, 28, 36, 45, 55,  2, 14,
    27, 41, 56,  8, 25, 43, 62, 18, 39, 61, 20, 44
};

static const uint8_t PIL[24] = {
    10,  7, 11, 17, 18, 3,  5, 16,  8, 21, 24,  4,
    15, 23, 19, 13, 12, 2, 20, 14, 22,  9,  6,  1
};

static uint64_t ld_le64(const uint8_t p[8]) {
    return ((uint64_t)p[0])
         | ((uint64_t)p[1] << 8)
         | ((uint64_t)p[2] << 16)
         | ((uint64_t)p[3] << 24)
         | ((uint64_t)p[4] << 32)
         | ((uint64_t)p[5] << 40)
         | ((uint64_t)p[6] << 48)
         | ((uint64_t)p[7] << 56);
}

static void st_le64(uint8_t p[8], uint64_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
    p[4] = (uint8_t)(v >> 32);
    p[5] = (uint8_t)(v >> 40);
    p[6] = (uint8_t)(v >> 48);
    p[7] = (uint8_t)(v >> 56);
}

static void keccak_f1600(uint64_t st[25]) {
    uint64_t bc[5];
    for (unsigned r = 0; r < 24; r++) {
        /* Theta */
        for (unsigned i = 0; i < 5; i++) {
            bc[i] = st[i] ^ st[i + 5] ^ st[i + 10] ^ st[i + 15] ^ st[i + 20];
        }
        for (unsigned i = 0; i < 5; i++) {
            uint64_t t = bc[(i + 4) % 5] ^ ROL64(bc[(i + 1) % 5], 1u);
            for (unsigned j = 0; j < 25; j += 5) st[j + i] ^= t;
        }
        /* Rho and Pi */
        uint64_t t = st[1];
        for (unsigned i = 0; i < 24; i++) {
            unsigned j = PIL[i];
            bc[0] = st[j];
            st[j] = ROL64(t, RHO[i]);
            t = bc[0];
        }
        /* Chi */
        for (unsigned j = 0; j < 25; j += 5) {
            for (unsigned i = 0; i < 5; i++) bc[i] = st[j + i];
            for (unsigned i = 0; i < 5; i++) {
                st[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
            }
        }
        /* Iota */
        st[0] ^= RC[r];
    }
}

static void xor_block(uint64_t st[25], const uint8_t blk[AC_SHAKE256_RATE]) {
    for (unsigned i = 0; i < AC_SHAKE256_RATE / 8u; i++) {
        st[i] ^= ld_le64(blk + 8u * i);
    }
}

void ac_shake256_init(ac_shake256_ctx *c) {
    memset(c, 0, sizeof *c);
}

void ac_shake256_absorb(ac_shake256_ctx *c, const uint8_t *p, size_t n) {
    if (!c || c->squeezing || (!p && n > 0)) return;
    while (n > 0) {
        size_t take = AC_SHAKE256_RATE - c->fill;
        if (take > n) take = n;
        memcpy(c->buf + c->fill, p, take);
        c->fill += take;
        p += take;
        n -= take;
        if (c->fill == AC_SHAKE256_RATE) {
            xor_block(c->s, c->buf);
            keccak_f1600(c->s);
            c->fill = 0;
        }
    }
}

void ac_shake256_finalize(ac_shake256_ctx *c) {
    if (!c || c->squeezing) return;
    memset(c->buf + c->fill, 0, AC_SHAKE256_RATE - c->fill);
    c->buf[c->fill] ^= 0x1fu;                      /* FIPS 202 SHAKE domain suffix */
    c->buf[AC_SHAKE256_RATE - 1u] ^= 0x80u;        /* pad10*1 final bit */
    xor_block(c->s, c->buf);
    keccak_f1600(c->s);
    c->fill = 0;
    c->squeezing = 1;
}

void ac_shake256_squeeze(ac_shake256_ctx *c, uint8_t *out, size_t outlen) {
    if (!c || (!out && outlen > 0)) return;
    if (!c->squeezing) ac_shake256_finalize(c);
    while (outlen > 0) {
        if (c->fill == 0) {
            for (unsigned i = 0; i < AC_SHAKE256_RATE / 8u; i++) {
                st_le64(c->buf + 8u * i, c->s[i]);
            }
        }
        size_t avail = AC_SHAKE256_RATE - c->fill;
        size_t take = outlen < avail ? outlen : avail;
        memcpy(out, c->buf + c->fill, take);
        c->fill += take;
        out += take;
        outlen -= take;
        if (c->fill == AC_SHAKE256_RATE) {
            keccak_f1600(c->s);
            c->fill = 0;
        }
    }
}

void ac_shake256(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen) {
    ac_shake256_ctx c;
    ac_shake256_init(&c);
    ac_shake256_absorb(&c, in, inlen);
    ac_shake256_finalize(&c);
    ac_shake256_squeeze(&c, out, outlen);
}
