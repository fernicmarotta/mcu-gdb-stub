#ifndef GDB_MEMORY_POLICY_H
#define GDB_MEMORY_POLICY_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* 1 when [addr, addr+len) lies in one region of the injected memory map
 * (and is writable for write != 0); kernel views check every pointer with it. */
int gdb_mem_allowed(uint32_t addr, size_t len, int write);
#ifdef __cplusplus
}
#endif

#endif
