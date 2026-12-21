#ifndef GDB_PLATFORM_H
#define GDB_PLATFORM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All hooks may be called from DebugMonitor: no blocking, no RTOS calls. */
typedef struct {
    uint32_t (*now_ms)(void);            /* optional: free-running time for logs and stats */
    void     (*watchdog_refresh)(void);  /* optional: called continuously while halted */
} gdb_platform_ops_t;

#ifdef __cplusplus
}
#endif

#endif
