#ifndef KERNEL_SPY_H
#define KERNEL_SPY_H

#include <gdb_kernel.h>
#include <stddef.h>
#include <stdint.h>

#define KERNEL_SPY_MAX_THREADS 4

const gdb_kernel_ops_t *kernel_spy_ops(void);
void kernel_spy_init(void);
void kernel_spy_arrange_thread(uint32_t id, const char *name, int priority, gdb_thread_state_t state);
void kernel_spy_arrange_current(uint32_t id);
void kernel_spy_arrange_registers(uint32_t id, const uint32_t *regs, size_t count);

#endif
