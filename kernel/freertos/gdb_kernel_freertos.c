#include <gdb_kernel_freertos.h>
#include <mcu-gdb-stub/gdb_arch_cortexm.h>
#include <mcu-gdb-stub/gdb_memory_policy.h>
#include <FreeRTOS.h>
#include <list.h>
#include <stdbool.h>
#include <string.h>

/* Bound on list walks: a corrupted kernel list must not hang the halt loop */
#ifndef GDB_KERNEL_WALK_MAX
#define GDB_KERNEL_WALK_MAX 256
#endif

#if defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8M_BASE__) || defined(__ARM_ARCH_8_1M_MAIN__)
#error "gdb_kernel_freertos supports the ARMv7-M ports (ARM_CM3/ARM_CM4F/ARM_CM7) only"
#endif

/* ARM_CM4F/ARM_CM7 also save EXC_RETURN (r14) next to r4-r11; ARM_CM3 does not */
#if defined(__ARM_FP)
#define SAVED_CORE_WORDS   9U
#else
#define SAVED_CORE_WORDS   8U
#endif
#define S16_S31_WORDS      16U

typedef struct {
    const void *list;
    gdb_thread_state_t state;
} task_list_t;

typedef bool (*task_visitor_t)(const void *tcb, gdb_thread_state_t state, void *arg);

static int      freertos_enumerate(uint32_t *ids, int max);
static int      freertos_info(uint32_t id, gdb_thread_info_t *out);
static uint32_t freertos_current(void);
static int      freertos_read_regs(uint32_t id, uint32_t *regs, size_t count);
static void walk_tasks(task_visitor_t visit, void *arg);
static bool walk_list(const List_t *list, gdb_thread_state_t state, task_visitor_t visit, void *arg, int *budget);
static const void *current_tcb(void);
static bool tcb_valid(const void *tcb);
static bool collect_id(const void *tcb, gdb_thread_state_t state, void *arg);
static bool find_state(const void *tcb, gdb_thread_state_t state, void *arg);

static const gdb_kernel_ops_t freertos_ops = {
    .enumerate = freertos_enumerate,
    .info      = freertos_info,
    .current   = freertos_current,
    .read_regs = freertos_read_regs,
};

const gdb_kernel_ops_t *gdb_kernel_freertos(void)
{
    return &freertos_ops;
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

typedef struct {
    uint32_t *ids;
    int max;
    int n;
} collect_t;

typedef struct {
    const void *tcb;
    gdb_thread_state_t state;
    bool found;
} lookup_t;

static int freertos_enumerate(uint32_t *ids, int max)
{
    collect_t c = { ids, max, 0 };
    walk_tasks(collect_id, &c);
    return c.n;
}

static int freertos_info(uint32_t id, gdb_thread_info_t *out)
{
    const uint8_t *tcb = (const uint8_t *)(uintptr_t)id;
    lookup_t l = { tcb, GDB_THREAD_STATE_UNKNOWN, false };
    walk_tasks(find_state, &l);
    if (!l.found) {
        return -1;
    }

    const char *name = (const char *)(tcb + gdb_freertos_layout.tcb_name);
    out->name = (name[0] != '\0') ? name : NULL;
    out->priority = (int)*(const UBaseType_t *)(tcb + gdb_freertos_layout.tcb_priority);
    out->state = (tcb == current_tcb()) ? GDB_THREAD_STATE_RUNNING : l.state;
    return 0;
}

static uint32_t freertos_current(void)
{
    const void *tcb = current_tcb();
    return tcb_valid(tcb) ? (uint32_t)(uintptr_t)tcb : 0U;
}

/* Port saves, from pxTopOfStack upwards: r4-r11 [r14] [s16-s31] hw-frame */
static int freertos_read_regs(uint32_t id, uint32_t *regs, size_t count)
{
    const uint8_t *tcb = (const uint8_t *)(uintptr_t)id;
    if (!tcb_valid(tcb)) {
        return -1;
    }

    uint32_t saved[SAVED_CORE_WORDS];
    uint32_t top = *(const uint32_t *)(tcb + gdb_freertos_layout.tcb_top_of_stack);
    if (gdb_cortexm_read_words(top, saved, SAVED_CORE_WORDS) != 0) {
        return -1;
    }

    gdb_cortexm_switch_ctx_t ctx;
    memcpy(ctx.r4_r11, saved, sizeof(ctx.r4_r11));
    ctx.exc_return = (SAVED_CORE_WORDS > 8U) ? saved[SAVED_CORE_WORDS - 1U]
                                             : GDB_CORTEXM_EXC_RETURN_THREAD_PSP;
    ctx.s16_s31 = NULL;

    uint32_t addr = top + SAVED_CORE_WORDS * sizeof(uint32_t);
    if ((ctx.exc_return & GDB_CORTEXM_EXC_RETURN_BASIC_FRAME) == 0U) {
        if (!gdb_mem_allowed(addr, S16_S31_WORDS * sizeof(uint32_t), 0)) {
            return -1;
        }
        ctx.s16_s31 = (const uint32_t *)(uintptr_t)addr;
        addr += S16_S31_WORDS * sizeof(uint32_t);
    }
    ctx.hw_frame = addr;
    return gdb_cortexm_regs_from_switch(&ctx, regs, count);
}

static void walk_tasks(task_visitor_t visit, void *arg)
{
    const gdb_freertos_layout_t *l = &gdb_freertos_layout;
    int budget = GDB_KERNEL_WALK_MAX;

    const List_t *ready = (const List_t *)l->ready_lists;
    for (size_t prio = l->num_priorities; prio > 0U; prio--) {
        if (!walk_list(&ready[prio - 1U], GDB_THREAD_STATE_READY, visit, arg, &budget)) {
            return;
        }
    }

    const task_list_t others[] = {
        { l->pending_ready,  GDB_THREAD_STATE_READY },
        { l->delayed_list_1, GDB_THREAD_STATE_BLOCKED },
        { l->delayed_list_2, GDB_THREAD_STATE_BLOCKED },
        { l->suspended,      GDB_THREAD_STATE_SUSPENDED },
        { l->terminating,    GDB_THREAD_STATE_TERMINATED },
    };
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        if (others[i].list &&
            !walk_list((const List_t *)others[i].list, others[i].state, visit, arg, &budget)) {
            return;
        }
    }
}

/* Returns false to stop the whole walk. The budget bounds the total number of
 * visited items so a corrupted list cannot hang the halt loop. */
static bool walk_list(const List_t *list, gdb_thread_state_t state, task_visitor_t visit, void *arg, int *budget)
{
    if (!gdb_mem_allowed((uint32_t)(uintptr_t)list, sizeof(*list), 0)) {
        return true;
    }

    const ListItem_t *end = (const ListItem_t *)&list->xListEnd;
    const ListItem_t *item = list->xListEnd.pxNext;
    while (item != end && *budget > 0) {
        if (!gdb_mem_allowed((uint32_t)(uintptr_t)item, sizeof(*item), 0)) {
            return true;
        }
        (*budget)--;
        const void *tcb = item->pvOwner;
        if (tcb_valid(tcb) && !visit(tcb, state, arg)) {
            return false;
        }
        item = item->pxNext;
    }
    return *budget > 0;
}

static const void *current_tcb(void)
{
    return *gdb_freertos_layout.current_tcb;
}

static bool tcb_valid(const void *tcb)
{
    size_t span = gdb_freertos_layout.tcb_name + configMAX_TASK_NAME_LEN;
    return tcb && gdb_mem_allowed((uint32_t)(uintptr_t)tcb, span, 0);
}

static bool collect_id(const void *tcb, gdb_thread_state_t state, void *arg)
{
    (void)state;
    collect_t *c = (collect_t *)arg;
    if (c->n >= c->max) {
        return false;
    }
    c->ids[c->n++] = (uint32_t)(uintptr_t)tcb;
    return true;
}

static bool find_state(const void *tcb, gdb_thread_state_t state, void *arg)
{
    lookup_t *l = (lookup_t *)arg;
    if (tcb != l->tcb) {
        return true;
    }
    l->state = state;
    l->found = true;
    return false;
}
