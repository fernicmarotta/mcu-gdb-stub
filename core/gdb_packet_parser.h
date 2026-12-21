#ifndef GDB_PACKET_PARSER_H
#define GDB_PACKET_PARSER_H

#include <stddef.h>

typedef int (*gdb_packet_handler_t)(int fd, const char *pkt, int len);

typedef struct {
    const char *pattern;        /* Pattern to match (e.g., "qXfer:memory-map:read::") */
    size_t pattern_len;         /* Pre-calculated length for speed */
    void (*parse_params)(const char *pkt, void *params); /* Optional parameter parser */
    gdb_packet_handler_t handler;  /* Handler function */
} gdb_packet_dispatch_t;

/* Parse qXfer-style commands with :: separator */
void gdb_parse_qxfer_params(const char *pkt, void *params);

/* Find and dispatch packet to appropriate handler */
int gdb_dispatch_packet(int fd, const char *pkt, int len,
                        const gdb_packet_dispatch_t *table, size_t table_size);

#endif