#ifndef GDB_CORE_H
#define GDB_CORE_H

#include <gdb_kernel.h>
#include <gdb_stub_target.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Internal services shared by core, arch and transports. */
const gdb_kernel_ops_t *gdb_core_kernel(void);
const gdb_target_config_t *gdb_core_target(void);
int      gdb_core_write(const void *buf, size_t len);
uint32_t gdb_core_now_ms(void);
void     gdb_core_flush(void);

/* Halt is deferred to the end of gdb_stub_poll(): pending DebugMonitor from
 * thread mode is taken at once and must not find the poll guard held. */
void     gdb_core_request_halt(bool reply_owed);
bool     gdb_core_non_stop(void);
void     gdb_core_set_non_stop(bool enable);
int      gdb_core_send_stop_reply(int fd);
void     gdb_core_halt_idle(void);
void     gdb_core_on_resume(void);

#endif
