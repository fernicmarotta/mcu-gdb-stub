#ifndef GDB_TARGET_STM32H7_H
#define GDB_TARGET_STM32H7_H

#include "gdb_stub_target.h"

#ifdef __cplusplus
extern "C" {
#endif

/* STM32H743 memory map, for gdb_stub_cfg_t.target */
const gdb_target_config_t *gdb_target_stm32h7(void);

/* Ready-made gdb_platform_ops_t.watchdog_refresh for IWDG1 */
void gdb_stm32h7_iwdg1_refresh(void);

#ifdef __cplusplus
}
#endif

#endif
