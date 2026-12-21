#include <gdb_arch.h>
#include <gdb_arch_cortexm.h>
#include <gdb_tdesc_cortexm.h>
#include <gdb_core.h>
#include <gdb_memory_policy.h>
#include <gdb_stub_config.h>
#if GDB_ENABLE_DEBUG_MONITOR
#include <gdb_debugmon.h>
#endif

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define HW_FRAME_WORDS          8U
#define HW_FRAME_FPU_WORDS      26U   /* + s0-s15, fpscr, reserved */
#define HW_FRAME_FPSCR_INDEX    24U
#define XPSR_STACK_ALIGN        (1U << 9)
#define THREAD_ID_ANY           0U
#define THREAD_ID_ALL           0xFFFFFFFFU
#define XPSR_THUMB              (1U << 24)
#define REGNUM_FIRST_D          17       /* d0 in the target description */
#define REGNUM_FPSCR            33
#define FPU_WORD_FPSCR          32U
#define AIRCR                   (*(volatile uint32_t *)0xE000ED0CUL)
#define AIRCR_SYSRESETREQ       0x05FA0004UL

/* Placeholder state reported when no context is available */
#define RESET_LR_VALUE          0xFFFFFFFFU
#define RESET_XPSR_VALUE        0x01000000U   /* Thumb bit */

#if GDB_ENABLE_DEBUG_MONITOR
static bool is_current_thread(uint32_t thread_id);
static void regs_from_debugmon(uint32_t *regs);
static int write_core_reg(int regnum, uint32_t value);
#endif

int gdb_arch_read_registers(uint32_t thread_id, uint32_t *regs, size_t count)
{
    if (regs == NULL || count < GDB_CORTEXM_NUM_REGS) {
        return -1;
    }
    memset(regs, 0, count * sizeof(uint32_t));

#if GDB_ENABLE_DEBUG_MONITOR
    if (gdb_app_halted && is_current_thread(thread_id)) {
        regs_from_debugmon(regs);
        return 0;
    }
#endif

    const gdb_kernel_ops_t *k = gdb_core_kernel();
    if (k && k->read_regs && k->read_regs(thread_id, regs, count) == 0) {
        return 0;
    }

    regs[GDB_CORTEXM_REG_LR] = RESET_LR_VALUE;
    regs[GDB_CORTEXM_REG_XPSR] = RESET_XPSR_VALUE;
    return -1;
}

int gdb_arch_write_register(uint32_t thread_id, int regnum, const uint8_t *value, size_t len)
{
#if GDB_ENABLE_DEBUG_MONITOR
    if (!gdb_app_halted || !is_current_thread(thread_id) || value == NULL) {
        return -1;
    }

    uint32_t words[2] = { 0U, 0U };
    if (len != 4U && len != 8U) {
        return -1;
    }
    memcpy(words, value, len);   /* target byte order: little endian */

    if (regnum >= 0 && regnum < (int)GDB_CORTEXM_NUM_CORE_REGS && len == 4U) {
        return write_core_reg(regnum, words[0]);
    }
#if GDB_ENABLE_FPU
    if (regnum >= REGNUM_FIRST_D && regnum < REGNUM_FPSCR && len == 8U) {
        uint32_t word = 2U * (uint32_t)(regnum - REGNUM_FIRST_D);
        gdb_app_context.fpu[word] = words[0];
        gdb_app_context.fpu[word + 1U] = words[1];
        return 0;
    }
    if (regnum == REGNUM_FPSCR && len == 4U) {
        gdb_app_context.fpu[FPU_WORD_FPSCR] = words[0];
        return 0;
    }
#endif
    return -1;
#else
    (void)thread_id; (void)regnum; (void)value; (void)len;
    return -1;
#endif
}

int gdb_arch_write_registers(uint32_t thread_id, const uint32_t *regs, size_t count)
{
#if GDB_ENABLE_DEBUG_MONITOR
    if (!gdb_app_halted || !is_current_thread(thread_id) || regs == NULL ||
        count < GDB_CORTEXM_NUM_CORE_REGS) {
        return -1;
    }
    if (regs[GDB_CORTEXM_REG_SP] != gdb_app_context.sp) {
        return -1;
    }
    for (int i = 0; i < (int)GDB_CORTEXM_NUM_CORE_REGS; i++) {
        if (i != GDB_CORTEXM_REG_SP) {
            (void)write_core_reg(i, regs[i]);
        }
    }
#if GDB_ENABLE_FPU
    if (count >= GDB_CORTEXM_NUM_REGS) {
        for (uint32_t i = 0; i < GDB_CORTEXM_NUM_FPU_REGS; i++) {
            gdb_app_context.fpu[i] = regs[GDB_CORTEXM_REG_D0_LO + i];
        }
    }
#endif
    return 0;
#else
    (void)thread_id; (void)regs; (void)count;
    return -1;
#endif
}

int gdb_arch_send_target_xml(int fd, size_t off, size_t len)
{
    return gdb_tdesc_cortexm_send_chunk(fd, off, len);
}

void gdb_arch_system_reset(void)
{
    __sync_synchronize();
    AIRCR = AIRCR_SYSRESETREQ;
    __sync_synchronize();
    for (;;) {
    }
}

int gdb_cortexm_read_words(uint32_t addr, uint32_t *out, size_t n)
{
    if (addr == 0U || (addr & 3U) != 0U || !gdb_mem_allowed(addr, n * sizeof(uint32_t), 0)) {
        return -1;
    }
    const volatile uint32_t *src = (const volatile uint32_t *)(uintptr_t)addr;
    for (size_t i = 0; i < n; i++) {
        out[i] = src[i];
    }
    return 0;
}

int gdb_cortexm_regs_from_switch(const gdb_cortexm_switch_ctx_t *ctx,
                                 uint32_t *regs, size_t count)
{
    if (ctx == NULL || regs == NULL || count < GDB_CORTEXM_NUM_REGS) {
        return -1;
    }

    bool fpu_frame = (ctx->exc_return & GDB_CORTEXM_EXC_RETURN_BASIC_FRAME) == 0U;
    uint32_t frame_words = fpu_frame ? HW_FRAME_FPU_WORDS : HW_FRAME_WORDS;
    uint32_t hw[HW_FRAME_FPU_WORDS];
    if (gdb_cortexm_read_words(ctx->hw_frame, hw, frame_words) != 0) {
        return -1;
    }

    memset(regs, 0, count * sizeof(uint32_t));
    regs[GDB_CORTEXM_REG_R0]   = hw[0];
    regs[GDB_CORTEXM_REG_R1]   = hw[1];
    regs[GDB_CORTEXM_REG_R2]   = hw[2];
    regs[GDB_CORTEXM_REG_R3]   = hw[3];
    regs[GDB_CORTEXM_REG_R12]  = hw[4];
    regs[GDB_CORTEXM_REG_LR]   = hw[5];
    regs[GDB_CORTEXM_REG_PC]   = hw[6];
    regs[GDB_CORTEXM_REG_XPSR] = hw[7];
    for (int i = 0; i < 8; i++) {
        regs[GDB_CORTEXM_REG_R4 + i] = ctx->r4_r11[i];
    }

    uint32_t sp = ctx->hw_frame + frame_words * sizeof(uint32_t);
    if ((hw[7] & XPSR_STACK_ALIGN) != 0U) {
        sp += sizeof(uint32_t);
    }
    regs[GDB_CORTEXM_REG_SP] = sp;

#if GDB_ENABLE_FPU
    if (fpu_frame) {
        for (int i = 0; i < 16; i++) {
            regs[GDB_CORTEXM_REG_D0_LO + i] = hw[HW_FRAME_WORDS + i];
        }
        regs[GDB_CORTEXM_REG_FPSCR] = hw[HW_FRAME_FPSCR_INDEX];
        if (ctx->s16_s31 != NULL) {
            for (int i = 0; i < 16; i++) {
                regs[GDB_CORTEXM_REG_D8_LO + i] = ctx->s16_s31[i];
            }
        }
    }
#endif
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

#if GDB_ENABLE_DEBUG_MONITOR
static bool is_current_thread(uint32_t thread_id)
{
    if (thread_id == THREAD_ID_ANY || thread_id == THREAD_ID_ALL) {
        return true;
    }
    const gdb_kernel_ops_t *k = gdb_core_kernel();
    if (!k || !k->current) {
        return true;
    }
    return k->current() == thread_id;
}

/* SP cannot move: the exception frame lives at it. xPSR keeps the Thumb bit. */
static int write_core_reg(int regnum, uint32_t value)
{
    if (regnum == GDB_CORTEXM_REG_SP) {
        return (value == gdb_app_context.sp) ? 0 : -1;
    }
    if (regnum == GDB_CORTEXM_REG_XPSR) {
        value |= XPSR_THUMB;
    }
    return gdb_debugmon_write_register(regnum, value);
}

static void regs_from_debugmon(uint32_t *regs)
{
    for (int i = 0; i <= 12; i++) {
        regs[GDB_CORTEXM_REG_R0 + i] = gdb_app_context.r[i];
    }
    regs[GDB_CORTEXM_REG_SP]   = gdb_app_context.sp;
    regs[GDB_CORTEXM_REG_LR]   = gdb_app_context.lr;
    regs[GDB_CORTEXM_REG_PC]   = gdb_app_context.pc;
    regs[GDB_CORTEXM_REG_XPSR] = gdb_app_context.xpsr;
#if GDB_ENABLE_FPU
    for (int i = 0; i < 32; i++) {
        regs[GDB_CORTEXM_REG_D0_LO + i] = gdb_app_context.fpu[i];
    }
    regs[GDB_CORTEXM_REG_FPSCR] = gdb_app_context.fpu[32];
#endif
}
#endif
