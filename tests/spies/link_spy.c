#include "link_spy.h"
#include "rsp_text.h"
#include <string.h>

#define LINK_BUFFER_SIZE 16384U
#define PACKET_TEXT_SIZE 4096U

typedef struct {
	char rx[LINK_BUFFER_SIZE];
	size_t rx_length;
	size_t rx_read;
	char tx[LINK_BUFFER_SIZE];
	size_t tx_length;
	char payload[PACKET_TEXT_SIZE];
} link_spy_state_t;

static link_spy_state_t state;

static int poll_rx(void *buf, size_t max);
static int transmit(const void *buf, size_t len);

static const gdb_link_ops_t ops = {
	.poll_rx = poll_rx,
	.tx = transmit,
};

static int poll_rx(void *buf, size_t max)
{
	size_t available = state.rx_length - state.rx_read;
	size_t count = (available < max) ? available : max;

	memcpy(buf, state.rx + state.rx_read, count);
	state.rx_read += count;
	return (int)count;
}

static int transmit(const void *buf, size_t len)
{
	if (state.tx_length + len >= LINK_BUFFER_SIZE) {
		return -1;
	}
	memcpy(state.tx + state.tx_length, buf, len);
	state.tx_length += len;
	state.tx[state.tx_length] = '\0';
	return (int)len;
}

const gdb_link_ops_t *link_spy_ops(void)
{
	return &ops;
}

void link_spy_init(void)
{
	memset(&state, 0, sizeof(state));
}

void link_spy_arrange_bytes(const char *bytes)
{
	size_t length = strlen(bytes);

	memcpy(state.rx + state.rx_length, bytes, length);
	state.rx_length += length;
}

void link_spy_arrange_packet(const char *payload)
{
	char packet[PACKET_TEXT_SIZE];

	rsp_text_frame(payload, packet, sizeof(packet));
	link_spy_arrange_bytes(packet);
}

void link_spy_clear_output(void)
{
	state.tx_length = 0;
	state.tx[0] = '\0';
}

const char *link_spy_output(void)
{
	return state.tx;
}

const char *link_spy_last_payload(void)
{
	return rsp_text_last_payload(state.tx, '$', state.payload, sizeof(state.payload));
}

const char *link_spy_last_notification(void)
{
	return rsp_text_last_payload(state.tx, '%', state.payload, sizeof(state.payload));
}
