#ifndef GDB_UTILS_H
#define GDB_UTILS_H

#include <gdb_stub_config.h>
#include <stddef.h>
#include <stdint.h>

void gdb_parse_off_len(const char *pkt, size_t *off, size_t *len);
void gdb_parse_qxfer_off_len(const char *pkt, size_t *off, size_t *len);
void gdb_hex_to_ascii(const uint8_t *in, size_t n, char *out);
void gdb_ascii_to_hex(const char *in, size_t n, uint8_t *out);
int gdb_ascii_to_hex_checked(const char *in, size_t n, uint8_t *out);
void gdb_u32_to_hex_le(char *dst, uint32_t val);
void gdb_u32_to_hex_be(char *dst, uint32_t val);
int gdb_hex_decode_inplace(char *s, int n_hex);
int gdb_hex_digit(char c);

/* Build and send GDB response packet - builds directly in provided buffer */
int gdb_build_send_rsp(int fd, char (*buf)[GDB_TXBUF_SZ], int payload_len);

/* Get pointer to TX buffer with size guarantee */
char (*gdb_get_tx_buffer(void))[GDB_TXBUF_SZ];

/* Get pointer to shared RX buffer */
char *gdb_get_rx_buffer(void);

/* Helper to send constant strings */
int gdb_send_rsp(int fd, const char *str, int len);

/* Non-stop asynchronous notification ("%Stop:...") */
int gdb_send_notification(const char *str, int len);

typedef struct {
    int fd;
    int checksum;
} gdb_rsp_stream_t;

typedef enum {
    GDB_ERROR_E01 = 0,
    GDB_ERROR_E14,
    GDB_ERROR_COUNT
} gdb_error_code_t;

int gdb_rsp_stream_begin(gdb_rsp_stream_t *stream, int fd);
int gdb_rsp_stream_write_hex(gdb_rsp_stream_t *stream, const uint8_t *data, size_t len);
int gdb_rsp_stream_end(gdb_rsp_stream_t *stream);
int gdb_send_memory_stream(int fd, const uint8_t *data, size_t len);
int gdb_send_qxfer_response(int fd, const char *data, size_t total_len,
                            size_t off, size_t requested_len);

const char *gdb_error_message(gdb_error_code_t code);
int gdb_send_error_rsp(int fd, gdb_error_code_t code);

#endif
