/* Reference in-memory W3 platform port implementing ac_platform_t. */
#include "ac_platform_mem.h"
#include <string.h>

static int pmem_read(void *ctx, uint32_t addr, uint8_t *buf, uint32_t len) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || !pm->buf || !buf) return AC_NV_ERR;
    if (addr > pm->size || len > pm->size - addr) return AC_NV_ERR;
    memcpy(buf, pm->buf + addr, len);
    if (pm->torn_flag && pm->torn_flag == 1u) return AC_NV_TORN;
    return AC_NV_OK;
}

static int pmem_prog(void *ctx, uint32_t addr, const uint8_t *unit, uint32_t len) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || !pm->buf || !unit) return AC_NV_ERR;
    if (pm->align > 1u && ((addr % pm->align) != 0 || (len % pm->align) != 0)) return AC_NV_ERR;
    if (addr > pm->size || len > pm->size - addr) return AC_NV_ERR;

    if (pm->tear_armed) {
        uint32_t n = pm->tear_bytes < len ? pm->tear_bytes : len;
        for (uint32_t i = 0; i < n; i++) pm->buf[addr + i] &= unit[i];
        pm->tear_armed = 0;
        pm->torn_flag = 1;
        return AC_NV_ERR;
    }
    for (uint32_t i = 0; i < len; i++) pm->buf[addr + i] &= unit[i];
    pm->torn_flag = 0;
    return AC_NV_OK;
}

static int pmem_erase(void *ctx, uint32_t unit_addr) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || !pm->buf || pm->page_size == 0) return AC_NV_ERR;
    if ((unit_addr % pm->page_size) != 0) return AC_NV_ERR;
    if (unit_addr > pm->size || pm->page_size > pm->size - unit_addr) return AC_NV_ERR;
    if (pm->fail_next_erase) {
        pm->fail_next_erase = 0;
        return AC_NV_ERR;
    }
    memset(pm->buf + unit_addr, 0xff, pm->page_size);
    pm->torn_flag = 0;
    return AC_NV_OK;
}

static int pmem_ctr_read(void *ctx, uint32_t id, uint64_t *v) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || !v || id >= AC_PMEM_COUNTERS) return -1;
    *v = pm->ctr[id];
    return 0;
}

static int pmem_ctr_advance(void *ctx, uint32_t id, uint64_t v) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || id >= AC_PMEM_COUNTERS) return -1;
    if (v < pm->ctr[id]) return -1; /* monotonic: reject rollback */
    pm->ctr[id] = v;
    return 0;
}

static int pmem_presence(void *ctx, uint32_t descriptor, uint8_t *asserted) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    (void)descriptor;
    if (!pm || !asserted) return -1;
    *asserted = pm->presence_asserted ? 1u : 0u;
    return 0;
}

static int pmem_rtc(void *ctx, uint64_t *unix_seconds, uint8_t *trusted_battery) {
    ac_pmem_t *pm = (ac_pmem_t *)ctx;
    if (!pm || !unix_seconds || !trusted_battery) return -1;
    *unix_seconds = pm->rtc_unix;
    *trusted_battery = pm->rtc_trusted ? 1u : 0u;
    return 0;
}

void ac_pmem_init(ac_pmem_t *pm, ac_platform_t *plat,
                  uint8_t *buf, uint32_t size, uint32_t page_size, uint32_t align) {
    memset(pm, 0, sizeof *pm);
    pm->buf = buf;
    pm->size = size;
    pm->page_size = page_size;
    pm->align = align;
    memset(buf, 0xff, size);

    memset(plat, 0, sizeof *plat);
    plat->ctx = pm;
    plat->nv_read_safe = pmem_read;
    plat->nv_program_unit_once = pmem_prog;
    plat->nv_erase = pmem_erase;
    plat->ctr_read = pmem_ctr_read;
    plat->ctr_advance_to = pmem_ctr_advance;
    plat->presence_sample = pmem_presence;
    plat->rtc_read = pmem_rtc;
    plat->torn_read = (uint8_t)AC_TORN_RECOVERABLE;
}
