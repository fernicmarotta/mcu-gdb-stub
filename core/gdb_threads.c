#include <gdb_threads.h>
#include <gdb_core.h>
#include <gdb_kernel.h>
#include <gdb_stub_config.h>
#include <gdb_utils.h>
#include <gdb_debug.h>
#include <stdio.h>
#include <string.h>

#define THREAD_ID_ANY        0U
#define THREAD_ID_ALL        0xFFFFFFFFU
#define EXTRA_INFO_MAX_LEN   96

static int handle_thread_info_first(int fd);
static int handle_thread_info_next(int fd);
static int handle_current_thread(int fd);
static int handle_thread_alive(int fd, const char *pkt);
static int handle_extra_info(int fd, const char *pkt);
static int handle_threads_xml(int fd, const char *pkt);
static int enumerate(uint32_t *ids, int max);
static uint32_t parse_thread_id(const char *s);
static const char *state_name(gdb_thread_state_t state);
static size_t append_xml_escaped(char *dst, size_t cap, size_t pos, const char *src);

static uint32_t g_general_thread;

int gdb_threads_handle_packet(int fd, const char *pkt, int len)
{
    const char *cmd = pkt + 1;

    if (strncmp(cmd, "qfThreadInfo", 12) == 0) {
        return handle_thread_info_first(fd);
    }
    if (strncmp(cmd, "qsThreadInfo", 12) == 0) {
        return handle_thread_info_next(fd);
    }
    if (strncmp(cmd, "qC", 2) == 0 && (len == 4 || pkt[3] == '#')) {
        return handle_current_thread(fd);
    }
    if (strncmp(cmd, "qThreadExtraInfo,", 17) == 0) {
        return handle_extra_info(fd, cmd + 17);
    }
    if (strncmp(cmd, "qXfer:threads:read::", 20) == 0) {
        return handle_threads_xml(fd, pkt);
    }
    if (cmd[0] == 'T') {
        return handle_thread_alive(fd, cmd + 1);
    }
    return -1;
}

int gdb_threads_add_features(char *out, size_t out_sz, int offset)
{
    if (!gdb_core_kernel()) {
        return 0;
    }
    return snprintf(out + offset, out_sz - (size_t)offset, ";qXfer:threads:read+");
}

uint32_t gdb_threads_current(void)
{
    const gdb_kernel_ops_t *k = gdb_core_kernel();
    if (!k || !k->current) {
        return GDB_THREAD_ID_SINGLE;
    }
    uint32_t id = k->current();
    return id ? id : GDB_THREAD_ID_SINGLE;
}

void gdb_threads_set_general_thread(uint32_t id)
{
    g_general_thread = id;
}

uint32_t gdb_threads_get_general_thread(void)
{
    if (g_general_thread == THREAD_ID_ANY || g_general_thread == THREAD_ID_ALL) {
        return gdb_threads_current();
    }
    return g_general_thread;
}

int gdb_threads_count(void)
{
    uint32_t ids[GDB_MAX_THREADS];
    return enumerate(ids, GDB_MAX_THREADS);
}

/* -------------------------------------------------------------------------- */
/* Static helpers                                                             */
/* -------------------------------------------------------------------------- */

static int enumerate(uint32_t *ids, int max)
{
    const gdb_kernel_ops_t *k = gdb_core_kernel();
    if (!k || !k->enumerate) {
        ids[0] = GDB_THREAD_ID_SINGLE;
        return 1;
    }
    int n = k->enumerate(ids, max);
    return (n < 0) ? 0 : n;
}

static int handle_thread_info_first(int fd)
{
    uint32_t ids[GDB_MAX_THREADS];
    int count = enumerate(ids, GDB_MAX_THREADS);
    if (count == 0) {
        return gdb_send_rsp(fd, "l", 1);
    }

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    int n = 0;
    (*tx)[n++] = 'm';
    for (int i = 0; i < count; i++) {
        int w = snprintf(&(*tx)[n], (size_t)(GDB_TXBUF_SZ - 4 - n), "%s%lx",
                         (i > 0) ? "," : "", (unsigned long)ids[i]);
        if (w <= 0 || n + w >= GDB_TXBUF_SZ - 4) {
            break;
        }
        n += w;
    }
    return gdb_build_send_rsp(fd, tx, n);
}

static int handle_thread_info_next(int fd)
{
    return gdb_send_rsp(fd, "l", 1);
}

static int handle_current_thread(int fd)
{
    char reply[16];
    int n = snprintf(reply, sizeof(reply), "QC%lx", (unsigned long)gdb_threads_current());
    return gdb_send_rsp(fd, reply, n);
}

static int handle_thread_alive(int fd, const char *id_str)
{
    uint32_t id = parse_thread_id(id_str);
    uint32_t ids[GDB_MAX_THREADS];
    int count = enumerate(ids, GDB_MAX_THREADS);
    for (int i = 0; i < count; i++) {
        if (ids[i] == id) {
            return gdb_send_rsp(fd, "OK", 2);
        }
    }
    return gdb_send_error_rsp(fd, GDB_ERROR_E01);
}

static int handle_extra_info(int fd, const char *id_str)
{
    const gdb_kernel_ops_t *k = gdb_core_kernel();
    gdb_thread_info_t info = { 0 };
    if (!k || !k->info || k->info(parse_thread_id(id_str), &info) != 0) {
        return gdb_send_rsp(fd, "", 0);
    }

    char text[EXTRA_INFO_MAX_LEN];
    int n = snprintf(text, sizeof(text), "%s prio=%d",
                     state_name(info.state), info.priority);
    if (n <= 0) {
        return gdb_send_rsp(fd, "", 0);
    }
    if (n >= (int)sizeof(text)) {
        n = (int)sizeof(text) - 1;
    }

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    gdb_hex_to_ascii((const uint8_t *)text, (size_t)n, *tx);
    return gdb_build_send_rsp(fd, tx, n * 2);
}

static int handle_threads_xml(int fd, const char *pkt)
{
    static char xml[GDB_THREADS_XML_SZ];
    static size_t xml_len;

    size_t off = 0, req = 0;
    gdb_parse_qxfer_off_len(pkt, &off, &req);

    /* Rebuild only on the first chunk so the document stays stable across reads */
    if (off == 0U) {
        const gdb_kernel_ops_t *k = gdb_core_kernel();
        uint32_t ids[GDB_MAX_THREADS];
        int count = enumerate(ids, GDB_MAX_THREADS);
        size_t pos = (size_t)snprintf(xml, sizeof(xml), "<threads>");

        for (int i = 0; i < count && pos < sizeof(xml); i++) {
            gdb_thread_info_t info = { 0 };
            if (k && k->info) {
                (void)k->info(ids[i], &info);
            }
            int w = snprintf(xml + pos, sizeof(xml) - pos,
                             "<thread id=\"%lx\" core=\"0\"", (unsigned long)ids[i]);
            pos = (w > 0) ? pos + (size_t)w : sizeof(xml);
            if (info.name && pos < sizeof(xml)) {
                w = snprintf(xml + pos, sizeof(xml) - pos, " name=\"");
                pos = (w > 0) ? pos + (size_t)w : sizeof(xml);
                pos = append_xml_escaped(xml, sizeof(xml), pos, info.name);
                if (pos < sizeof(xml)) {
                    xml[pos++] = '"';
                }
            }
            if (pos < sizeof(xml)) {
                w = snprintf(xml + pos, sizeof(xml) - pos, ">%s prio=%d</thread>",
                             state_name(info.state), info.priority);
                pos = (w > 0) ? pos + (size_t)w : sizeof(xml);
            }
        }

        static const char footer[] = "</threads>";
        if (pos + sizeof(footer) > sizeof(xml)) {
            GDB_WARN("THREADS", "Thread list truncated");
            pos = sizeof(xml) - sizeof(footer);
        }
        memcpy(xml + pos, footer, sizeof(footer));
        xml_len = pos + sizeof(footer) - 1U;
    }

    return gdb_send_qxfer_response(fd, xml, xml_len, off, req);
}

static uint32_t parse_thread_id(const char *s)
{
    if (s[0] == '-' && s[1] == '1') {
        return THREAD_ID_ALL;
    }
    uint32_t id = 0;
    for (; *s && *s != '#' && *s != ','; s++) {
        int d = gdb_hex_digit(*s);
        if (d < 0) {
            break;
        }
        id = (id << 4) | (uint32_t)d;
    }
    return id;
}

static const char *state_name(gdb_thread_state_t state)
{
    switch (state) {
    case GDB_THREAD_STATE_RUNNING:    return "running";
    case GDB_THREAD_STATE_READY:      return "ready";
    case GDB_THREAD_STATE_BLOCKED:    return "blocked";
    case GDB_THREAD_STATE_SUSPENDED:  return "suspended";
    case GDB_THREAD_STATE_TERMINATED: return "terminated";
    default:                          return "unknown";
    }
}

/* Appends src with XML attribute escaping. Returns the new position. */
static size_t append_xml_escaped(char *dst, size_t cap, size_t pos, const char *src)
{
    for (; *src && pos < cap; src++) {
        const char *rep = NULL;
        switch (*src) {
        case '<': rep = "&lt;";   break;
        case '>': rep = "&gt;";   break;
        case '&': rep = "&amp;";  break;
        case '"': rep = "&quot;"; break;
        default:                  break;
        }
        if (rep) {
            size_t rl = strlen(rep);
            if (pos + rl >= cap) {
                return cap;
            }
            memcpy(dst + pos, rep, rl);
            pos += rl;
        } else {
            dst[pos++] = *src;
        }
    }
    return pos;
}
