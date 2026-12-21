#ifndef GDB_FPB_DWT_H
#define GDB_FPB_DWT_H

#include <gdb_stub_config.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************
 * FPB (Flash Patch and Breakpoint) - Hardware breakpoints
 ******************************************************************************/

#if GDB_ENABLE_BREAKPOINTS

/**
 * Initialize FPB unit. Reads number of available comparators and enables FPB.
 *
 * @param fpb_ctrl_addr  FPB_CTRL register address (typically 0xE0002000)
 * @param fpb_comp_addr  FPB_COMP0 register address (typically 0xE0002008)
 */
void gdb_fpb_init(uint32_t fpb_ctrl_addr, uint32_t fpb_comp_addr);

/**
 * Set a hardware breakpoint.
 *
 * @param addr  Instruction address (Thumb, bit 0 ignored)
 * @return Comparator index used (>= 0), or -1 if no free comparator
 */
int gdb_fpb_set(uint32_t addr);

/**
 * Clear a hardware breakpoint.
 *
 * @param addr  Instruction address to clear
 * @return 0 on success, -1 if address not found
 */
int gdb_fpb_clear(uint32_t addr);

/**
 * Clear all hardware breakpoints.
 */
void gdb_fpb_clear_all(void);

/**
 * Check if a hardware breakpoint is set at an address.
 *
 * @param addr  Instruction address (Thumb, bit 0 ignored)
 * @return 1 if breakpoint is set, 0 if not
 */
int gdb_fpb_is_set(uint32_t addr);

#endif /* GDB_ENABLE_BREAKPOINTS */

/*******************************************************************************
 * DWT (Data Watchpoint and Trace) - Hardware watchpoints
 ******************************************************************************/

#if GDB_ENABLE_WATCHPOINTS

typedef enum {
    GDB_DWT_WATCH_READ   = 5,   /* DWT_FUNCTION data read */
    GDB_DWT_WATCH_WRITE  = 6,   /* DWT_FUNCTION data write */
    GDB_DWT_WATCH_ACCESS = 7,   /* DWT_FUNCTION data read or write */
} gdb_dwt_watch_type_t;

/**
 * Initialize DWT unit. Reads number of available comparators.
 *
 * @param dwt_ctrl_addr  DWT_CTRL register address (typically 0xE0001000)
 * @param dwt_comp_addr  DWT_COMP0 register address (typically 0xE0001020)
 */
void gdb_dwt_init(uint32_t dwt_ctrl_addr, uint32_t dwt_comp_addr);

/**
 * Set a data watchpoint.
 *
 * @param addr   Data address to watch
 * @param size   Size in bytes (1, 2, 4, ... power-of-2 recommended)
 * @param type   Watchpoint type (read, write, access)
 * @return Comparator index used (>= 0), or -1 if no free comparator
 */
int gdb_dwt_set(uint32_t addr, uint32_t size, gdb_dwt_watch_type_t type);

/**
 * Clear a data watchpoint.
 *
 * @param addr  Data address to clear
 * @return 0 on success, -1 if address not found
 */
int gdb_dwt_clear(uint32_t addr);

/**
 * Clear all data watchpoints.
 */
void gdb_dwt_clear_all(void);

/**
 * Get the address that caused the last DWT trap.
 * Useful for building stop replies with watch:addr info.
 *
 * @param[out] addr  Address of the watchpoint that triggered
 * @param[out] type  Type of the watchpoint (read/write/access)
 * @return 0 on success, -1 if no DWT trap occurred
 */
int gdb_dwt_get_trap_info(uint32_t *addr, gdb_dwt_watch_type_t *type);

#endif /* GDB_ENABLE_WATCHPOINTS */

#ifdef __cplusplus
}
#endif

#endif /* GDB_FPB_DWT_H */
