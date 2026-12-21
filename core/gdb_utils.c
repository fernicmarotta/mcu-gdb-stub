#include <gdb_utils.h>
#include <gdb_stub_config.h>
#include <gdb_core.h>
#include <gdb_debug.h>
#include <gdb_packet_size.h>
#include <string.h>

static char tx_buffer[GDB_TXBUF_SZ];
static char rx_buffer[GDB_RXBUF_SZ + 1];  /* +1: packets are NUL-terminated in place */
static const char hex_table[] = "0123456789abcdef";
static const char *const gdb_error_strings[GDB_ERROR_COUNT] = {
    [GDB_ERROR_E01] = "E01",
    [GDB_ERROR_E14] = "E14",
};

void gdb_parse_off_len(const char *pkt, size_t *off, size_t *len)
{
    const char *p = strchr(pkt, ':');
    if (p) {
        p = strchr(p + 1, ':');
        if (p) {
            p++;
            *off = 0;
            while (*p && *p != ',') {
                int v = (*p <= '9') ? *p - '0' : (((*p) | 32) - 'a' + 10);
                *off = (*off << 4) | v;
                p++;
            }
            if (*p == ',') {
                p++;
                *len = 0;
                while (*p && *p != '#') {
                    int v = (*p <= '9') ? *p - '0' : (((*p) | 32) - 'a' + 10);
                    *len = (*len << 4) | v;
                    p++;
                }
            }
        }
    }
}

void gdb_hex_to_ascii(const uint8_t *in, size_t n, char *out)
{
    static const char tb[] = "0123456789abcdef";
    for (size_t i = 0, j = 0; i < n; i++) {
        unsigned c = (unsigned char)in[i];
        out[j++] = tb[c >> 4];
        out[j++] = tb[c & 0xF];
    }
}

void gdb_ascii_to_hex(const char *in, size_t n, uint8_t *out)
{
    for (size_t i = 0, j = 0; i < n; i += 2, j++) {
        int a = (in[i] <= '9') ? in[i] - '0' : (((in[i]) | 32) - 'a' + 10);
        int b = (in[i+1] <= '9') ? in[i+1] - '0' : (((in[i+1]) | 32) - 'a' + 10);
        out[j] = (uint8_t)((a << 4) | b);
    }
}

int gdb_ascii_to_hex_checked(const char *in, size_t n, uint8_t *out)
{
    if ((n & 1U) != 0U) {
        return -1;
    }

    for (size_t i = 0, j = 0; i < n; i += 2, j++) {
        int a = gdb_hex_digit(in[i]);
        int b = gdb_hex_digit(in[i + 1]);
        if (a < 0 || b < 0) {
            return -1;
        }
        out[j] = (uint8_t)((a << 4) | b);
    }

    return (int)(n / 2U);
}

void gdb_u32_to_hex_le(char *dst, uint32_t val)
{
    static const char tb[] = "0123456789abcdef";
    for (int i = 0; i < 4; i++) {
        uint8_t byte = (uint8_t)(val & 0xFF);
        dst[i*2] = tb[byte >> 4];
        dst[i*2+1] = tb[byte & 0xF];
        val >>= 8;
    }
}

void gdb_u32_to_hex_be(char *dst, uint32_t val)
{
    static const char tb[] = "0123456789abcdef";
    for (int i = 3; i >= 0; i--) {
        uint8_t byte = (uint8_t)((val >> (i * 8)) & 0xFF);
        dst[(3-i)*2] = tb[byte >> 4];
        dst[(3-i)*2+1] = tb[byte & 0xF];
    }
}

int gdb_hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int gdb_hex_decode_inplace(char *s, int n_hex)
{
    int j = 0;
    for (int i = 0; i < n_hex; i += 2, j++) {
        int a = gdb_hex_digit(s[i]);
        int b = gdb_hex_digit(s[i+1]);
        if (a < 0 || b < 0) return -1;
        s[j] = (char)((a << 4) | b);
    }
    return j;
}

/* Frames the payload already in buf[0..payload_len-1] as "<lead>payload#cc" */
static int frame_and_send(char lead, char (*buf)[GDB_TXBUF_SZ], int payload_len)
{
    /* Check bounds - need space for lead, #, checksum (2 chars), and payload */
    if (payload_len + 4 >= GDB_TXBUF_SZ) {
        return -1; /* Payload too large */
    }

    int sum = 0;
    for (int i = 0; i < payload_len; i++) {
        sum = (sum + (unsigned char)(*buf)[i]) & 0xFF;
    }

    /* Build packet in place by shifting payload */
    memmove(&(*buf)[1], &(*buf)[0], payload_len);
    (*buf)[0] = lead;
    (*buf)[1 + payload_len] = '#';

    (*buf)[2 + payload_len] = hex_table[(sum >> 4) & 0xF];
    (*buf)[3 + payload_len] = hex_table[sum & 0xF];
    (*buf)[4 + payload_len] = 0;

    GDB_DEBUG("GDB", "TX >> %.*s", 4 + payload_len, *buf);
    return gdb_core_write(*buf, (size_t)(4 + payload_len));
}

int gdb_build_send_rsp(int fd, char (*buf)[GDB_TXBUF_SZ], int payload_len)
{
    (void)fd;
    return frame_and_send('$', buf, payload_len);
}

/* Asynchronous notification (non-stop): "%payload#cc", never acknowledged */
int gdb_send_notification(const char *str, int len)
{
    char (*buf)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    if (len >= GDB_TXBUF_SZ - 4) return -1;

    memcpy(*buf, str, (size_t)len);
    return frame_and_send('%', buf, len);
}

char (*gdb_get_tx_buffer(void))[GDB_TXBUF_SZ]
{
    return &tx_buffer;
}

char *gdb_get_rx_buffer(void)
{
    return rx_buffer;
}

/* Helper for sending constant strings */
int gdb_send_rsp(int fd, const char *str, int len)
{
    char (*buf)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();

    /* Check bounds */
    if (len >= GDB_TXBUF_SZ - 4) return -1;

    /* Copy to buffer */
    memcpy(*buf, str, len);

    return gdb_build_send_rsp(fd, buf, len);
}

int gdb_rsp_stream_begin(gdb_rsp_stream_t *stream, int fd)
{
    if (!stream) return -1;
    stream->fd = fd;
    stream->checksum = 0;
    const char dollar = '$';
    return gdb_core_write(&dollar, 1);
}

static int gdb_rsp_stream_update_and_send(gdb_rsp_stream_t *stream, const char *data, size_t len)
{
    if (!stream || !data) return -1;
    for (size_t i = 0; i < len; i++) {
        stream->checksum = (stream->checksum + (unsigned char)data[i]) & 0xFF;
    }
    return gdb_core_write(data, len);
}

int gdb_rsp_stream_write_hex(gdb_rsp_stream_t *stream, const uint8_t *data, size_t len)
{
    if (!stream || !data) return -1;

    while (len > 0) {
        size_t chunk = len;
        size_t max_bytes = (GDB_TXBUF_SZ) / 2;
        if (chunk > max_bytes) {
            chunk = max_bytes;
        }

        char (*buf)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
        for (size_t i = 0; i < chunk; i++) {
            unsigned byte = data[i];
            (*buf)[i * 2]     = hex_table[byte >> 4];
            (*buf)[i * 2 + 1] = hex_table[byte & 0xF];
        }

        size_t ascii_len = chunk * 2;
        if (gdb_rsp_stream_update_and_send(stream, *buf, ascii_len) < 0) {
            return -1;
        }

        data += chunk;
        len  -= chunk;
    }

    return 0;
}

int gdb_rsp_stream_end(gdb_rsp_stream_t *stream)
{
    if (!stream) return -1;

    char trailer[3];
    trailer[0] = '#';
    trailer[1] = hex_table[(stream->checksum >> 4) & 0xF];
    trailer[2] = hex_table[stream->checksum & 0xF];

    if (gdb_core_write(trailer, sizeof(trailer)) < 0) {
        return -1;
    }

    return 0;
}

int gdb_send_memory_stream(int fd, const uint8_t *data, size_t len)
{
    gdb_rsp_stream_t stream;
    if (gdb_rsp_stream_begin(&stream, fd) < 0) {
        return -1;
    }

    if (gdb_rsp_stream_write_hex(&stream, data, len) < 0) {
        return -1;
    }

    if (gdb_rsp_stream_end(&stream) < 0) {
        return -1;
    }

    return 0;
}

int gdb_send_qxfer_response(int fd, const char *data, size_t total_len,
                            size_t off, size_t requested_len)
{
    if (off >= total_len) {
        return gdb_send_rsp(fd, "l", 1);
    }

    size_t remaining = total_len - off;
    size_t chunk = (requested_len > 0 && requested_len < remaining) ? requested_len : remaining;
    chunk = gdb_packet_size_limit_qxfer_chunk(chunk);
    if (chunk == 0U) {
        return gdb_send_rsp(fd, "", 0);
    }

    char (*tx)[GDB_TXBUF_SZ] = gdb_get_tx_buffer();
    (*tx)[0] = (chunk >= remaining) ? 'l' : 'm';
    memcpy(&(*tx)[1], data + off, chunk);
    return gdb_build_send_rsp(fd, tx, 1 + (int)chunk);
}

const char *gdb_error_message(gdb_error_code_t code)
{
    if ((unsigned)code >= GDB_ERROR_COUNT) {
        return "E00"; /* Generic error */
    }
    return gdb_error_strings[code];
}

int gdb_send_error_rsp(int fd, gdb_error_code_t code)
{
    const char *msg = gdb_error_message(code);
    return gdb_send_rsp(fd, msg, (int)strlen(msg));
}

void gdb_parse_qxfer_off_len(const char *pkt, size_t *off, size_t *len)
{
    /* For qXfer commands, find the double colon "::" after "read" */
    const char *p = strstr(pkt, "::");
    if (!p) {
        *off = 0;
        *len = 0;
        return;
    }

    /* Skip past the "::" */
    p += 2;

    /* Parse offset */
    *off = 0;
    while (*p && *p != ',') {
        int v = (*p <= '9') ? *p - '0' : (((*p) | 32) - 'a' + 10);
        *off = (*off << 4) | v;
        p++;
    }

    /* Parse length */
    if (*p == ',') {
        p++;
        *len = 0;
        while (*p && *p != '#') {
            int v = (*p <= '9') ? *p - '0' : (((*p) | 32) - 'a' + 10);
            *len = (*len << 4) | v;
            p++;
        }
    } else {
        *len = 0;
    }
}
