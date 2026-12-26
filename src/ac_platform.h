/* Waist v1, interface W3: platform abstraction contract (docs/architecture/primitives-and-waist.md 4.5).
 * Every call is fallible; none may fault the CPU. No device implementation is bundled here. */
#ifndef AC_PLATFORM_H
#define AC_PLATFORM_H
#include <stddef.h>
#include <stdint.h>
#include "ac_waist.h"

typedef enum {
    AC_NV_OK    =  0,
    AC_NV_BLANK =  1,
    AC_NV_TORN  =  2,
    AC_NV_ERR   = -1
} ac_nv_status_t;

typedef enum {
    AC_TORN_STATUS      = 0,
    AC_TORN_RECOVERABLE = 1,
    AC_TORN_FATAL       = 2
} ac_torn_mode_t;

typedef struct {
    void *ctx;
    int (*nv_read_safe)(void *ctx, uint32_t addr, uint8_t *buf, uint32_t len);
    int (*nv_program_unit_once)(void *ctx, uint32_t addr, const uint8_t *unit, uint32_t len);
    int (*nv_erase)(void *ctx, uint32_t unit_addr);
    int (*ctr_read)(void *ctx, uint32_t id, uint64_t *v);
    int (*ctr_advance_to)(void *ctx, uint32_t id, uint64_t v);
    int (*presence_sample)(void *ctx, uint32_t descriptor, uint8_t *asserted);
    int (*rtc_read)(void *ctx, uint64_t *unix_seconds, uint8_t *trusted_battery);
    uint8_t torn_read; /* ac_torn_mode_t */
} ac_platform_t;

#endif
