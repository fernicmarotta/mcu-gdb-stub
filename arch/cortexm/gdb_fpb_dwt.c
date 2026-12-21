#include "gdb_fpb_dwt.h"
#include <gdb_debug.h>

/*******************************************************************************
 * FPB (Flash Patch and Breakpoint)
 *
 * Supports both FPBv1 (Cortex-M3/M4) and FPBv2 (Cortex-M7).
 * Revision detected from FP_CTRL[31:28].
 ******************************************************************************/

#if GDB_ENABLE_BREAKPOINTS

#define FPB_MAX_COMPARATORS 16

/* FP_CTRL bit fields */
#define FP_CTRL_ENABLE   (1UL << 0)
#define FP_CTRL_KEY      (1UL << 1)
#define FP_CTRL_REV_MASK (0xFUL << 28)
#define FP_CTRL_REV_SHIFT 28

static struct {
    volatile uint32_t *ctrl;
    volatile uint32_t *comp;     /* FP_COMP0 base */
    uint32_t  num_comp;          /* Number of code comparators */
    uint32_t  used[FPB_MAX_COMPARATORS]; /* Tracked addresses (0 = free) */
    uint8_t   rev;               /* 0 = FPBv1, 1 = FPBv2 */
} g_fpb;

void gdb_fpb_init(uint32_t fpb_ctrl_addr, uint32_t fpb_comp_addr)
{
    g_fpb.ctrl = (volatile uint32_t *)fpb_ctrl_addr;
    g_fpb.comp = (volatile uint32_t *)fpb_comp_addr;

    uint32_t ctrl = *g_fpb.ctrl;

    /* Number of code comparators: bits [7:4] (lo) + bits [14:12] (hi) */
    uint32_t num_lo = (ctrl >> 4) & 0x0FU;
    uint32_t num_hi = (ctrl >> 12) & 0x07U;
    g_fpb.num_comp = (num_hi << 4) | num_lo;
    if (g_fpb.num_comp > FPB_MAX_COMPARATORS) {
        g_fpb.num_comp = FPB_MAX_COMPARATORS;
    }

    /* Detect FPB revision */
    g_fpb.rev = (uint8_t)((ctrl & FP_CTRL_REV_MASK) >> FP_CTRL_REV_SHIFT);

    /* Clear all comparators */
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        g_fpb.comp[i] = 0;
        g_fpb.used[i] = 0;
    }

    /* Enable FPB (KEY bit must be set when writing ENABLE) */
    *g_fpb.ctrl = FP_CTRL_ENABLE | FP_CTRL_KEY;

    GDB_INFO("FPB", "Initialized: %u comparators, rev %u",
             g_fpb.num_comp, g_fpb.rev);
}

/**
 * Encode a breakpoint address into the FP_COMP register value.
 */
static uint32_t fpb_encode(uint32_t addr)
{
    if (g_fpb.rev >= 1) {
        /* FPBv2 (Cortex-M7): address in [31:1], enable in [0] */
        return (addr & ~1UL) | 1UL;
    }

    /* FPBv1 (Cortex-M3/M4): COMP in [28:2], REPLACE in [31:30], ENABLE in [0] */
    uint32_t comp = (addr & 0x1FFFFFFCUL);
    if (addr & 2UL) {
        comp |= (2UL << 30);  /* Upper halfword breakpoint */
    } else {
        comp |= (1UL << 30);  /* Lower halfword breakpoint */
    }
    comp |= 1UL; /* Enable */
    return comp;
}

int gdb_fpb_set(uint32_t addr)
{
    /* Check if already set */
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        if (g_fpb.used[i] == (addr & ~1UL)) {
            return (int)i; /* Already set */
        }
    }

    /* Find free comparator */
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        if (g_fpb.used[i] == 0) {
            g_fpb.used[i] = addr & ~1UL;
            g_fpb.comp[i] = fpb_encode(addr);
            GDB_DEBUG("FPB", "Set breakpoint %u at 0x%08X", i, addr);
            return (int)i;
        }
    }

    GDB_WARN("FPB", "No free comparator for 0x%08X", addr);
    return -1;
}

int gdb_fpb_clear(uint32_t addr)
{
    uint32_t target = addr & ~1UL;
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        if (g_fpb.used[i] == target) {
            g_fpb.comp[i] = 0;
            g_fpb.used[i] = 0;
            GDB_DEBUG("FPB", "Cleared breakpoint %u at 0x%08X", i, addr);
            return 0;
        }
    }
    return -1;
}

void gdb_fpb_clear_all(void)
{
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        g_fpb.comp[i] = 0;
        g_fpb.used[i] = 0;
    }
    GDB_DEBUG("FPB", "Cleared all breakpoints");
}

int gdb_fpb_is_set(uint32_t addr)
{
    uint32_t target = addr & ~1UL;
    for (uint32_t i = 0; i < g_fpb.num_comp; i++) {
        if (g_fpb.used[i] == target) {
            return 1;
        }
    }
    return 0;
}

#endif /* GDB_ENABLE_BREAKPOINTS */

/*******************************************************************************
 * DWT (Data Watchpoint and Trace)
 *
 * Each comparator has 3 registers at 16-byte spacing:
 *   DWT_COMPn     = base + 16*n       (comparison address)
 *   DWT_MASKn     = base + 16*n + 4   (address mask: 2^MASK bytes)
 *   DWT_FUNCTIONn = base + 16*n + 8   (function select)
 ******************************************************************************/

#if GDB_ENABLE_WATCHPOINTS

#define DWT_MAX_COMPARATORS 8

/* Offsets within each comparator block (16 bytes per comparator) */
#define DWT_COMP_OFF      0x00
#define DWT_MASK_OFF      0x04
#define DWT_FUNCTION_OFF  0x08
#define DWT_COMP_STRIDE   0x10   /* 16 bytes between comparators */

/* DWT_FUNCTION fields */
#define DWT_FUNC_DISABLED   0x0U
#define DWT_FUNC_MATCHED    (1UL << 24) /* MATCHED bit (read-only) */

/* DWT_CTRL fields */
#define DWT_CTRL_NUMCOMP_SHIFT 28
#define DWT_CTRL_NUMCOMP_MASK  (0xFUL << DWT_CTRL_NUMCOMP_SHIFT)

static struct {
    volatile uint32_t *ctrl;
    uint32_t  comp_base;         /* DWT_COMP0 address */
    uint32_t  num_comp;          /* Number of comparators */
    uint32_t  used_addr[DWT_MAX_COMPARATORS]; /* Tracked addresses (0 = free) */
    uint8_t   used_func[DWT_MAX_COMPARATORS]; /* Tracked function type */
} g_dwt;

static inline volatile uint32_t *dwt_comp_reg(uint32_t n)
{
    return (volatile uint32_t *)(g_dwt.comp_base + n * DWT_COMP_STRIDE + DWT_COMP_OFF);
}

static inline volatile uint32_t *dwt_mask_reg(uint32_t n)
{
    return (volatile uint32_t *)(g_dwt.comp_base + n * DWT_COMP_STRIDE + DWT_MASK_OFF);
}

static inline volatile uint32_t *dwt_func_reg(uint32_t n)
{
    return (volatile uint32_t *)(g_dwt.comp_base + n * DWT_COMP_STRIDE + DWT_FUNCTION_OFF);
}

/**
 * Compute DWT_MASK value for a given byte size.
 * MASK = log2(next_power_of_2(size)).
 * E.g., size=1 → 0, size=2 → 1, size=4 → 2, size=8 → 3.
 */
static uint32_t dwt_mask_for_size(uint32_t size)
{
    if (size <= 1) return 0;
    uint32_t mask = 0;
    uint32_t v = size - 1;
    while (v >>= 1) {
        mask++;
    }
    /* Round up if not power of 2 */
    if (size & (size - 1)) {
        mask++;
    }
    return mask;
}

void gdb_dwt_init(uint32_t dwt_ctrl_addr, uint32_t dwt_comp_addr)
{
    g_dwt.ctrl = (volatile uint32_t *)dwt_ctrl_addr;
    g_dwt.comp_base = dwt_comp_addr;

    uint32_t ctrl = *g_dwt.ctrl;
    g_dwt.num_comp = (ctrl & DWT_CTRL_NUMCOMP_MASK) >> DWT_CTRL_NUMCOMP_SHIFT;
    if (g_dwt.num_comp > DWT_MAX_COMPARATORS) {
        g_dwt.num_comp = DWT_MAX_COMPARATORS;
    }

    /* Disable all comparators */
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        *dwt_func_reg(i) = DWT_FUNC_DISABLED;
        g_dwt.used_addr[i] = 0;
        g_dwt.used_func[i] = 0;
    }

    GDB_INFO("DWT", "Initialized: %u comparators", g_dwt.num_comp);
}

int gdb_dwt_set(uint32_t addr, uint32_t size, gdb_dwt_watch_type_t type)
{
    /* Check if already set at this address */
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        if (g_dwt.used_addr[i] == addr && g_dwt.used_func[i] != 0) {
            return (int)i;
        }
    }

    /* Find free comparator */
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        if (g_dwt.used_func[i] == 0) {
            uint32_t mask = dwt_mask_for_size(size);

            *dwt_comp_reg(i) = addr;
            *dwt_mask_reg(i) = mask;
            *dwt_func_reg(i) = (uint32_t)type;

            g_dwt.used_addr[i] = addr;
            g_dwt.used_func[i] = (uint8_t)type;

            GDB_DEBUG("DWT", "Set watchpoint %u at 0x%08X size=%u type=%u mask=%u",
                      i, addr, size, (unsigned)type, mask);
            return (int)i;
        }
    }

    GDB_WARN("DWT", "No free comparator for 0x%08X", addr);
    return -1;
}

int gdb_dwt_clear(uint32_t addr)
{
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        if (g_dwt.used_addr[i] == addr && g_dwt.used_func[i] != 0) {
            *dwt_func_reg(i) = DWT_FUNC_DISABLED;
            g_dwt.used_addr[i] = 0;
            g_dwt.used_func[i] = 0;
            GDB_DEBUG("DWT", "Cleared watchpoint %u at 0x%08X", i, addr);
            return 0;
        }
    }
    return -1;
}

void gdb_dwt_clear_all(void)
{
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        *dwt_func_reg(i) = DWT_FUNC_DISABLED;
        g_dwt.used_addr[i] = 0;
        g_dwt.used_func[i] = 0;
    }
    GDB_DEBUG("DWT", "Cleared all watchpoints");
}

int gdb_dwt_get_trap_info(uint32_t *addr, gdb_dwt_watch_type_t *type)
{
    /* Check DWT_FUNCTION.MATCHED bit for each active comparator */
    for (uint32_t i = 0; i < g_dwt.num_comp; i++) {
        if (g_dwt.used_func[i] != 0) {
            uint32_t func = *dwt_func_reg(i);
            if (func & DWT_FUNC_MATCHED) {
                if (addr) *addr = g_dwt.used_addr[i];
                if (type) *type = (gdb_dwt_watch_type_t)g_dwt.used_func[i];
                /* MATCHED bit is cleared by reading DWT_FUNCTION */
                return 0;
            }
        }
    }
    return -1;
}

#endif /* GDB_ENABLE_WATCHPOINTS */
