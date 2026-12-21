#ifndef GDB_LINK_H
#define GDB_LINK_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Byte stream to the GDB client (UART, USB CDC, uIP TCP...).
 * All hooks may be called from DebugMonitor: no blocking, no RTOS calls. */
typedef struct {
    int    (*poll_rx)(void *buf, size_t max);   /* bytes read, 0 if none */
    int    (*tx)(const void *buf, size_t len);  /* bytes accepted, < 0 on error */
    size_t (*tx_space)(void);                   /* optional: free TX space for backpressure */
    void   (*flush)(void);                      /* optional: called at the end of each poll */
    void   (*on_resume)(void);                  /* optional: target resumed from halt */
} gdb_link_ops_t;

#ifdef __cplusplus
}
#endif

#endif
