#include "target_spy.h"
#include <string.h>

#define FLASH_BLOCK_SIZE 0x400U

static uint8_t ram[TARGET_SPY_RAM_SIZE] __attribute__((aligned(8)));
static const uint8_t flash[TARGET_SPY_FLASH_SIZE] __attribute__((aligned(8)));
static gdb_memory_region_t regions[2];
static gdb_target_config_t config;

const gdb_target_config_t *target_spy_config(void)
{
	return &config;
}

void target_spy_init(void)
{
	memset(ram, 0, sizeof(ram));
	regions[0] = (gdb_memory_region_t){ (uint32_t)(uintptr_t)flash, TARGET_SPY_FLASH_SIZE,
					    "flash", MEM_TYPE_FLASH, FLASH_BLOCK_SIZE };
	regions[1] = (gdb_memory_region_t){ (uint32_t)(uintptr_t)ram, TARGET_SPY_RAM_SIZE,
					    "ram", MEM_TYPE_RAM, 0U };
	config = (gdb_target_config_t){ "spy", regions, 2U };
}

uint8_t *target_spy_ram(void)
{
	return ram;
}

uint32_t target_spy_ram_address(uint32_t offset)
{
	return (uint32_t)(uintptr_t)ram + offset;
}

uint32_t target_spy_flash_address(uint32_t offset)
{
	return (uint32_t)(uintptr_t)flash + offset;
}
