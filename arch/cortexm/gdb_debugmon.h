#ifndef GDB_DEBUGMON_H
#define GDB_DEBUGMON_H

#include <gdb_stub_config.h>
#include <stdint.h>

#if GDB_ENABLE_DEBUG_MONITOR

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************
 * Context saved when application is halted in DebugMonitor
 ******************************************************************************/

typedef struct {
    uint32_t r[13];        /* R0-R12 */
    uint32_t sp;           /* Application SP (MSP or PSP before exception) */
    uint32_t lr;           /* Application LR */
    uint32_t pc;           /* Application PC (return address) */
    uint32_t xpsr;         /* Application xPSR */
    uint32_t exc_return;   /* EXC_RETURN from LR at exception entry */
#if GDB_ENABLE_FPU
    uint32_t fpu[33];      /* S0-S31 + FPSCR */
#endif
} gdb_debugmon_context_t;

/** Saved application context, populated by DebugMon_Handler */
extern volatile gdb_debugmon_context_t gdb_app_context;

/** Non-zero when the application is halted inside DebugMonitor */
extern volatile int gdb_app_halted;

/** Set to 1 by DebugMon when halt occurs; ISR sends stop reply and clears */
extern volatile int gdb_halt_notify;

/** Breakpoint address being stepped past (0 = none).
 *  Set by continue/step handlers when resuming from a breakpoint.
 *  DebugMon re-arms the FPB comparator after the single-step completes. */
extern volatile uint32_t gdb_bp_step_addr;

/** 1 = auto-resume after step-past (continue cmd), 0 = halt (user step cmd) */
extern volatile int gdb_bp_step_resume;

/*******************************************************************************
 * API
 ******************************************************************************/

/**
 * Enable the DebugMonitor exception.
 * Sets MON_EN in DEMCR and configures DebugMonitor priority.
 * Must be called before any debug events can be caught.
 *
 * @param priority  DebugMonitor priority (must be > ETH ISR priority, i.e.
 *                  numerically higher). Typical value: 3.
 */
void gdb_debugmon_enable(uint8_t priority);

/**
 * Request halt of the application from software.
 * Triggers the DebugMonitor exception via MON_REQ + MON_PEND.
 * Used to implement GDB Ctrl-C (break).
 */
int gdb_debugmon_halt(void);

/**
 * Resume application execution.
 * Clears MON_REQ so the DebugMonitor halt loop exits.
 * Called by the GDB 'c' (continue) command handler.
 */
void gdb_debugmon_resume(void);

/**
 * Single-step the application.
 * Sets MON_STEP in DEMCR, then resumes. The CPU executes one instruction
 * and re-enters DebugMonitor.
 * Called by the GDB 's' (step) command handler.
 */
void gdb_debugmon_step(void);

/**
 * Write a register value into the saved application context.
 * Used by GDB 'P' (write register) and 'G' (write all registers) commands.
 *
 * @param reg_num   Register number (0-12 for R0-R12, 13=SP, 14=LR, 15=PC, 16=xPSR)
 * @param value     Value to write
 * @return 0 on success, -1 on invalid register number
 */
int gdb_debugmon_write_register(int reg_num, uint32_t value);

#ifdef __cplusplus
}
#endif

#endif /* GDB_ENABLE_DEBUG_MONITOR */
#endif /* GDB_DEBUGMON_H */
