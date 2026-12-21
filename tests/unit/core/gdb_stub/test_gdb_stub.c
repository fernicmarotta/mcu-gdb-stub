#include "unity.h"
#include "gdb_stub.h"
#include "gdb_utils.h"
#include "gdb_protocol_halt.h"
#include "gdb_packet_parser.h"
#include "gdb_packet_size.h"
#include "gdb_features.h"
#include "gdb_threads.h"
#include "gdb_memory_policy.h"
#include "gdb_memory_map.h"
#include "gdb_arch_cortexm.h"
#include "gdb_tdesc_cortexm.h"
#include "mock_gdb_debugmon.h"
#include "debugmon_spy.h"
#include "link_spy.h"
#include "target_spy.h"
#include "kernel_spy.h"
#include "journal.h"
#include <stdio.h>
#include <string.h>

#define TEXT_SIZE        256U
#define HALTED_PC        0x08000200U
#define CURRENT_ID       0x24004000U
#define WORD_SIZE        4U
#define RAM_PATTERN      { 0xDE, 0xAD, 0xBE, 0xEF }
#define WRITE_OFFSET     16U
#define WRITTEN_BYTE_0   0xA5U
#define WRITTEN_BYTE_1   0x5AU

static void init_stub(const gdb_kernel_ops_t *kernel)
{
	gdb_stub_cfg_t cfg = {
		.link = link_spy_ops(),
		.target = target_spy_config(),
		.kernel = kernel,
	};

	TEST_ASSERT_EQUAL_INT(0, gdb_stub_init(&cfg));
}

static void given_packet_served(const char *payload)
{
	link_spy_arrange_packet(payload);
	gdb_stub_poll();
	link_spy_clear_output();
}

static void given_non_stop(void)
{
	given_packet_served("QNonStop:1");
}

void setUp(void)
{
	journal_reset();
	debugmon_spy_init();
	link_spy_init();
	target_spy_init();
	kernel_spy_init();
	gdb_set_noack_mode(0);
	gdb_threads_set_general_thread(0U);
	init_stub(NULL);
	given_packet_served("QNonStop:0");
}

void tearDown(void)
{
}

void test_GIVEN_no_link_WHEN_initialised_THEN_rejected(void)
{
	/* Arrange */
	gdb_stub_cfg_t cfg = { .target = target_spy_config() };

	/* Act */
	int result = gdb_stub_init(&cfg);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(-1, result);
}

void test_GIVEN_no_target_WHEN_initialised_THEN_rejected(void)
{
	/* Arrange */
	gdb_stub_cfg_t cfg = { .link = link_spy_ops() };

	/* Act */
	int result = gdb_stub_init(&cfg);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(-1, result);
}

void test_GIVEN_packet_WHEN_polled_THEN_acknowledged_and_answered(void)
{
	/* Arrange */
	link_spy_arrange_packet("qC");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_CHAR('+', link_spy_output()[0]);
	TEST_ASSERT_EQUAL_STRING("QC1", link_spy_last_payload());
}

void test_GIVEN_packet_split_across_reads_WHEN_rest_arrives_THEN_answered_once(void)
{
	/* Arrange */
	link_spy_arrange_bytes("$qC#");
	gdb_stub_poll();
	link_spy_arrange_bytes("b4");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("+$QC1#c5", link_spy_output());
}

void test_GIVEN_two_packets_in_one_read_WHEN_polled_THEN_both_answered(void)
{
	/* Arrange */
	link_spy_arrange_packet("qC");
	link_spy_arrange_packet("qfThreadInfo");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(link_spy_output(), "$QC1#"));
	TEST_ASSERT_NOT_NULL(strstr(link_spy_output(), "$m1#"));
}

void test_GIVEN_bad_checksum_WHEN_polled_THEN_rejected_with_nak(void)
{
	/* Arrange */
	link_spy_arrange_bytes("$qC#00");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("-", link_spy_output());
}

void test_GIVEN_no_ack_mode_WHEN_packet_polled_THEN_not_acknowledged(void)
{
	/* Arrange */
	given_packet_served("QStartNoAckMode");
	link_spy_arrange_packet("qC");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_CHAR('$', link_spy_output()[0]);
}

void test_GIVEN_mapped_ram_WHEN_memory_read_THEN_bytes_returned_in_hex(void)
{
	/* Arrange */
	const uint8_t pattern[WORD_SIZE] = RAM_PATTERN;
	char query[TEXT_SIZE];
	memcpy(target_spy_ram(), pattern, sizeof(pattern));
	snprintf(query, sizeof(query), "m%x,4", (unsigned)target_spy_ram_address(0U));
	link_spy_arrange_packet(query);

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("deadbeef", link_spy_last_payload());
}

void test_GIVEN_unmapped_address_WHEN_memory_read_THEN_access_error(void)
{
	/* Arrange */
	char query[TEXT_SIZE];
	snprintf(query, sizeof(query), "m%x,4", (unsigned)target_spy_ram_address(TARGET_SPY_RAM_SIZE));
	link_spy_arrange_packet(query);

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("E14", link_spy_last_payload());
}

void test_GIVEN_mapped_ram_WHEN_memory_written_THEN_bytes_stored(void)
{
	/* Arrange */
	char query[TEXT_SIZE];
	snprintf(query, sizeof(query), "M%x,2:a55a", (unsigned)target_spy_ram_address(WRITE_OFFSET));
	link_spy_arrange_packet(query);

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_HEX8(WRITTEN_BYTE_0, target_spy_ram()[WRITE_OFFSET]);
	TEST_ASSERT_EQUAL_HEX8(WRITTEN_BYTE_1, target_spy_ram()[WRITE_OFFSET + 1U]);
}

void test_GIVEN_running_target_polled_from_a_thread_WHEN_ctrl_c_received_THEN_halt_loop_can_still_reply(void)
{
	/* Arrange */
	debugmon_spy_arrange_entry(gdb_stub_poll);
	link_spy_arrange_bytes("\x03");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("S05", link_spy_last_payload());
}

void test_GIVEN_running_target_in_all_stop_WHEN_halt_reason_queried_THEN_halted_before_the_stop_reply(void)
{
	/* Arrange */
	debugmon_spy_arrange_entry(gdb_stub_poll);
	link_spy_arrange_packet("?");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_HALT));
	TEST_ASSERT_EQUAL_STRING("S05", link_spy_last_payload());
}

void test_GIVEN_running_target_in_non_stop_WHEN_halt_reason_queried_THEN_ok_and_left_running(void)
{
	/* Arrange */
	given_non_stop();
	link_spy_arrange_packet("?");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("OK", link_spy_last_payload());
	TEST_ASSERT_FALSE(journal_contains(EV_DEBUGMON_HALT));
}

void test_GIVEN_non_stop_WHEN_target_halts_THEN_stop_notification_sent(void)
{
	/* Arrange */
	given_non_stop();
	debugmon_spy_arrange_halted_at(HALTED_PC);
	gdb_halt_notify = 1;

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("Stop:S05", link_spy_last_notification());
}

void test_GIVEN_probe_attached_WHEN_halt_reason_queried_THEN_plain_stop_reply_without_halting(void)
{
	/* Arrange */
	debugmon_spy_arrange_probe_attached();
	link_spy_arrange_packet("?");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("S05", link_spy_last_payload());
	TEST_ASSERT_FALSE(journal_contains(EV_DEBUGMON_HALT));
}

void test_GIVEN_halted_target_with_kernel_WHEN_halt_reason_queried_THEN_current_thread_reported(void)
{
	/* Arrange */
	char expected[TEXT_SIZE];
	kernel_spy_arrange_thread(CURRENT_ID, "main", 0, GDB_THREAD_STATE_RUNNING);
	kernel_spy_arrange_current(CURRENT_ID);
	init_stub(kernel_spy_ops());
	debugmon_spy_arrange_halted_at(HALTED_PC);
	snprintf(expected, sizeof(expected), "T05thread:%x;", CURRENT_ID);
	link_spy_arrange_packet("?");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING(expected, link_spy_last_payload());
}

void test_GIVEN_halted_target_WHEN_register_written_THEN_acknowledged(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);
	link_spy_arrange_packet("P0=efbeadde");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("OK", link_spy_last_payload());
}

void test_GIVEN_running_target_WHEN_register_written_THEN_error(void)
{
	/* Arrange */
	link_spy_arrange_packet("P0=efbeadde");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("E01", link_spy_last_payload());
}

void test_GIVEN_halted_target_WHEN_registers_read_back_and_written_THEN_acknowledged(void)
{
	/* Arrange */
	char write_all[TEXT_SIZE * 2U];
	debugmon_spy_arrange_halted_at(HALTED_PC);
	link_spy_arrange_packet("g");
	gdb_stub_poll();
	snprintf(write_all, sizeof(write_all), "G%s", link_spy_last_payload());
	link_spy_clear_output();
	link_spy_arrange_packet(write_all);

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("OK", link_spy_last_payload());
}

void test_GIVEN_unknown_packet_WHEN_polled_THEN_empty_reply(void)
{
	/* Arrange */
	link_spy_arrange_packet("vMustReplyEmpty");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("", link_spy_last_payload());
}
