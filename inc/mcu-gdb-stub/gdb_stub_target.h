#ifndef GDB_STUB_TARGET_H
#define GDB_STUB_TARGET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MEM_TYPE_FLASH,
    MEM_TYPE_RAM,
    MEM_TYPE_RAM_EXEC,
    MEM_TYPE_PERIPH,
    MEM_TYPE_SYSTEM
} gdb_mem_type_t;

typedef struct {
    uint32_t base;
    uint32_t size;
    const char *name;
    gdb_mem_type_t type;
    uint32_t blocksize;
} gdb_memory_region_t;

/* Memory map of the MCU: drives GDB's memory-map and every access check.
 * Flash regions are read-only for the stub. */
typedef struct {
    const char *name;
    const gdb_memory_region_t *memory_regions;
    uint32_t memory_region_count;
} gdb_target_config_t;

#ifdef __cplusplus
}
#endif

#endif
