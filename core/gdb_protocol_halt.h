#ifndef GDB_PROTOCOL_HALT_H
#define GDB_PROTOCOL_HALT_H
#include <stddef.h>

#define GDB_SIGNAL_TRAP  "S05"
#define GDB_RSP_OK       "OK"
#define GDB_RSP_EMPTY    ""
#define GDB_RSP_ATTACHED "1"
#define GDB_RSP_THREAD_FIRST "m0"
#define GDB_RSP_THREAD_LAST  "l"

int gdb_handle_packet_halt(int fd, const char *pkt, int len);
void gdb_set_noack_mode(int enable);
int gdb_get_noack_mode(void);
#endif
