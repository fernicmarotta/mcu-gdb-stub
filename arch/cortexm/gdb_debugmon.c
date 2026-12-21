#include "gdb_debugmon.h"

#if GDB_ENABLE_DEBUG_MONITOR

#include <gdb_stub_config.h>
#include <gdb_core.h>
#include <gdb_utils.h>
#include <gdb_debug.h>
#if GDB_ENABLE_BREAKPOINTS || GDB_ENABLE_WATCHPOINTS
#include "gdb_fpb_dwt.h"
#endif

#include <string.h>

/* ARM intrinsics — avoid pulling in cmsis_compiler.h */
#ifndef __DSB
#define __DSB()  __asm volatile ("dsb 0xF" ::: "memory")
#endif
#ifndef __ISB
#define __ISB()  __asm volatile ("isb 0xF" ::: "memory")
#endif

/*******************************************************************************
 * Module state
 ******************************************************************************/

volatile gdb_debugmon_context_t gdb_app_context;
volatile int gdb_app_halted;
volatile int gdb_halt_notify;
volatile uint32_t gdb_bp_step_addr;
volatile int      gdb_bp_step_resume;

/* CoreDebug register addresses (ARMv7-M / ARMv8-M) */
#ifndef CoreDebug_BASE
#define CoreDebug_BASE 0xE000EDF0UL
#endif

#define DEMCR_ADDR       (CoreDebug_BASE + 0x0CU)   /* 0xE000EDFC */
#define DEMCR            (*(volatile uint32_t *)DEMCR_ADDR)

#define DEMCR_MON_EN     (1UL << 16)
#define DEMCR_MON_PEND   (1UL << 17)
#define DEMCR_MON_STEP   (1UL << 18)
#define DEMCR_MON_REQ    (1UL << 19)
#define DEMCR_TRCENA     (1UL << 24)

/* Debug Fault Status Register */
#define DFSR_ADDR        0xE000ED30UL
#define DFSR             (*(volatile uint32_t *)DFSR_ADDR)

/* ARMv7-M architectural debug units */
#define FPB_CTRL_ADDR    0xE0002000UL
#define FPB_COMP0_ADDR   0xE0002008UL
#define DWT_CTRL_ADDR    0xE0001000UL
#define DWT_COMP0_ADDR   0xE0001020UL

/* SCB->SHPR3 for DebugMonitor priority (exception #12, byte offset 0) */
#define SHPR3_ADDR       0xE000ED20UL

/*******************************************************************************
 * Forward declarations
 ******************************************************************************/

void gdb_debugmon_enter(uint32_t *stack_frame);

/*******************************************************************************
 * GDB_DEBUGMON_HANDLER - Naked assembly entry point (DebugMonitor vector)
 *
 * - Saves callee-saved registers R4-R11 to gdb_app_context
 * - Detects whether MSP or PSP was active (EXC_RETURN bit 2)
 * - Passes the active stack pointer to the C handler
 ******************************************************************************/

__attribute__((naked)) void GDB_DEBUGMON_HANDLER(void)
{
    __asm volatile(
        /* Save R4-R11 into gdb_app_context.r[4..11] */
        "ldr   r0, =gdb_app_context      \n"
        "adds  r0, r0, #16               \n"  /* offset to r[4] = 4*4 bytes */
        "stm   r0!, {r4-r11}             \n"

        /* Save EXC_RETURN (currently in LR) */
        "ldr   r0, =gdb_app_context      \n"
        "str   lr, [r0, %[exc_ret_off]]   \n"

        /* Determine which stack pointer was active before exception:
         * EXC_RETURN bit 2: 0 = MSP, 1 = PSP */
        "tst   lr, #4                    \n"
        "ite   eq                        \n"
        "mrseq r0, msp                   \n"
        "mrsne r0, psp                   \n"

        /* R0 now points to the hardware-stacked frame.
         * Branch to C handler. */
        "b     gdb_debugmon_enter         \n"

        : /* no outputs */
        : [exc_ret_off] "i" (
            (int)(__builtin_offsetof(gdb_debugmon_context_t, exc_return)))
        : "memory"
    );
}

/*******************************************************************************
 * C handler - context save, halt loop, context restore
 ******************************************************************************/

void gdb_debugmon_enter(uint32_t *stack_frame)
{
    /*
     * Hardware-stacked frame layout (8 words):
     *   [0] R0, [1] R1, [2] R2, [3] R3,
     *   [4] R12, [5] LR, [6] PC, [7] xPSR
     */
    gdb_app_context.r[0]  = stack_frame[0];
    gdb_app_context.r[1]  = stack_frame[1];
    gdb_app_context.r[2]  = stack_frame[2];
    gdb_app_context.r[3]  = stack_frame[3];
    gdb_app_context.r[12] = stack_frame[4];
    gdb_app_context.lr    = stack_frame[5];
    gdb_app_context.pc    = stack_frame[6];
    gdb_app_context.xpsr  = stack_frame[7];

    /* Calculate application SP before exception stacking.
     * The hardware pushed 8 words (or 26 with FPU extended frame). */
    uint32_t frame_size = 8U * 4U;
#if GDB_ENABLE_FPU
    /* Check EXC_RETURN bit 4: 0 = FPU context was stacked */
    if ((gdb_app_context.exc_return & (1UL << 4)) == 0) {
        /* Extended frame: S0-S15 + FPSCR + reserved = 18 words */
        frame_size += 18U * 4U;

        /* Save FPU registers from the extended stack frame */
        memcpy((void *)gdb_app_context.fpu, &stack_frame[8], 16 * 4);
        gdb_app_context.fpu[32] = stack_frame[8 + 16]; /* FPSCR */

        /* Save S16-S31 (callee-saved, not on stack - read live) */
        __asm volatile(
            "vstm %0, {s16-s31}"
            : : "r" (&gdb_app_context.fpu[16]) : "memory"
        );
    }
#endif

    /* Account for 8-byte alignment padding (xPSR bit 9) */
    if (gdb_app_context.xpsr & (1UL << 9)) {
        frame_size += 4U;
    }

    gdb_app_context.sp = (uint32_t)stack_frame + frame_size;

    /* Clear MON_STEP to prevent continuous stepping */
    DEMCR &= ~DEMCR_MON_STEP;

    /* Set MON_REQ to indicate we want to stay in debug mode */
    DEMCR |= DEMCR_MON_REQ;

    /* Clear debug fault status */
    DFSR = DFSR;

    /* Step-past-breakpoint: when continuing or stepping from a breakpoint
     * address, the FPB was temporarily disabled and MON_STEP was set.
     * Re-arm the FPB now that the CPU has advanced past it. */
    if (gdb_bp_step_addr) {
        uint32_t bp_addr = gdb_bp_step_addr;
        int resume = gdb_bp_step_resume;
        gdb_bp_step_addr = 0;
        gdb_bp_step_resume = 0;
#if GDB_ENABLE_BREAKPOINTS
        gdb_fpb_set(bp_addr);
#endif
        if (resume) {
            /* Auto-continue (from 'c' command): don't notify GDB */
            DEMCR &= ~DEMCR_MON_REQ;
            goto context_restore;
        }
        /* User step (from 's' command): fall through to halt + notify */
    }

    /* The stop reply is sent by gdb_stub_poll(), which owns the TX path. */
    gdb_app_halted = 1;
    gdb_halt_notify = 1;

    /* DBGMCU peripheral freeze only works in halting debug, not in
     * DebugMonitor mode: watchdogs keep running and are refreshed by the
     * injected platform hook from the idle loop. */
    while (gdb_app_halted) {
        gdb_core_halt_idle();
    }
    /* Last: the final poll may still have taken the link for its replies */
    gdb_core_on_resume();

    /*
     * Resuming: write modified context back to the stack frame
     * so the exception return restores the (possibly modified) state.
     */
context_restore:
    stack_frame[0] = gdb_app_context.r[0];
    stack_frame[1] = gdb_app_context.r[1];
    stack_frame[2] = gdb_app_context.r[2];
    stack_frame[3] = gdb_app_context.r[3];
    stack_frame[4] = gdb_app_context.r[12];
    stack_frame[5] = gdb_app_context.lr;
    stack_frame[6] = gdb_app_context.pc;
    stack_frame[7] = gdb_app_context.xpsr;

#if GDB_ENABLE_FPU
    if ((gdb_app_context.exc_return & (1UL << 4)) == 0) {
        memcpy(&stack_frame[8], (void *)gdb_app_context.fpu, 16 * 4);
        stack_frame[8 + 16] = gdb_app_context.fpu[32]; /* FPSCR */

        /* Restore S16-S31 */
        __asm volatile(
            "vldm %0, {s16-s31}"
            : : "r" (&gdb_app_context.fpu[16]) : "memory"
        );
    }
#endif

    /*
     * Restore R4-R11 from saved context.
     * After this, the naked handler returns via BX LR (EXC_RETURN),
     * which restores R0-R3, R12, LR, PC, xPSR from the stack.
     *
     * Note: we use inline asm here because the C compiler may have
     * used R4-R11 for local variables. We restore them last, right
     * before the function returns to the naked wrapper.
     */
    __asm volatile(
        "ldr   r0, =gdb_app_context      \n"
        "adds  r0, r0, #16               \n"  /* offset to r[4] */
        "ldm   r0, {r4-r11}              \n"
        ::: "r0", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "memory"
    );

    /*
     * Return: the naked DebugMon_Handler jumped here with 'b',
     * so a normal function return (BX LR) executes the EXC_RETURN
     * payload, popping the hardware frame and resuming the app.
     */
}

/*******************************************************************************
 * Public API
 ******************************************************************************/

void gdb_debugmon_enable(uint8_t priority)
{
    /* C_DEBUGEN may be set by a flash tool (ST-Link, J-Link) and persist
     * after disconnect (survives system reset, only cleared by power-on reset).
     *
     * ARMv7-M C1.6.2: when C_DEBUGEN=1, ALL debug events (FPB, DWT, etc.)
     * cause entry to Debug state (halting debug).  MON_EN is IGNORED.
     * DebugMonitor never fires.
     *
     * DDI0403E C1.6.1: "Writes to C_DEBUGEN from the processor are ignored."
     * Only the DAP (JTAG/SWD) can clear it.  We attempt the write anyway
     * (some implementations may allow it), then verify. */
    volatile uint32_t *dhcsr = (volatile uint32_t *)0xE000EDF0UL;
    if (*dhcsr & (1UL << 0)) {  /* C_DEBUGEN */
        /* Attempt to clear — processor write is typically ignored */
        *dhcsr = (0xA05FUL << 16) | 0UL;
        __DSB();

        if (*dhcsr & (1UL << 0)) {
            /* Still set — FPB/DWT debug events will cause hard halt instead
             * of DebugMonitor.  Skip FPB/DWT init so breakpoint commands
             * return error rather than freezing the board. */
            GDB_ERROR("DEBUGMON", "C_DEBUGEN=1 (flash tool residue), cannot clear. "
                       "Power-cycle board for monitor-mode debug. "
                       "FPB/DWT breakpoints DISABLED.");

            /* Still enable DebugMonitor for manual halt via MON_PEND */
            DEMCR |= DEMCR_TRCENA | DEMCR_MON_EN;
            volatile uint8_t *shpr = (volatile uint8_t *)SHPR3_ADDR;
            shpr[0] = (uint8_t)(priority << 4);
            gdb_app_halted = 0;
            return;
        }

        GDB_INFO("DEBUGMON", "C_DEBUGEN cleared successfully");
    }

    /* Enable trace and DebugMonitor */
    DEMCR |= DEMCR_TRCENA | DEMCR_MON_EN;

    /* Set DebugMonitor priority (exception #12 = SHPR3 byte 0).
     * Priority value is shifted to the upper bits per ARM convention. */
    volatile uint8_t *shpr = (volatile uint8_t *)SHPR3_ADDR;
    shpr[0] = (uint8_t)(priority << 4);

    gdb_app_halted = 0;

#if GDB_ENABLE_BREAKPOINTS
    gdb_fpb_init(FPB_CTRL_ADDR, FPB_COMP0_ADDR);
#endif
#if GDB_ENABLE_WATCHPOINTS
    gdb_dwt_init(DWT_CTRL_ADDR, DWT_COMP0_ADDR);
#endif

    GDB_INFO("DEBUGMON", "Enabled with priority %u", priority);
}

int gdb_debugmon_halt(void)
{
    /* With a probe's C_DEBUGEN set the core would enter halting debug and
     * freeze with nobody to resume it: refuse instead. */
    if ((*(volatile uint32_t *)0xE000EDF0UL & (1UL << 0)) != 0U) {
        return -1;
    }

    /* Set MON_REQ and pend the DebugMonitor exception */
    DEMCR |= DEMCR_MON_REQ | DEMCR_MON_PEND;

    /* DSB + ISB to ensure the pend takes effect */
    __DSB();
    __ISB();
    return 0;
}

void gdb_debugmon_resume(void)
{
    /* Clear MON_REQ to break the halt loop */
    DEMCR &= ~DEMCR_MON_REQ;
    gdb_app_halted = 0;
}

void gdb_debugmon_step(void)
{
    /* Set MON_STEP: CPU will execute one instruction, then re-enter DebugMon */
    DEMCR |= DEMCR_MON_STEP;
    gdb_debugmon_resume();
}

int gdb_debugmon_write_register(int reg_num, uint32_t value)
{
    if (reg_num >= 0 && reg_num <= 12) {
        gdb_app_context.r[reg_num] = value;
    } else if (reg_num == 13) {
        gdb_app_context.sp = value;
    } else if (reg_num == 14) {
        gdb_app_context.lr = value;
    } else if (reg_num == 15) {
        gdb_app_context.pc = value;
    } else if (reg_num == 16) {
        /* Writing back xPSR might be tricky; only user-settable bits */
        gdb_app_context.xpsr = value;
    } else {
        return -1;
    }
    return 0;
}

#endif /* GDB_ENABLE_DEBUG_MONITOR */
