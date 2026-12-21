#ifndef GDB_ARCH_H
#define GDB_ARCH_H

#include <stddef.h>
#include <stdint.h>

#include <gdb_stub_config.h>

#if defined(GDB_ARCH_CORTEXM)
#include <gdb_arch_cortexm.h>
#define GDB_ARCH_NUM_REGS  GDB_CORTEXM_NUM_REGS
/* Must match the target description sent in qXfer:features */
#if GDB_ENABLE_FPU
#define GDB_ARCH_NUM_REPORTED_REGS  GDB_CORTEXM_NUM_REGS
#else
#define GDB_ARCH_NUM_REPORTED_REGS  GDB_CORTEXM_NUM_CORE_REGS
#endif
#else
#error "No architecture selected (GDB_ARCH_*)"
#endif

/* Registers of a thread in GDB 'g' packet order. Uses the DebugMonitor
 * context for the current thread when halted, else the kernel view. */
int gdb_arch_read_registers(uint32_t thread_id, uint32_t *regs, size_t count);

/* Writes apply to the halted thread only; regnum follows the target description. */
int gdb_arch_write_register(uint32_t thread_id, int regnum, const uint8_t *value, size_t len);
int gdb_arch_write_registers(uint32_t thread_id, const uint32_t *regs, size_t count);

int gdb_arch_send_target_xml(int fd, size_t off, size_t len);

void gdb_arch_system_reset(void);

#endif /* GDB_ARCH_H */
