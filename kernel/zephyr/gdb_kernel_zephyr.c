#include <gdb_kernel_zephyr.h>
#include <mcu-gdb-stub/gdb_arch_cortexm.h>
#include <mcu-gdb-stub/gdb_memory_policy.h>
#include <zephyr/kernel.h>
#include <zephyr/kernel_structs.h>
#include <stdbool.h>

/* Bound on list walks: a corrupted kernel list must not hang the halt loop */
#ifndef GDB_KERNEL_WALK_MAX
#define GDB_KERNEL_WALK_MAX 256
#endif

#if !defined(CONFIG_THREAD_MONITOR)
#error "gdb_kernel_zephyr needs CONFIG_THREAD_MONITOR=y to walk all threads"
#endif
#if defined(CONFIG_USE_SWITCH) || defined(_ARM_M_SWITCH)
#error "gdb_kernel_zephyr supports the PendSV context switch only"
#endif
#if CONFIG_MP_MAX_NUM_CPUS > 1
#error "gdb_kernel_zephyr supports single-core builds only"
#endif

static int      zephyr_enumerate(uint32_t *ids, int max);
static int      zephyr_info(uint32_t id, gdb_thread_info_t *out);
static uint32_t zephyr_current(void);
static int      zephyr_read_regs(uint32_t id, uint32_t *regs, size_t count);
static const struct k_thread *valid_thread(const struct k_thread *t);
static gdb_thread_state_t map_state(const struct k_thread *t);
static uint32_t saved_exc_return(const struct k_thread *t);

static const gdb_kernel_ops_t zephyr_ops = {
    .enumerate = zephyr_enumerate,
    .info      = zephyr_info,
    .current   = zephyr_current,
    .read_regs = zephyr_read_regs,
};

const gdb_kernel_ops_t *gdb_kernel_zephyr(void)
{
    return &zephyr_ops;
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

static int zephyr_enumerate(uint32_t *ids, int max)
{
    int n = 0;
    const struct k_thread *t = valid_thread(_kernel.threads);
    /* Bounded walk: a corrupted list must not hang the halt loop */
    for (int guard = 0; t && guard < GDB_KERNEL_WALK_MAX && n < max; guard++) {
        ids[n++] = (uint32_t)(uintptr_t)t;
        t = valid_thread(t->next_thread);
    }
    return n;
}

static int zephyr_info(uint32_t id, gdb_thread_info_t *out)
{
    const struct k_thread *t = valid_thread((const struct k_thread *)(uintptr_t)id);
    if (!t) {
        return -1;
    }
#if defined(CONFIG_THREAD_NAME)
    out->name = (t->name[0] != '\0') ? t->name : NULL;
#else
    out->name = NULL;
#endif
    out->priority = t->base.prio;
    out->state = map_state(t);
    return 0;
}

static uint32_t zephyr_current(void)
{
    return (uint32_t)(uintptr_t)valid_thread(_kernel.cpus[0].current);
}

/* PendSV keeps r4-r11 and PSP in t->callee_saved; the hardware frame is at PSP */
static int zephyr_read_regs(uint32_t id, uint32_t *regs, size_t count)
{
    const struct k_thread *t = valid_thread((const struct k_thread *)(uintptr_t)id);
    if (!t || t->callee_saved.psp == 0U) {
        return -1;
    }

    gdb_cortexm_switch_ctx_t ctx;
    ctx.r4_r11[0] = t->callee_saved.v1;
    ctx.r4_r11[1] = t->callee_saved.v2;
    ctx.r4_r11[2] = t->callee_saved.v3;
    ctx.r4_r11[3] = t->callee_saved.v4;
    ctx.r4_r11[4] = t->callee_saved.v5;
    ctx.r4_r11[5] = t->callee_saved.v6;
    ctx.r4_r11[6] = t->callee_saved.v7;
    ctx.r4_r11[7] = t->callee_saved.v8;
    ctx.exc_return = saved_exc_return(t);
    ctx.hw_frame = t->callee_saved.psp;
#if defined(CONFIG_FPU) && defined(CONFIG_FPU_SHARING)
    ctx.s16_s31 = (const uint32_t *)&t->arch.preempt_float;
#else
    ctx.s16_s31 = NULL;
#endif
    return gdb_cortexm_regs_from_switch(&ctx, regs, count);
}

static const struct k_thread *valid_thread(const struct k_thread *t)
{
    if (!t || !gdb_mem_allowed((uint32_t)(uintptr_t)t, sizeof(*t), 0)) {
        return NULL;
    }
    return t;
}

static gdb_thread_state_t map_state(const struct k_thread *t)
{
    uint8_t s = t->base.thread_state;

    if (t == _kernel.cpus[0].current) {
        return GDB_THREAD_STATE_RUNNING;
    }
    if (s & (_THREAD_DEAD | _THREAD_ABORTING)) {
        return GDB_THREAD_STATE_TERMINATED;
    }
    if (s & _THREAD_SUSPENDED) {
        return GDB_THREAD_STATE_SUSPENDED;
    }
    if (s & (_THREAD_PENDING | _THREAD_SLEEPING)) {
        return GDB_THREAD_STATE_BLOCKED;
    }
    return GDB_THREAD_STATE_READY;
}

static uint32_t saved_exc_return(const struct k_thread *t)
{
#if defined(CONFIG_ARM_STORE_EXC_RETURN)
    return 0xFFFFFF00U | t->arch.mode_exc_return;
#else
    ARG_UNUSED(t);
    return GDB_CORTEXM_EXC_RETURN_THREAD_PSP;
#endif
}
