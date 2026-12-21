#include <gdb_target_stm32h7.h>
#include <stdint.h>
#include <stddef.h>

static const gdb_memory_region_t stm32h743_memory[] = {
    {0x08000000, 0x200000, "flash", MEM_TYPE_FLASH, 0x20000},
    {0x00000000, 0x10000, "itcm", MEM_TYPE_RAM_EXEC, 0},
    {0x20000000, 0x20000, "dtcm", MEM_TYPE_RAM, 0},
    {0x24000000, 0x80000, "axi_sram", MEM_TYPE_RAM, 0},
    {0x30000000, 0x20000, "ahb_sram1", MEM_TYPE_RAM, 0},
    {0x30020000, 0x20000, "ahb_sram2", MEM_TYPE_RAM, 0},
    {0x30040000, 0x8000, "ahb_sram3", MEM_TYPE_RAM, 0},
    {0x38000000, 0x10000, "sram4", MEM_TYPE_RAM, 0},
    {0x38800000, 0x1000, "backup_sram", MEM_TYPE_RAM, 0},
    {0x40000000, 0x20000000, "peripherals", MEM_TYPE_RAM, 0},
    {0xE0000000, 0x100000, "ppb", MEM_TYPE_RAM, 0},
};

static const gdb_target_config_t stm32h743_config = {
    .name = "STM32H743",
    .memory_regions = stm32h743_memory,
    .memory_region_count = sizeof(stm32h743_memory) / sizeof(stm32h743_memory[0]),
};

const gdb_target_config_t *gdb_target_stm32h7(void)
{
    return &stm32h743_config;
}

#define IWDG1_KR             (*(volatile uint32_t *)0x58004800UL)
#define IWDG_KEY_RELOAD      0xAAAAU

void gdb_stm32h7_iwdg1_refresh(void)
{
    IWDG1_KR = IWDG_KEY_RELOAD;
}
