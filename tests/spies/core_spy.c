#include "core_spy.h"
#include "journal.h"
#include "rsp_text.h"
#include <string.h>

#define OUTPUT_SIZE       16384U
#define PACKET_TEXT_SIZE  4096U
#define STOP_REPLY_PACKET "$S05#b8"

typedef struct {
	const gdb_kernel_ops_t *kernel;
	const gdb_target_config_t *target;
	bool non_stop;
	char output[OUTPUT_SIZE];
	size_t output_length;
	char payload[PACKET_TEXT_SIZE];
} core_spy_state_t;

static core_spy_state_t state;

static int fake_write(const void *buf, size_t len, int num_calls)
{
	(void)num_calls;
	if (state.output_length + len >= OUTPUT_SIZE) {
		return -1;
	}
	memcpy(state.output + state.output_length, buf, len);
	state.output_length += len;
	state.output[state.output_length] = '\0';
	return (int)len;
}

static const gdb_kernel_ops_t *fake_kernel(int num_calls)
{
	(void)num_calls;
	return state.kernel;
}

static const gdb_target_config_t *fake_target(int num_calls)
{
	(void)num_calls;
	return state.target;
}

static bool fake_non_stop(int num_calls)
{
	(void)num_calls;
	return state.non_stop;
}

static void fake_set_non_stop(bool enable, int num_calls)
{
	(void)num_calls;
	state.non_stop = enable;
}

static void fake_request_halt(bool reply_owed, int num_calls)
{
	(void)num_calls;
	journal_record(EV_HALT_REQUESTED, reply_owed ? 1U : 0U);
}

static void fake_flush(int num_calls)
{
	(void)num_calls;
	journal_record(EV_LINK_FLUSH, 0U);
}

static int fake_send_stop_reply(int fd, int num_calls)
{
	(void)fd;
	return fake_write(STOP_REPLY_PACKET, strlen(STOP_REPLY_PACKET), num_calls);
}

void core_spy_init(void)
{
	memset(&state, 0, sizeof(state));
	gdb_core_write_Stub(fake_write);
	gdb_core_kernel_Stub(fake_kernel);
	gdb_core_target_Stub(fake_target);
	gdb_core_non_stop_Stub(fake_non_stop);
	gdb_core_set_non_stop_Stub(fake_set_non_stop);
	gdb_core_request_halt_Stub(fake_request_halt);
	gdb_core_flush_Stub(fake_flush);
	gdb_core_send_stop_reply_Stub(fake_send_stop_reply);
	gdb_core_now_ms_IgnoreAndReturn(0U);
	gdb_core_halt_idle_Ignore();
	gdb_core_on_resume_Ignore();
}

void core_spy_arrange_kernel(const gdb_kernel_ops_t *kernel)
{
	state.kernel = kernel;
}

void core_spy_arrange_target(const gdb_target_config_t *target)
{
	state.target = target;
}

void core_spy_arrange_non_stop(bool enable)
{
	state.non_stop = enable;
}

bool core_spy_non_stop(void)
{
	return state.non_stop;
}

const char *core_spy_output(void)
{
	return state.output;
}

const char *core_spy_last_payload(void)
{
	return rsp_text_last_payload(state.output, '$', state.payload, sizeof(state.payload));
}
