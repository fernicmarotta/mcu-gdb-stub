#ifndef GDB_KERNEL_H
#define GDB_KERNEL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDB_THREAD_ID_SINGLE  1U

typedef enum {
    GDB_THREAD_STATE_UNKNOWN = 0,
    GDB_THREAD_STATE_RUNNING,
    GDB_THREAD_STATE_READY,
    GDB_THREAD_STATE_BLOCKED,
    GDB_THREAD_STATE_SUSPENDED,
    GDB_THREAD_STATE_TERMINATED,
} gdb_thread_state_t;

typedef struct {
    const char *name;           /* may be NULL */
    int priority;
    gdb_thread_state_t state;
} gdb_thread_info_t;

/* Read-only view of an RTOS kernel. Implementations only read kernel
 * structures (validated with gdb_mem_allowed); they never call the RTOS. */
typedef struct {
    int      (*enumerate)(uint32_t *ids, int max);
    int      (*info)(uint32_t id, gdb_thread_info_t *out);
    uint32_t (*current)(void);
    int      (*read_regs)(uint32_t id, uint32_t *regs, size_t count);
} gdb_kernel_ops_t;

#ifdef __cplusplus
}
#endif

#endif
