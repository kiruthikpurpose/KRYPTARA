/* Minimal FIPS 202 Keccak-f[1600] / SHAKE256 extendable-output function.
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. Rate = 136 bytes (1088 bits),
 * capacity = 64 bytes (512 bits), domain suffix = 0x1F (FIPS 202 section 6.2). */
#ifndef AC_SHAKE256_H
#define AC_SHAKE256_H
#include <stddef.h>
#include <stdint.h>

#define AC_SHAKE256_RATE 136u

typedef struct {
    uint64_t s[25];
    uint8_t  buf[AC_SHAKE256_RATE];
    size_t   fill;
    uint8_t  squeezing;
} ac_shake256_ctx;

void ac_shake256_init(ac_shake256_ctx *c);
void ac_shake256_absorb(ac_shake256_ctx *c, const uint8_t *p, size_t n);
void ac_shake256_finalize(ac_shake256_ctx *c);
void ac_shake256_squeeze(ac_shake256_ctx *c, uint8_t *out, size_t outlen);
void ac_shake256(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen);

#endif
