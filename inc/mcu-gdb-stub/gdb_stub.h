#ifndef GDB_STUB_H
#define GDB_STUB_H

#include "gdb_platform.h"
#include "gdb_link.h"
#include "gdb_kernel.h"
#include "gdb_stub_target.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const gdb_platform_ops_t  *platform;  /* optional */
    const gdb_link_ops_t      *link;      /* required */
    const gdb_target_config_t *target;    /* required: memory map */
    const gdb_kernel_ops_t    *kernel;    /* NULL: baremetal, single thread */
} gdb_stub_cfg_t;

int gdb_stub_init(const gdb_stub_cfg_t *cfg);

/* Drain the link, process complete RSP packets and send pending stop replies.
 * Call from a service IRQ, a superloop or a thread; DebugMonitor calls it
 * itself while the target is halted. */
void gdb_stub_poll(void);

#ifdef __cplusplus
}
#endif

#endif
