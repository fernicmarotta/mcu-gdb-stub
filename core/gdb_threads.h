#ifndef GDB_THREADS_H
#define GDB_THREADS_H

#include <stddef.h>
#include <stdint.h>

int      gdb_threads_handle_packet(int fd, const char *pkt, int len);
int      gdb_threads_add_features(char *out, size_t out_sz, int offset);
uint32_t gdb_threads_current(void);
void     gdb_threads_set_general_thread(uint32_t id);
uint32_t gdb_threads_get_general_thread(void);
int      gdb_threads_count(void);

#endif
