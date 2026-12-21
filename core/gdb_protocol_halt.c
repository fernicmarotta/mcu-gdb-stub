#include <gdb_protocol_halt.h>
#include <gdb_features.h>
#include <gdb_stub_config.h>
#include <gdb_memory_map.h>
#include <gdb_utils.h>
#include <gdb_packet_parser.h>
#include <gdb_debug.h>
#include <gdb_core.h>
#include <gdb_threads.h>
#include <gdb_arch.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#if GDB_ENABLE_DEBUG_MONITOR
#include <gdb_debugmon.h>
#endif
#if GDB_ENABLE_BREAKPOINTS || GDB_ENABLE_WATCHPOINTS
#include <gdb_fpb_dwt.h>
#endif

static int handle_qsupported(int fd, const char *pkt, int len);
static int handle_memory_map(int fd, const char *pkt, int len);
static int handle_target_features(int fd, const char *pkt, int len);
static int handle_noack_mode(int fd, const char *pkt, int len);
static int handle_qrcmd(int fd, const char *pkt, int len);
static int handle_empty_response(int fd, const char *pkt, int len);
#if GDB_ENABLE_DEBUG_MONITOR
static int handle_continue(int fd, const char *pkt, int len);
static int handle_step_cmd(int fd, const char *pkt, int len);
static int handle_vcont(int fd, const char *pkt, int len);
static int handle_detach_halt(int fd, const char *pkt, int len);
static int handle_kill(int fd, const char *pkt, int len);
static int handle_non_stop(int fd, const char *pkt, int len);
static int handle_vstopped(int fd, const char *pkt, int len);
static int handle_ctrl_c(int fd, const char *pkt, int len);
static int handle_vattach(int fd, const char *pkt, int len);
#endif

static int noack_mode = 0;
void gdb_set_noack_mode(int enable) { noack_mode = enable; }
int gdb_get_noack_mode(void) { return noack_mode; }

/* Dispatch table for halt-safe commands */
static const gdb_packet_dispatch_t halt_dispatch_table[] = {
    /* Query commands */
    { "qSupported",           10, NULL, handle_qsupported },
    { "qXfer:memory-map:read::", 23, NULL, handle_memory_map },
    { "qXfer:features:read:target.xml:", 31, NULL, handle_target_features },
    { "qRcmd,",               6,  NULL, handle_qrcmd },

    /* Set commands */
    { "QStartNoAckMode",      15, NULL, handle_noack_mode },

#if GDB_ENABLE_DEBUG_MONITOR
    /* DebugMonitor: real halt/continue/step support */
    { "QNonStop:",            9,  NULL, handle_non_stop },
    { "vStopped",             8,  NULL, handle_vstopped },
    { "vCtrlC",               6,  NULL, handle_ctrl_c },
    { "vAttach;",             8,  NULL, handle_vattach },
    { "D",                    1,  NULL, handle_detach_halt },
    { "k",                    1,  NULL, handle_kill },
    { "c",                    1,  NULL, handle_continue },
    { "C",                    1,  NULL, handle_continue },
    { "s",                    1,  NULL, handle_step_cmd },
    { "S",                    1,  NULL, handle_step_cmd },
    { "vCont",                5,  NULL, handle_vcont },
#elif !GDB_ENABLE_SINGLE_STEP
    /* Single step not supported */
    { "s",                    1,  NULL, handle_empty_response },
    { "S",                    1,  NULL, handle_empty_response },
    { "vCont",                5,  NULL, handle_empty_response },
    { "vCtrlC",               6,  NULL, handle_empty_response },
#endif
};

/**
 * Parse Z/z packet: $Zt,addr,kind#xx
 * Returns 0 on success, -1 on parse error.
 */
static int parse_z_packet(const char *pkt, int len,
                          char *type, uint32_t *addr, uint32_t *kind)
{
    if (len < 6) return -1;  /* Minimum: $Zt,a,k#xx */

    *type = pkt[2];

    /* Parse hex address after comma */
    const char *p = &pkt[4]; /* skip "$Zt," */
    uint32_t a = 0;
    while (*p && *p != ',' && *p != '#') {
        int d = gdb_hex_digit(*p);
        if (d < 0) return -1;
        a = (a << 4) | (uint32_t)d;
        p++;
    }
    *addr = a;

    /* Parse kind after second comma */
    uint32_t k = 0;
    if (*p == ',') {
        p++;
        while (*p && *p != '#') {
            int d = gdb_hex_digit(*p);
            if (d < 0) return -1;
            k = (k << 4) | (uint32_t)d;
            p++;
        }
    }
    *kind = k;
    return 0;
}

#if GDB_ENABLE_BREAKPOINTS
static int handle_breakpoint(int fd, const char *pkt, int len, int is_insert)
{
    char type;
    uint32_t addr, kind;
    if (parse_z_packet(pkt, len, &type, &addr, &kind) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    if (is_insert) {
        int r = gdb_fpb_set(addr);
        if (r < 0) {
            return gdb_send_error_rsp(fd, GDB_ERROR_E01);
        }
    } else {
        gdb_fpb_clear(addr);
    }
    return gdb_send_rsp(fd, "OK", 2);
}
#endif

#if GDB_ENABLE_WATCHPOINTS
static int handle_watchpoint(int fd, const char *pkt, int len, int is_insert,
                             char wp_type)
{
    char type;
    uint32_t addr, kind;
    if (parse_z_packet(pkt, len, &type, &addr, &kind) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    if (is_insert) {
        gdb_dwt_watch_type_t dwt_type;
        switch (wp_type) {
        case '2': dwt_type = GDB_DWT_WATCH_WRITE;  break;
        case '3': dwt_type = GDB_DWT_WATCH_READ;   break;
        case '4': dwt_type = GDB_DWT_WATCH_ACCESS;  break;
        default:  return gdb_send_error_rsp(fd, GDB_ERROR_E01);
        }
        int r = gdb_dwt_set(addr, kind, dwt_type);
        if (r < 0) {
            return gdb_send_error_rsp(fd, GDB_ERROR_E01);
        }
    } else {
        gdb_dwt_clear(addr);
    }
    return gdb_send_rsp(fd, "OK", 2);
}
#endif

int gdb_handle_packet_halt(int fd, const char *pkt, int len)
{
    if (len < 2) return -1;

    char cmd = pkt[1];

    /* Z/z commands: breakpoints and watchpoints */
    if (cmd == 'Z' || cmd == 'z') {
#if !GDB_ENABLE_BREAKPOINTS
        return handle_empty_response(fd, pkt, len);
#else
        if (len < 3) return handle_empty_response(fd, pkt, len);
        char type = pkt[2];
        int is_insert = (cmd == 'Z');

        /* Z0/z0: software breakpoint, Z1/z1: hardware breakpoint */
        if (type == '0' || type == '1') {
            return handle_breakpoint(fd, pkt, len, is_insert);
        }

        /* Z2-Z4/z2-z4: watchpoints */
        if (type == '2' || type == '3' || type == '4') {
#if GDB_ENABLE_WATCHPOINTS
            return handle_watchpoint(fd, pkt, len, is_insert, type);
#else
            return handle_empty_response(fd, pkt, len);
#endif
        }

        return handle_empty_response(fd, pkt, len);
#endif /* GDB_ENABLE_BREAKPOINTS */
    }

    /* Try dispatch table */
    return gdb_dispatch_packet(fd, pkt, len, halt_dispatch_table,
                               sizeof(halt_dispatch_table) / sizeof(halt_dispatch_table[0]));
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

static int handle_qsupported(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    /* Build caps directly in the static TX buffer to avoid allocating
     * 256 bytes on the stack — critical in ISR context where MSP stack
     * is limited (~1-2KB on Cortex-M). */
    char (*buf)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    int n = gdb_build_qsupported_caps(*buf, GDB_TXBUF_SZ - 4);
    return gdb_build_send_rsp(fd, buf, n > 0 ? n : 0);
}

static int handle_memory_map(int fd, const char *pkt, int len)
{
    (void)len;
    size_t off = 0, req = 0;
    gdb_parse_qxfer_off_len(pkt, &off, &req);
    return gdb_target_send_memory_map(fd, off, req);
}

static int handle_noack_mode(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    gdb_set_noack_mode(1);
    return gdb_send_rsp(fd, "OK", 2);
}

static int handle_qrcmd(int fd, const char *pkt, int len)
{
    const char *hex = pkt + 7;  /* Skip "$qRcmd," */
    int hexlen = len - 7 - 3;   /* minus "#cc" */
    char cmd[64];
    int n = hexlen / 2;
    if (n > (int)sizeof(cmd) - 1) n = (int)sizeof(cmd) - 1;

    /* Decode hex to ASCII */
    for (int i = 0; i < n; i++) {
        int a = hex[i*2], b = hex[i*2+1];
        a = (a <= '9') ? a - '0' : ((a | 32) - 'a' + 10);
        b = (b <= '9') ? b - '0' : ((b | 32) - 'a' + 10);
        cmd[i] = (char)((a << 4) | b);
    }
    cmd[n] = 0;

    if (strcmp(cmd, "stats") == 0) {
        char line[96];
        snprintf(line, sizeof(line), "uptime_ms=%lu threads=%d\n",
                 (unsigned long)gdb_core_now_ms(), gdb_threads_count());

        /* Convert to hex */
        char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
        int L = (int)strlen(line);
        for (int i = 0, j = 0; i < L; i++) {
            unsigned c = (unsigned char)line[i];
            (*tx)[j++] = "0123456789abcdef"[c >> 4];
            (*tx)[j++] = "0123456789abcdef"[c & 15];
        }
        return gdb_build_send_rsp(fd, tx, L * 2);  /* Each byte becomes 2 hex chars */
    }
    if (strcmp(cmd, "reset") == 0) {
        GDB_INFO("HALT", "monitor reset");
        int rc = gdb_send_rsp(fd, "OK", 2);
        gdb_core_flush();
        gdb_arch_system_reset();
        return rc;
    }
    return gdb_send_rsp(fd, "", 0);
}

static int handle_target_features(int fd, const char *pkt, int len)
{
    (void)len;
    size_t off = 0, req = 0;
    gdb_parse_qxfer_off_len(pkt, &off, &req);
    return gdb_arch_send_target_xml(fd, off, req);
}

static int handle_empty_response(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    return gdb_send_rsp(fd, "", 0);
}

#if GDB_ENABLE_DEBUG_MONITOR

/* Non-stop: resume commands are acknowledged at once, stops come as %Stop */
static int resumed_reply(int fd)
{
    if (gdb_core_non_stop()) {
        return gdb_send_rsp(fd, "OK", 2);
    }
    return 0;
}

static int handle_non_stop(int fd, const char *pkt, int len)
{
    (void)len;
    gdb_core_set_non_stop(pkt[10] == '1');   /* "$QNonStop:1" */
    return gdb_send_rsp(fd, "OK", 2);
}

/* Only one stop event is ever pending: the core halts as a whole */
static int handle_vstopped(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    return gdb_send_rsp(fd, "OK", 2);
}

static int handle_ctrl_c(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    if (!gdb_app_halted) {
        gdb_core_request_halt(false);
    }
    return gdb_send_rsp(fd, "OK", 2);
}

/* extended-remote attach: halts in all-stop, keeps running in non-stop */
static int handle_vattach(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    if (gdb_app_halted) {
        return gdb_core_send_stop_reply(fd);
    }
    if (gdb_core_non_stop()) {
        return gdb_send_rsp(fd, "OK", 2);
    }
    gdb_core_request_halt(true);
    return 0;
}

/* GDB quitting: never leave the target halted with nobody to resume it */
static int handle_kill(int fd, const char *pkt, int len)
{
    (void)fd; (void)pkt; (void)len;
    GDB_INFO("HALT", "Kill — resuming app");
    if (gdb_app_halted) {
        gdb_debugmon_resume();
    }
    return 0;
}

static int handle_detach_halt(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    GDB_INFO("HALT", "Detach — resuming app");
    int rc = gdb_send_rsp(fd, "OK", 2);
    gdb_debugmon_resume();
    return rc;
}

static int handle_continue(int fd, const char *pkt, int len)
{
    (void)fd; (void)pkt; (void)len;
    GDB_INFO("HALT", "Continue");
#if GDB_ENABLE_BREAKPOINTS
    /* If PC is at a breakpoint, we must step past it first.
     * FPB fires BEFORE the instruction executes, so resuming directly
     * would re-trigger DebugMon immediately (infinite loop).
     * Fix: disable FPB for this address, single-step one instruction,
     * then DebugMon re-arms the FPB and auto-continues. */
    if (gdb_app_halted && gdb_fpb_is_set(gdb_app_context.pc)) {
        gdb_fpb_clear(gdb_app_context.pc);
        gdb_bp_step_addr = gdb_app_context.pc;
        gdb_bp_step_resume = 1;  /* auto-continue after step */
        gdb_debugmon_step();
        return resumed_reply(fd);
    }
#endif
    gdb_debugmon_resume();
    /* All-stop: no response now, the stop reply comes with the next halt */
    return resumed_reply(fd);
}

static int handle_step_cmd(int fd, const char *pkt, int len)
{
    (void)fd; (void)pkt; (void)len;
    GDB_INFO("HALT", "Single step");
#if GDB_ENABLE_BREAKPOINTS
    /* If PC is at a breakpoint, disable FPB temporarily so the step
     * executes the actual instruction instead of re-triggering FPB. */
    if (gdb_app_halted && gdb_fpb_is_set(gdb_app_context.pc)) {
        gdb_fpb_clear(gdb_app_context.pc);
        gdb_bp_step_addr = gdb_app_context.pc;
        gdb_bp_step_resume = 0;  /* halt after step (user requested) */
        gdb_debugmon_step();
        return resumed_reply(fd);
    }
#endif
    gdb_debugmon_step();
    /* All-stop: no response now, the stop reply comes when the step completes */
    return resumed_reply(fd);
}

static int handle_vcont(int fd, const char *pkt, int len)
{
    (void)len;
    /* vCont? query: report supported actions.
     * pkt = "$vCont?#xx" — character after "vCont" is at pkt[6]. */
    if (pkt[6] == '?') {
        return gdb_send_rsp(fd, "vCont;c;s;t;C;S", 15);
    }

    /* vCont;action[:thread]
     * Parse the first action character after the semicolon */
    const char *p = &pkt[6]; /* points to ';' */
    if (*p != ';') {
        return gdb_send_rsp(fd, "", 0);
    }
    p++;

    switch (*p) {
    case 'c':
    case 'C':
        return handle_continue(fd, pkt, len);
    case 's':
    case 'S':
        return handle_step_cmd(fd, pkt, len);
    case 't':
        return handle_ctrl_c(fd, pkt, len);
    default:
        GDB_WARN("HALT", "Unknown vCont action: %c", *p);
        return gdb_send_rsp(fd, "", 0);
    }
}

#endif /* GDB_ENABLE_DEBUG_MONITOR */
