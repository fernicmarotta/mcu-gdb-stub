#ifndef GDB_KERNEL_RTX5_H
#define GDB_KERNEL_RTX5_H

#include <mcu-gdb-stub/gdb_kernel.h>

/* Read-only view of Keil RTX5 (CMSIS-RTOS2). Compile it in the consumer's
 * build so rtx_os.h matches the RTX version actually linked. */
const gdb_kernel_ops_t *gdb_kernel_rtx5(void);

#endif
