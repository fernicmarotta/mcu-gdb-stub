#include <gdb_packet_size.h>

unsigned gdb_packet_size_get_effective(void)
{
    return (GDB_TXBUF_SZ > 8U) ? (GDB_TXBUF_SZ - 8U) : GDB_TXBUF_SZ;
}

size_t gdb_packet_size_limit_qxfer_chunk(size_t requested)
{
    size_t max_payload = (GDB_TXBUF_SZ > 5U) ? (GDB_TXBUF_SZ - 5U) : 0U;
    if (requested == 0U || requested > max_payload) {
        requested = max_payload;
    }
    return requested;
}
