#include <gdb_features.h>
#include <gdb_stub_config.h>
#include <gdb_threads.h>
#include <gdb_packet_size.h>
#include <stdio.h>

int gdb_build_qsupported_caps(char *out, size_t out_sz)
{
    unsigned pkt_sz = gdb_packet_size_get_effective();
    int n = snprintf(out, out_sz, "PacketSize=%x;qXfer:memory-map:read+;qXfer:features:read+", pkt_sz);
    if ((size_t)n < out_sz) n += gdb_threads_add_features(out, out_sz, n);
#if GDB_ENABLE_BREAKPOINTS
    if ((size_t)n < out_sz) n += snprintf(out + n, out_sz - (size_t)n, ";swbreak+;hwbreak+");
#endif
#if GDB_ENABLE_SINGLE_STEP
    if ((size_t)n < out_sz) n += snprintf(out + n, out_sz - (size_t)n, ";vContSupported+");
#endif
#if GDB_ENABLE_DEBUG_MONITOR
    if ((size_t)n < out_sz) n += snprintf(out + n, out_sz - (size_t)n, ";QNonStop+");
#endif
    return n;
}
