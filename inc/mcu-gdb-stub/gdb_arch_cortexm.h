#ifndef GDB_ARCH_CORTEXM_H
#define GDB_ARCH_CORTEXM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed layout whatever the FPU configuration: the library reports the FPU
 * words only when built for a hard-float target. */
#define GDB_CORTEXM_NUM_CORE_REGS 17U   /* r0-r12, sp, lr, pc, xpsr */
#define GDB_CORTEXM_NUM_FPU_REGS  33U   /* d0-d15 as 32 words + fpscr */
#define GDB_CORTEXM_NUM_REGS      (GDB_CORTEXM_NUM_CORE_REGS + GDB_CORTEXM_NUM_FPU_REGS)

enum {
    /* Core registers */
    GDB_CORTEXM_REG_R0 = 0,
    GDB_CORTEXM_REG_R1,
    GDB_CORTEXM_REG_R2,
    GDB_CORTEXM_REG_R3,
    GDB_CORTEXM_REG_R4,
    GDB_CORTEXM_REG_R5,
    GDB_CORTEXM_REG_R6,
    GDB_CORTEXM_REG_R7,
    GDB_CORTEXM_REG_R8,
    GDB_CORTEXM_REG_R9,
    GDB_CORTEXM_REG_R10,
    GDB_CORTEXM_REG_R11,
    GDB_CORTEXM_REG_R12,
    GDB_CORTEXM_REG_SP,
    GDB_CORTEXM_REG_LR,
    GDB_CORTEXM_REG_PC,
    GDB_CORTEXM_REG_XPSR,
    /* FPU registers: d0-d15 (each is 2 x 32-bit words) */
    GDB_CORTEXM_REG_D0_LO,
    GDB_CORTEXM_REG_D0_HI,
    GDB_CORTEXM_REG_D1_LO,
    GDB_CORTEXM_REG_D1_HI,
    GDB_CORTEXM_REG_D2_LO,
    GDB_CORTEXM_REG_D2_HI,
    GDB_CORTEXM_REG_D3_LO,
    GDB_CORTEXM_REG_D3_HI,
    GDB_CORTEXM_REG_D4_LO,
    GDB_CORTEXM_REG_D4_HI,
    GDB_CORTEXM_REG_D5_LO,
    GDB_CORTEXM_REG_D5_HI,
    GDB_CORTEXM_REG_D6_LO,
    GDB_CORTEXM_REG_D6_HI,
    GDB_CORTEXM_REG_D7_LO,
    GDB_CORTEXM_REG_D7_HI,
    GDB_CORTEXM_REG_D8_LO,
    GDB_CORTEXM_REG_D8_HI,
    GDB_CORTEXM_REG_D9_LO,
    GDB_CORTEXM_REG_D9_HI,
    GDB_CORTEXM_REG_D10_LO,
    GDB_CORTEXM_REG_D10_HI,
    GDB_CORTEXM_REG_D11_LO,
    GDB_CORTEXM_REG_D11_HI,
    GDB_CORTEXM_REG_D12_LO,
    GDB_CORTEXM_REG_D12_HI,
    GDB_CORTEXM_REG_D13_LO,
    GDB_CORTEXM_REG_D13_HI,
    GDB_CORTEXM_REG_D14_LO,
    GDB_CORTEXM_REG_D14_HI,
    GDB_CORTEXM_REG_D15_LO,
    GDB_CORTEXM_REG_D15_HI,
    /* FPSCR */
    GDB_CORTEXM_REG_FPSCR,
};

#define GDB_CORTEXM_EXC_RETURN_BASIC_FRAME  (1U << 4)   /* 0: FPU context stacked */
#define GDB_CORTEXM_EXC_RETURN_THREAD_PSP   0xFFFFFFFDU

/* Context of a switched-out thread, as saved by the RTOS port.
 * Each kernel view fills it from its own TCB/stack layout. */
typedef struct {
    uint32_t r4_r11[8];
    const uint32_t *s16_s31;   /* NULL when not saved */
    uint32_t exc_return;       /* selects basic or FPU-extended hardware frame */
    uint32_t hw_frame;         /* address of the hardware-stacked frame */
} gdb_cortexm_switch_ctx_t;

int gdb_cortexm_regs_from_switch(const gdb_cortexm_switch_ctx_t *ctx,
                                 uint32_t *regs, size_t count);

/* Reads n consecutive words after validating the range. */
int gdb_cortexm_read_words(uint32_t addr, uint32_t *out, size_t n);

#ifdef __cplusplus
}
#endif

#endif
