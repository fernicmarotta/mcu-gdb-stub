#include "gdb_tdesc_cortexm.h"
#include <gdb_utils.h>
#include <gdb_stub_config.h>
#include <string.h>

/**
 * Target description XML for ARM Cortex-M profile
 *
 * Core registers (17):
 * - r0-r12: General purpose registers
 * - sp (r13): Stack pointer
 * - lr (r14): Link register
 * - pc (r15): Program counter
 * - xpsr: Combined program status register
 *
 * FPU registers (if GDB_ENABLE_FPU):
 * - d0-d15: Double-precision (64-bit) - maps to s0-s31
 * - fpscr: FPU status/control register
 */

#if GDB_ENABLE_FPU
static const char tdesc_cortexm_xml[] =
    "<?xml version=\"1.0\"?>"
    "<!DOCTYPE target SYSTEM \"gdb-target.dtd\">"
    "<target version=\"1.0\">"
    "<architecture>arm</architecture>"
    "<feature name=\"org.gnu.gdb.arm.m-profile\">"
    "<reg name=\"r0\" bitsize=\"32\" regnum=\"0\"/>"
    "<reg name=\"r1\" bitsize=\"32\"/>"
    "<reg name=\"r2\" bitsize=\"32\"/>"
    "<reg name=\"r3\" bitsize=\"32\"/>"
    "<reg name=\"r4\" bitsize=\"32\"/>"
    "<reg name=\"r5\" bitsize=\"32\"/>"
    "<reg name=\"r6\" bitsize=\"32\"/>"
    "<reg name=\"r7\" bitsize=\"32\"/>"
    "<reg name=\"r8\" bitsize=\"32\"/>"
    "<reg name=\"r9\" bitsize=\"32\"/>"
    "<reg name=\"r10\" bitsize=\"32\"/>"
    "<reg name=\"r11\" bitsize=\"32\"/>"
    "<reg name=\"r12\" bitsize=\"32\"/>"
    "<reg name=\"sp\" bitsize=\"32\" type=\"data_ptr\"/>"
    "<reg name=\"lr\" bitsize=\"32\"/>"
    "<reg name=\"pc\" bitsize=\"32\" type=\"code_ptr\"/>"
    "<reg name=\"xpsr\" bitsize=\"32\"/>"
    "</feature>"
    "<feature name=\"org.gnu.gdb.arm.vfp\">"
    "<reg name=\"d0\" bitsize=\"64\" type=\"ieee_double\" regnum=\"17\"/>"
    "<reg name=\"d1\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d2\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d3\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d4\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d5\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d6\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d7\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d8\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d9\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d10\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d11\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d12\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d13\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d14\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"d15\" bitsize=\"64\" type=\"ieee_double\"/>"
    "<reg name=\"fpscr\" bitsize=\"32\"/>"
    "</feature>"
    "</target>";
#else
static const char tdesc_cortexm_xml[] =
    "<?xml version=\"1.0\"?>"
    "<!DOCTYPE target SYSTEM \"gdb-target.dtd\">"
    "<target version=\"1.0\">"
    "<architecture>arm</architecture>"
    "<feature name=\"org.gnu.gdb.arm.m-profile\">"
    "<reg name=\"r0\" bitsize=\"32\" regnum=\"0\"/>"
    "<reg name=\"r1\" bitsize=\"32\"/>"
    "<reg name=\"r2\" bitsize=\"32\"/>"
    "<reg name=\"r3\" bitsize=\"32\"/>"
    "<reg name=\"r4\" bitsize=\"32\"/>"
    "<reg name=\"r5\" bitsize=\"32\"/>"
    "<reg name=\"r6\" bitsize=\"32\"/>"
    "<reg name=\"r7\" bitsize=\"32\"/>"
    "<reg name=\"r8\" bitsize=\"32\"/>"
    "<reg name=\"r9\" bitsize=\"32\"/>"
    "<reg name=\"r10\" bitsize=\"32\"/>"
    "<reg name=\"r11\" bitsize=\"32\"/>"
    "<reg name=\"r12\" bitsize=\"32\"/>"
    "<reg name=\"sp\" bitsize=\"32\" type=\"data_ptr\"/>"
    "<reg name=\"lr\" bitsize=\"32\"/>"
    "<reg name=\"pc\" bitsize=\"32\" type=\"code_ptr\"/>"
    "<reg name=\"xpsr\" bitsize=\"32\"/>"
    "</feature>"
    "</target>";
#endif

const char *gdb_tdesc_cortexm_get_xml(void)
{
    return tdesc_cortexm_xml;
}

size_t gdb_tdesc_cortexm_get_xml_len(void)
{
    return sizeof(tdesc_cortexm_xml) - 1U;
}

int gdb_tdesc_cortexm_send_chunk(int fd, size_t off, size_t len)
{
    const char *xml = tdesc_cortexm_xml;
    size_t total = sizeof(tdesc_cortexm_xml) - 1U;

    if (off >= total) {
        return gdb_send_rsp(fd, "l", 1);
    }

    size_t remaining = total - off;
    size_t chunk = (len > 0 && len < remaining) ? len : remaining;

    /* Limit to TX buffer size minus framing overhead */
    size_t max_chunk = (GDB_TXBUF_SZ > 5U) ? (GDB_TXBUF_SZ - 5U) : 0U;
    if (chunk > max_chunk) {
        chunk = max_chunk;
    }

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();

    /* 'l' = last chunk, 'm' = more data follows */
    (*tx)[0] = ((off + chunk) >= total) ? 'l' : 'm';
    memcpy(&(*tx)[1], xml + off, chunk);

    return gdb_build_send_rsp(fd, tx, 1 + (int)chunk);
}
