/* Slice-4 persistent ping-pong A/B flash snapshot journal wired to ac_ctx_t and ac_step.
 * Uses the same write-once flash HAL shape as src/prototypes/c/fs_journal.h, with portable
 * canonical serialization (endian-independent, explicit complement checks on load).
 * Pure C99: no heap, no I/O, no mutable globals, no recursion. */
#ifndef AC_SNAPSHOT_H
#define AC_SNAPSHOT_H
#include <stddef.h>
#include <stdint.h>
#include "ac_waist.h"

/* Serialized snapshot record layout (4-byte aligned for word-granular flash):
 *   8  magic "AC1_SNAP"
 *   4  seq (LE u32)
 *   4  epoch (LE u32)
 *   4  version (LE u32)
 *   1  present, 8 kinds, 1 key_present, 1 halt_budget, 1 have_commit
 *   256 keys (8 * 32)
 *   256 tier tables (4 * 8 * 4) + complements (4 * 8 * 4)
 *   160 budgets (4 * 40)
 *   8 action_tier, 2 halted, 8 halt_used, 2 pad
 *   32 committed, 32 head, 4 acked
 *   32 SHA-256 over all preceding bytes
 * Total = 824 bytes (divisible by 4). */
#define AC_SNAP_PAYLOAD_LEN 792u
#define AC_SNAP_DIGEST_LEN  32u
#define AC_SNAP_REC_LEN     (AC_SNAP_PAYLOAD_LEN + AC_SNAP_DIGEST_LEN)

typedef struct {
    void    *ctx;
    uint32_t page_size;
    int (*read)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len);
    int (*prog)(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len);
    int (*erase)(void *ctx, uint32_t addr);
} ac_snap_flash_t;

typedef struct {
    const ac_snap_flash_t *fl;
    uint32_t base[2];
    uint16_t nslots;
    uint16_t next;
    uint8_t  cur;
    uint32_t last_seq;
} ac_snap_journal_t;

enum {
    AC_SNAP_OK       =  0,
    AC_SNAP_E_FLASH  = -1,
    AC_SNAP_E_CORRUPT = -2,
    AC_SNAP_E_REPLAY = -3,
    AC_SNAP_E_STATE  = -4
};

int ac_snap_format(ac_snap_journal_t *j, const ac_snap_flash_t *fl,
                   uint32_t b0, uint32_t b1, const ac_ctx_t *genesis_ctx);
int ac_snap_open(ac_snap_journal_t *j, const ac_snap_flash_t *fl,
                 uint32_t b0, uint32_t b1, ac_ctx_t *out);
int ac_snap_commit(ac_snap_journal_t *j, const ac_ctx_t *next);

/* Execute ac_step on a working copy; if accepted, persist snapshot before calling ac_ack and
 * updating *ctx. If flash fails, *ctx stays unchanged (fail-closed, atomic). */
ac_status_t ac_snap_step_and_commit(ac_snap_journal_t *j,
                                    ac_ctx_t *ctx,
                                    const ac_msg_t *in,
                                    ac_effects_t *out,
                                    size_t *needed);

#endif
