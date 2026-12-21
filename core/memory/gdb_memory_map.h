#ifndef GDB_MEMORY_MAP_H
#define GDB_MEMORY_MAP_H

#include <stddef.h>

int gdb_target_send_memory_map(int fd, size_t off, size_t len);

#endif
