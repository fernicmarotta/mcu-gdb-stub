#ifndef TARGET_SPY_H
#define TARGET_SPY_H

#include <gdb_stub_target.h>
#include <stdint.h>

#define TARGET_SPY_RAM_SIZE   8192U
#define TARGET_SPY_FLASH_SIZE 4096U

const gdb_target_config_t *target_spy_config(void);
void target_spy_init(void);
uint8_t *target_spy_ram(void);
uint32_t target_spy_ram_address(uint32_t offset);
uint32_t target_spy_flash_address(uint32_t offset);

#endif
