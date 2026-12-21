#ifndef GDB_PACKET_SIZE_H
#define GDB_PACKET_SIZE_H

#include <gdb_stub_config.h>
#include <stddef.h>

unsigned gdb_packet_size_get_effective(void);
size_t gdb_packet_size_limit_qxfer_chunk(size_t requested);

#endif
