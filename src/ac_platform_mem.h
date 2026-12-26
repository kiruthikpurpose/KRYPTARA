/* Reference in-memory W3 platform port implementing ac_platform_t (src/ac_platform.h).
 * Models NOR-flash semantics (erase sets 0xff, program clears 1->0 bits only, aligned writes),
 * monotonic counters, physical presence sampling, and a deterministic tear-injection hook for
 * host verification. Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#ifndef AC_PLATFORM_MEM_H
#define AC_PLATFORM_MEM_H
#include <stddef.h>
#include <stdint.h>
#include "ac_platform.h"

#define AC_PMEM_COUNTERS 4u

typedef struct {
    uint8_t *buf;
    uint32_t size;
    uint32_t page_size;
    uint32_t align;          /* required alignment for program (e.g., 4) */
    uint64_t ctr[AC_PMEM_COUNTERS];
    uint8_t  presence_asserted;
    uint64_t rtc_unix;
    uint8_t  rtc_trusted;
    /* Deterministic fault/tear injection: when active, program writes only `tear_bytes`
     * bytes (or 0 for full failure) and returns AC_NV_ERR; erase fails cleanly when
     * `fail_next_erase` is set. */
    uint8_t  tear_armed;
    uint32_t tear_bytes;
    uint8_t  fail_next_erase;
    uint8_t  torn_flag;
} ac_pmem_t;

void ac_pmem_init(ac_pmem_t *pm, ac_platform_t *plat,
                  uint8_t *buf, uint32_t size, uint32_t page_size, uint32_t align);

#endif
