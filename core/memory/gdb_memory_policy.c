#include <gdb_memory_policy.h>
#include <gdb_stub_config.h>
#include <gdb_core.h>

int gdb_mem_allowed(uint32_t addr, size_t len, int write)
{
#if GDB_ENABLE_MEMORY_VALIDATION
    const gdb_target_config_t *cfg = gdb_core_target();
    if (!cfg) {
        return 0;
    }

    uint32_t last = addr + (len ? (uint32_t)(len - 1u) : 0u);
    if (last < addr) {
        return 0;
    }

    for (uint32_t i = 0; i < cfg->memory_region_count; i++) {
        const gdb_memory_region_t *r = &cfg->memory_regions[i];
        uint32_t r_last = r->base + (r->size - 1u);
        if (addr >= r->base && last <= r_last) {
            return (write && r->type == MEM_TYPE_FLASH) ? 0 : 1;
        }
    }
    return 0;
#else
    (void)addr; (void)len; (void)write;
    return 1;
#endif
}
