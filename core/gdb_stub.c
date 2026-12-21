#include <gdb_stub.h>
#include <gdb_core.h>
#include <gdb_stub_config.h>
#include <gdb_arch.h>
#include <gdb_protocol_halt.h>
#include <gdb_threads.h>
#include <gdb_utils.h>
#include <gdb_memory_policy.h>
#include <gdb_debug.h>
#include <gdb_packet_parser.h>
#if GDB_ENABLE_DEBUG_MONITOR
#include <gdb_debugmon.h>
#endif
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#define REG_HEX_CHARS        (sizeof(uint32_t) * 2U)
#define REG_MAX_BYTES        8U   /* d registers */
#define RSP_TRAILER_LEN      3   /* '#' + 2 checksum digits */
#define STOP_REPLY_MAX_LEN   32

static int parse_hex_field(const char **cursor, char terminator, unsigned long *value);
static int handle_read_mem_pkt(int fd, const char *pkt);
static int handle_write_mem_pkt(int fd, const char *pkt);
static int handle_detach(int fd, const char *pkt, int len);
static int handle_halt_reason(int fd, const char *pkt, int len);
static int handle_set_thread(int fd, const char *pkt, int len);
static int handle_read_registers(int fd, const char *pkt, int len);
static int handle_write_register(int fd, const char *pkt, int len);
static int handle_write_registers(int fd, const char *pkt, int len);
static int handle_qattached(int fd, const char *pkt, int len);
static int handle_mem_read(int fd, const char *pkt, int len);
static int handle_mem_write(int fd, const char *pkt, int len);
static int handle_trace_status(int fd, const char *pkt, int len);
static int dispatch_packet(int fd, const char *pkt, int len);
static void report_stop(void);
static int build_stop_payload(char *out, size_t out_sz);
static int process_rx(char *rx, int count);

static struct {
    const gdb_platform_ops_t *platform;
    const gdb_link_ops_t     *link;
    const gdb_kernel_ops_t   *kernel;
    const gdb_target_config_t *target;
    int                       rx_len;
    bool                      non_stop;
    volatile bool             halt_requested;
    bool                      reply_owed;   /* '?' or vAttach waits for the stop reply */
} g_stub;

/* Main dispatch table */
static const gdb_packet_dispatch_t main_dispatch_table[] = {
    /* Single char commands */
    { "?", 1, NULL, handle_halt_reason },
    { "D", 1, NULL, handle_detach },
    { "g", 1, NULL, handle_read_registers },
    { "G", 1, NULL, handle_write_registers },
    { "P", 1, NULL, handle_write_register },
    { "H", 1, NULL, handle_set_thread },
    { "m", 1, NULL, handle_mem_read },
    { "M", 1, NULL, handle_mem_write },

    /* Query commands */
    { "qAttached", 9, NULL, handle_qattached },
    { "qTStatus", 8, NULL, handle_trace_status },
};

int gdb_stub_init(const gdb_stub_cfg_t *cfg)
{
    if (!cfg || !cfg->link || !cfg->link->poll_rx || !cfg->link->tx || !cfg->target) {
        return -1;
    }

    g_stub.platform = cfg->platform;
    g_stub.link = cfg->link;
    g_stub.kernel = cfg->kernel;
    g_stub.target = cfg->target;
    g_stub.rx_len = 0;
    g_stub.non_stop = false;
    g_stub.halt_requested = false;
    g_stub.reply_owed = false;

#if GDB_ENABLE_DEBUG_MONITOR
    gdb_debugmon_enable(GDB_DEBUGMON_PRIORITY);
#endif
    GDB_INFO("GDB", "Initialized");
    return 0;
}

void gdb_stub_poll(void)
{
    /* Callers may preempt each other (service IRQ vs. DebugMonitor halt loop);
     * the preempting call bails out instead of sharing the RX/TX buffers. */
    static volatile int in_poll;
    if (!g_stub.link || in_poll) {
        return;
    }
    in_poll = 1;

#if GDB_ENABLE_DEBUG_MONITOR
    if (gdb_halt_notify) {
        gdb_halt_notify = 0;
        report_stop();
    }
#endif

    /* Leave RX pending when a full response could not be queued: a truncated
     * RSP packet would be dropped by GDB as a checksum error. */
    bool tx_ok = !g_stub.link->tx_space || g_stub.link->tx_space() >= GDB_TXBUF_SZ;
    if (tx_ok) {
        char *rx = gdb_get_rx_buffer();
        int n = g_stub.link->poll_rx(rx + g_stub.rx_len, (size_t)(GDB_RXBUF_SZ - g_stub.rx_len));
        if (n > 0) {
            g_stub.rx_len = process_rx(rx, g_stub.rx_len + n);
        }
    }

    if (g_stub.link->flush) {
        g_stub.link->flush();
    }
    in_poll = 0;

#if GDB_ENABLE_DEBUG_MONITOR
    if (g_stub.halt_requested) {
        g_stub.halt_requested = false;
        if (gdb_debugmon_halt() != 0 && g_stub.reply_owed) {
            /* Halt refused (probe attached): answer with a plain stop */
            g_stub.reply_owed = false;
            (void)gdb_send_rsp(0, GDB_SIGNAL_TRAP, sizeof(GDB_SIGNAL_TRAP) - 1);
            gdb_core_flush();
        }
    }
#endif
}

/* -------------------------------------------------------------------------- */
/* Core services                                                              */
/* -------------------------------------------------------------------------- */

const gdb_kernel_ops_t *gdb_core_kernel(void)
{
    return g_stub.kernel;
}

const gdb_target_config_t *gdb_core_target(void)
{
    return g_stub.target;
}

int gdb_core_write(const void *buf, size_t len)
{
    if (!g_stub.link) {
        return -1;
    }

    const char *p = (const char *)buf;
    size_t remaining = len;
    while (remaining > 0U) {
        int n = g_stub.link->tx(p, remaining);
        if (n <= 0) {
            return (n < 0) ? n : -1;
        }
        p += n;
        remaining -= (size_t)n;
    }
    return (int)len;
}

uint32_t gdb_core_now_ms(void)
{
    if (g_stub.platform && g_stub.platform->now_ms) {
        return g_stub.platform->now_ms();
    }
    return 0U;
}

void gdb_core_request_halt(bool reply_owed)
{
    if (reply_owed) {
        g_stub.reply_owed = true;
    }
    g_stub.halt_requested = true;
}

bool gdb_core_non_stop(void)
{
    return g_stub.non_stop;
}

void gdb_core_set_non_stop(bool enable)
{
    g_stub.non_stop = enable;
}

int gdb_core_send_stop_reply(int fd)
{
    char reply[STOP_REPLY_MAX_LEN];
    int n = build_stop_payload(reply, sizeof(reply));
    return gdb_send_rsp(fd, reply, n);
}

void gdb_core_flush(void)
{
    if (g_stub.link && g_stub.link->flush) {
        g_stub.link->flush();
    }
}

void gdb_core_halt_idle(void)
{
    if (g_stub.platform && g_stub.platform->watchdog_refresh) {
        g_stub.platform->watchdog_refresh();
    }
    gdb_stub_poll();
}

void gdb_core_on_resume(void)
{
    if (g_stub.link && g_stub.link->on_resume) {
        g_stub.link->on_resume();
    }
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

static int parse_hex_field(const char **cursor, char terminator, unsigned long *value)
{
    const char *p = *cursor;
    if (!p || !value) return -1;

    if (*p == terminator || *p == '\0') {
        return -1;
    }

    unsigned long acc = 0;
    while (*p && *p != terminator) {
        int digit = gdb_hex_digit(*p);
        if (digit < 0) {
            return -1;
        }
        acc = (acc << 4) | (unsigned long)digit;
        p++;
    }

    if (*p != terminator) {
        return -1;
    }

    *value = acc;
    *cursor = p + 1;
    return 0;
}

static int handle_read_mem_pkt(int fd, const char *pkt)
{
    const char *p = &pkt[2]; /* skip leading '$' and command */
    unsigned long addr = 0UL;
    unsigned long length = 0UL;

    if (parse_hex_field(&p, ',', &addr) != 0 || parse_hex_field(&p, '#', &length) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    if (!gdb_mem_allowed((uint32_t)addr, (size_t)length, 0)) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E14);
    }

    const uint8_t *src = (const uint8_t *)(uintptr_t)addr;
    size_t req_len = (size_t)length;

    if (req_len > (size_t)((GDB_TXBUF_SZ - 4) / 2U)) {
        GDB_DEBUG("GDB", "MEM READ (streaming): addr=0x%08lx len=%lu", addr, length);
        return gdb_send_memory_stream(fd, src, req_len);
    }

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();

    gdb_hex_to_ascii(src, req_len, *tx);
    GDB_DEBUG("GDB", "MEM READ: addr=0x%08lx len=%lu", addr, length);

    return gdb_build_send_rsp(fd, tx, (int)(req_len * 2U));
}

static int handle_write_mem_pkt(int fd, const char *pkt)
{
    const char *p = &pkt[2];
    unsigned long addr = 0UL;
    unsigned long length = 0UL;
    if (parse_hex_field(&p, ',', &addr) != 0 || parse_hex_field(&p, ':', &length) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    const char *payload = p;
    const char *hash = strchr(payload, '#');
    if (!hash) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    size_t hex_len = (size_t)(hash - payload);
    if (hex_len != (size_t)length * 2U || (size_t)length > GDB_RXBUF_SZ) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    if (!gdb_mem_allowed((uint32_t)addr, (size_t)length, 1)) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E14);
    }

    static uint8_t bin[GDB_RXBUF_SZ];
    if (gdb_ascii_to_hex_checked(payload, hex_len, bin) != (int)length) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    memcpy((void *)(uintptr_t)addr, bin, length);
    return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
}

static int handle_detach(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    GDB_INFO("GDB", "Detach");
    return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
}

static int handle_halt_reason(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    GDB_INFO("GDB", "Query halt reason");
#if GDB_ENABLE_DEBUG_MONITOR
    /* Like a gdbserver: all-stop attaches by halting, non-stop leaves it running */
    if (!gdb_app_halted) {
        if (g_stub.non_stop) {
            return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
        }
        gdb_core_request_halt(true);
        return 0;
    }
#endif
    return gdb_core_send_stop_reply(fd);
}

static int handle_set_thread(int fd, const char *pkt, int len)
{
    (void)len;
    /* Track the requested thread but we can't actually switch execution */
    char op = pkt[2];  /* H[g|c|m]threadid */
    const char *id = &pkt[3];
    char id_str[48];
    int i = 0;
    while (id[i] && id[i] != '#' && i < (int)sizeof(id_str) - 1) {
        id_str[i] = id[i];
        i++;
    }
    id_str[i] = '\0';

    uint32_t parsed_id = 0;
    if (id_str[0] == '-' && strcmp(id_str, "-1") == 0) {
        parsed_id = (uint32_t)-1;
    } else if (id_str[0] != '\0') {
        const char *s = id_str;
        if (s[0] == 'p') {
            const char *dot = strchr(s, '.');
            if (dot && *(dot + 1) != '\0') {
                s = dot + 1;
            } else {
                s++;
            }
        }
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            s += 2;
        }
        if (*s != '\0') {
            unsigned long long value = strtoull(s, NULL, 16);
            parsed_id = (uint32_t)value;
        }
    }

    if (op == 'g' || op == 'c' || op == 'm') {
        GDB_DEBUG("GDB", "Set thread request op=%c id=%s (acknowledged)", op, id_str[0] ? id_str : "<default>");
        if (op == 'g' || op == 'm') {
            gdb_threads_set_general_thread(parsed_id);
        }
        return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
    }

    /* Unknown H command */
    GDB_WARN("GDB", "Unknown H op=%c id=%s", op, id_str);
    return gdb_send_rsp(fd, "", 0);
}

static int handle_read_registers(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    GDB_INFO("GDB", "Read all registers");
    uint32_t regs[GDB_ARCH_NUM_REGS];
    gdb_arch_read_registers(gdb_threads_get_general_thread(), regs, GDB_ARCH_NUM_REGS);

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    for (size_t i = 0; i < GDB_ARCH_NUM_REPORTED_REGS; i++) {
        gdb_u32_to_hex_le(&(*tx)[i * REG_HEX_CHARS], regs[i]);
    }
    return gdb_build_send_rsp(fd, tx, (int)(GDB_ARCH_NUM_REPORTED_REGS * REG_HEX_CHARS));
}

/* $Pn...=r...#cc : register number in hex, value in target byte order */
static int handle_write_register(int fd, const char *pkt, int len)
{
    (void)len;
    const char *p = &pkt[2];
    unsigned long regnum = 0UL;
    if (parse_hex_field(&p, '=', &regnum) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    uint8_t value[REG_MAX_BYTES];
    const char *hash = strchr(p, '#');
    size_t hex_len = hash ? (size_t)(hash - p) : 0U;
    if (hex_len == 0U || hex_len > 2U * sizeof(value) ||
        gdb_ascii_to_hex_checked(p, hex_len, value) < 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }

    if (gdb_arch_write_register(gdb_threads_get_general_thread(), (int)regnum,
                                value, hex_len / 2U) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }
    return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
}

/* $G<all registers in 'g' layout>#cc */
static int handle_write_registers(int fd, const char *pkt, int len)
{
    (void)len;
    const char *hex = &pkt[2];
    const char *hash = strchr(hex, '#');
    size_t hex_len = hash ? (size_t)(hash - hex) : 0U;
    size_t count = hex_len / REG_HEX_CHARS;
    uint32_t regs[GDB_ARCH_NUM_REGS] = { 0 };

    if (count < GDB_ARCH_NUM_REPORTED_REGS || count > GDB_ARCH_NUM_REGS) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }
    for (size_t i = 0; i < count; i++) {
        uint8_t b[sizeof(uint32_t)];
        if (gdb_ascii_to_hex_checked(hex + i * REG_HEX_CHARS, REG_HEX_CHARS, b) < 0) {
            return gdb_send_error_rsp(fd, GDB_ERROR_E01);
        }
        regs[i] = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    }

    if (gdb_arch_write_registers(gdb_threads_get_general_thread(), regs, count) != 0) {
        return gdb_send_error_rsp(fd, GDB_ERROR_E01);
    }
    return gdb_send_rsp(fd, GDB_RSP_OK, sizeof(GDB_RSP_OK) - 1);
}

static int handle_qattached(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    GDB_INFO("GDB", "Query attached");
    return gdb_send_rsp(fd, GDB_RSP_ATTACHED, sizeof(GDB_RSP_ATTACHED) - 1);
}

static int handle_mem_read(int fd, const char *pkt, int len)
{
    (void)len;
    GDB_INFO("GDB", "Memory read");
    return handle_read_mem_pkt(fd, pkt);
}

static int handle_mem_write(int fd, const char *pkt, int len)
{
    (void)len;
    GDB_INFO("GDB", "Memory write");
    return handle_write_mem_pkt(fd, pkt);
}

static int handle_trace_status(int fd, const char *pkt, int len)
{
    (void)pkt; (void)len;
    /* Tracepoints not supported: advertise as unsupported so GDB moves on. */
    return gdb_send_rsp(fd, "", 0);
}


static int dispatch_packet(int fd, const char *pkt, int len)
{
    GDB_INFO("GDB", "Dispatching packet cmd='%c'", pkt[1]);

    /* Try halt-safe path first */
    int r = gdb_handle_packet_halt(fd, pkt, len);
    if (r >= 0) {
        GDB_INFO("GDB", "Handled by hot path");
        return r;
    }

    /* Try threads module */
    r = gdb_threads_handle_packet(fd, pkt, len);
    if (r >= 0) {
        GDB_INFO("GDB", "Handled by threads module");
        return r;
    }

    /* Try main dispatch table */
    r = gdb_dispatch_packet(fd, pkt, len, main_dispatch_table,
                            sizeof(main_dispatch_table) / sizeof(main_dispatch_table[0]));
    if (r >= 0) return r;

    /* Unknown command */
    GDB_INFO("GDB", "Unknown command, sending empty response");
    return gdb_send_rsp(fd, "", 0);
}

static int build_stop_payload(char *out, size_t out_sz)
{
    if (!g_stub.kernel) {
        return snprintf(out, out_sz, "%s", GDB_SIGNAL_TRAP);
    }
    return snprintf(out, out_sz, "T05thread:%lx;", (unsigned long)gdb_threads_current());
}

/* DebugMonitor entered: stop reply in all-stop, %Stop notification in non-stop */
static void report_stop(void)
{
    g_stub.reply_owed = false;
    if (!g_stub.non_stop) {
        (void)gdb_core_send_stop_reply(0);
        return;
    }

    char note[STOP_REPLY_MAX_LEN + 8] = "Stop:";
    int n = build_stop_payload(note + 5, sizeof(note) - 5);
    (void)gdb_send_notification(note, 5 + n);
}

/* Returns the number of unconsumed bytes, moved to the start of rx. */
static int process_rx(char *rx, int count)
{
    GDB_DEBUG("GDB", "Received %d bytes", count);
    GDB_LOG_HEX("GDB", "RX Data", rx, count);

    int i = 0;
    while (i < count) {
        if (rx[i] != '$') {
            if (rx[i] == '+') {
                GDB_DEBUG("GDB", "Got ACK at pos %d", i);
            } else if (rx[i] == '-') {
                GDB_WARN("GDB", "Got NAK at pos %d", i);
            } else if (rx[i] == 0x03) {
                GDB_INFO("GDB", "Got ^C (break) at pos %d", i);
#if GDB_ENABLE_DEBUG_MONITOR
                if (!gdb_app_halted) {
                    gdb_core_request_halt(false);
                }
#endif
            }
            i++;
            continue;
        }

        int j = i + 1;
        while (j < count && rx[j] != '#') {
            j++;
        }

        if (j + 2 >= count) {
            break;  /* incomplete packet: wait for more bytes */
        }

        int sum = 0;
        for (int k = i + 1; k < j; k++) {
            sum = (sum + (unsigned char)rx[k]) & 0xFF;
        }
        int recv_checksum = (gdb_hex_digit(rx[j + 1]) << 4) | gdb_hex_digit(rx[j + 2]);

        if (sum != recv_checksum) {
            GDB_WARN("GDB", "Checksum error: calculated=%02x received=%02x", sum, recv_checksum);
            if (!gdb_get_noack_mode()) {
                gdb_core_write("-", 1);
            }
            i = j + RSP_TRAILER_LEN;
            continue;
        }

        if (!gdb_get_noack_mode()) {
            gdb_core_write("+", 1);
        }

        int plen = j - i + RSP_TRAILER_LEN;
        char saved = rx[j + RSP_TRAILER_LEN];
        rx[j + RSP_TRAILER_LEN] = 0;
        GDB_DEBUG("GDB", "Got packet: %.*s", plen, &rx[i]);
        dispatch_packet(0, &rx[i], plen);
        rx[j + RSP_TRAILER_LEN] = saved;
        i = j + RSP_TRAILER_LEN;
    }

    int left = count - i;
    if (left >= GDB_RXBUF_SZ) {
        GDB_WARN("GDB", "RX buffer full without a complete packet, dropping");
        return 0;
    }
    if (left > 0 && i > 0) {
        memmove(rx, &rx[i], (size_t)left);
    }
    return left;
}
