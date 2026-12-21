#include <gdb_packet_parser.h>
#include <gdb_utils.h>
#include <string.h>

typedef struct {
    size_t offset;
    size_t length;
} qxfer_params_t;

void gdb_parse_qxfer_params(const char *pkt, void *params)
{
    qxfer_params_t *p = (qxfer_params_t *)params;
    gdb_parse_qxfer_off_len(pkt, &p->offset, &p->length);
}

int gdb_dispatch_packet(int fd, const char *pkt, int len,
                        const gdb_packet_dispatch_t *table, size_t table_size)
{
    /* Skip the leading $ */
    if (len < 2) return -1;

    const char *cmd = pkt + 1;  /* Skip $ */

    /* Try each pattern in the dispatch table */
    for (size_t i = 0; i < table_size; i++) {
        const gdb_packet_dispatch_t *entry = &table[i];

        /* Check if pattern matches */
        if (strncmp(cmd, entry->pattern, entry->pattern_len) == 0) {
            /* Pattern matches, call handler */
            return entry->handler(fd, pkt, len);
        }
    }

    /* No handler found */
    return -1;
}