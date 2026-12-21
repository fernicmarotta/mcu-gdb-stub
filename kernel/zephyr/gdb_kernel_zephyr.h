#ifndef GDB_KERNEL_ZEPHYR_H
#define GDB_KERNEL_ZEPHYR_H

#include <mcu-gdb-stub/gdb_kernel.h>

/* Read-only view of the Zephyr kernel (Cortex-M, PendSV context switch).
 * Built inside the Zephyr build so struct k_thread matches the Kconfig. */
const gdb_kernel_ops_t *gdb_kernel_zephyr(void);

#endif
