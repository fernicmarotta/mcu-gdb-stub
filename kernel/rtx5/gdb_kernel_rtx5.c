#include <gdb_kernel_rtx5.h>
#include <mcu-gdb-stub/gdb_arch_cortexm.h>
#include <mcu-gdb-stub/gdb_memory_policy.h>
#include <rtx_os.h>
#include <stdbool.h>
#include <stddef.h>

/* Bound on list walks: a corrupted kernel list must not hang the halt loop */
#ifndef GDB_KERNEL_WALK_MAX
#define GDB_KERNEL_WALK_MAX 256
#endif

#define S16_S31_WORDS   16U
#define R4_R11_WORDS    8U

static int      rtx_enumerate(uint32_t *ids, int max);
static int      rtx_info(uint32_t id, gdb_thread_info_t *out);
static uint32_t rtx_current(void);
static int      rtx_read_regs(uint32_t id, uint32_t *regs, size_t count);
static const osRtxThread_t *valid_thread(const osRtxThread_t *t);
static int append_list(uint32_t *ids, int n, int max, const osRtxThread_t *head, bool delay_link);
static gdb_thread_state_t map_state(uint8_t state);

static const gdb_kernel_ops_t rtx5_ops = {
    .enumerate = rtx_enumerate,
    .info      = rtx_info,
    .current   = rtx_current,
    .read_regs = rtx_read_regs,
};

const gdb_kernel_ops_t *gdb_kernel_rtx5(void)
{
    return &rtx5_ops;
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

/* Same lists, in the same order, as svcRtxThreadEnumerate(). */
static int rtx_enumerate(uint32_t *ids, int max)
{
    int n = 0;
    const osRtxThread_t *running = valid_thread(osRtxInfo.thread.run.curr);
    if (running && n < max) {
        ids[n++] = (uint32_t)(uintptr_t)running;
    }
    n = append_list(ids, n, max, osRtxInfo.thread.ready.thread_list, false);
    n = append_list(ids, n, max, osRtxInfo.thread.delay_list, true);
    n = append_list(ids, n, max, osRtxInfo.thread.wait_list, true);
    return n;
}

static int rtx_info(uint32_t id, gdb_thread_info_t *out)
{
    const osRtxThread_t *t = valid_thread((const osRtxThread_t *)(uintptr_t)id);
    if (!t) {
        return -1;
    }
    out->name = (t->name && gdb_mem_allowed((uint32_t)(uintptr_t)t->name, 1, 0)) ? t->name : NULL;
    out->priority = t->priority;
    out->state = map_state(t->state);
    return 0;
}

static uint32_t rtx_current(void)
{
    return (uint32_t)(uintptr_t)valid_thread(osRtxInfo.thread.run.curr);
}

/* RTX context switch saves, from t->sp upwards: [s16-s31] r4-r11 hw-frame */
static int rtx_read_regs(uint32_t id, uint32_t *regs, size_t count)
{
    const osRtxThread_t *t = valid_thread((const osRtxThread_t *)(uintptr_t)id);
    if (!t || t->sp == 0U) {
        return -1;
    }

    gdb_cortexm_switch_ctx_t ctx;
    ctx.exc_return = 0xFFFFFF00U | t->stack_frame;
    bool fpu = (ctx.exc_return & GDB_CORTEXM_EXC_RETURN_BASIC_FRAME) == 0U;

    uint32_t addr = t->sp;
    ctx.s16_s31 = NULL;
    if (fpu) {
        if (!gdb_mem_allowed(addr, S16_S31_WORDS * sizeof(uint32_t), 0)) {
            return -1;
        }
        ctx.s16_s31 = (const uint32_t *)(uintptr_t)addr;
        addr += S16_S31_WORDS * sizeof(uint32_t);
    }
    if (gdb_cortexm_read_words(addr, ctx.r4_r11, R4_R11_WORDS) != 0) {
        return -1;
    }
    ctx.hw_frame = addr + R4_R11_WORDS * sizeof(uint32_t);
    return gdb_cortexm_regs_from_switch(&ctx, regs, count);
}

static const osRtxThread_t *valid_thread(const osRtxThread_t *t)
{
    if (!t || !gdb_mem_allowed((uint32_t)(uintptr_t)t, sizeof(*t), 0) || t->id != osRtxIdThread) {
        return NULL;
    }
    return t;
}

static int append_list(uint32_t *ids, int n, int max, const osRtxThread_t *head, bool delay_link)
{
    /* Bounded walk: a corrupted list must not hang the halt loop */
    for (int guard = 0; guard < GDB_KERNEL_WALK_MAX && n < max; guard++) {
        const osRtxThread_t *t = valid_thread(head);
        if (!t) {
            break;
        }
        ids[n++] = (uint32_t)(uintptr_t)t;
        head = delay_link ? t->delay_next : t->thread_next;
    }
    return n;
}

static gdb_thread_state_t map_state(uint8_t state)
{
    switch (state & osRtxThreadStateMask) {
    case osRtxThreadRunning:    return GDB_THREAD_STATE_RUNNING;
    case osRtxThreadReady:      return GDB_THREAD_STATE_READY;
    case osRtxThreadBlocked:    return GDB_THREAD_STATE_BLOCKED;
    case osRtxThreadTerminated: return GDB_THREAD_STATE_TERMINATED;
    default:                    return GDB_THREAD_STATE_UNKNOWN;
    }
}
