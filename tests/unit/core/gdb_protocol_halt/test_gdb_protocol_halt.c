#include "unity.h"
#include "gdb_protocol_halt.h"
#include "gdb_utils.h"
#include "gdb_packet_parser.h"
#include "gdb_packet_size.h"
#include "gdb_features.h"
#include "gdb_threads.h"
#include "gdb_memory_map.h"
#include "mock_gdb_core.h"
#include "mock_gdb_debugmon.h"
#include "mock_gdb_arch.h"
#include "core_spy.h"
#include "debugmon_spy.h"
#include "arch_spy.h"
#include "journal.h"
#include "rsp_text.h"
#include <string.h>

#define RSP_FD          0
#define PACKET_SIZE     256U
#define TEXT_SIZE       128U
#define HALTED_PC       0x08000200U
#define REPLY_OWED      1U
#define NO_REPLY_OWED   0U

static char packet[PACKET_SIZE];

static int handle(const char *payload)
{
	rsp_text_frame(payload, packet, sizeof(packet));
	return gdb_handle_packet_halt(RSP_FD, packet, (int)strlen(packet));
}

void setUp(void)
{
	journal_reset();
	core_spy_init();
	debugmon_spy_init();
	arch_spy_init();
	gdb_set_noack_mode(0);
}

void tearDown(void)
{
}

void test_GIVEN_debug_monitor_WHEN_features_queried_THEN_non_stop_advertised(void)
{
	/* Arrange */

	/* Act */
	handle("qSupported");

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), "QNonStop+"));
}

void test_GIVEN_all_stop_WHEN_non_stop_enabled_THEN_mode_switched_and_acknowledged(void)
{
	/* Arrange */

	/* Act */
	handle("QNonStop:1");

	/* Assert */
	TEST_ASSERT_TRUE(core_spy_non_stop());
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_non_stop_WHEN_non_stop_disabled_THEN_back_to_all_stop(void)
{
	/* Arrange */
	core_spy_arrange_non_stop(true);

	/* Act */
	handle("QNonStop:0");

	/* Assert */
	TEST_ASSERT_FALSE(core_spy_non_stop());
}

void test_GIVEN_reported_stop_WHEN_more_stops_asked_THEN_none_pending(void)
{
	/* Arrange */
	core_spy_arrange_non_stop(true);

	/* Act */
	handle("vStopped");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_running_target_WHEN_interrupted_with_vctrlc_THEN_halt_requested_without_owing_a_reply(void)
{
	/* Arrange */

	/* Act */
	handle("vCtrlC");

	/* Assert */
	TEST_ASSERT_EQUAL_UINT32(NO_REPLY_OWED, journal_argument_of(EV_HALT_REQUESTED));
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_running_target_in_non_stop_WHEN_threads_stopped_THEN_halt_requested(void)
{
	/* Arrange */
	core_spy_arrange_non_stop(true);

	/* Act */
	handle("vCont;t");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_HALT_REQUESTED));
}

void test_GIVEN_halted_target_in_all_stop_WHEN_continued_THEN_resumed_without_reply(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("vCont;c");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_RESUME));
	TEST_ASSERT_EQUAL_STRING("", core_spy_output());
}

void test_GIVEN_halted_target_in_non_stop_WHEN_continued_THEN_resumed_and_acknowledged(void)
{
	/* Arrange */
	core_spy_arrange_non_stop(true);
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("vCont;c");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_RESUME));
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_halted_target_WHEN_single_stepped_THEN_one_step_requested(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("s");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_STEP));
}

void test_GIVEN_running_target_in_all_stop_WHEN_attached_THEN_halt_requested_owing_the_stop_reply(void)
{
	/* Arrange */

	/* Act */
	handle("vAttach;1");

	/* Assert */
	TEST_ASSERT_EQUAL_UINT32(REPLY_OWED, journal_argument_of(EV_HALT_REQUESTED));
}

void test_GIVEN_running_target_in_non_stop_WHEN_attached_THEN_acknowledged_and_left_running(void)
{
	/* Arrange */
	core_spy_arrange_non_stop(true);

	/* Act */
	handle("vAttach;1");

	/* Assert */
	TEST_ASSERT_FALSE(journal_contains(EV_HALT_REQUESTED));
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_halted_target_WHEN_attached_THEN_stop_reply_sent(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("vAttach;1");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("S05", core_spy_last_payload());
}

void test_GIVEN_halted_target_WHEN_killed_THEN_resumed_so_the_board_keeps_running(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("k");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_RESUME));
}

void test_GIVEN_halted_target_WHEN_detached_THEN_resumed_and_acknowledged(void)
{
	/* Arrange */
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	handle("D");

	/* Assert */
	TEST_ASSERT_TRUE(journal_contains(EV_DEBUGMON_RESUME));
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_monitor_reset_WHEN_requested_THEN_reply_flushed_before_reset_so_gdb_gets_it(void)
{
	/* Arrange */

	/* Act */
	handle("qRcmd,7265736574");

	/* Assert */
	journal_assert_before(EV_LINK_FLUSH, EV_SYSTEM_RESET);
}

void test_GIVEN_no_kernel_WHEN_monitor_stats_requested_THEN_single_thread_reported(void)
{
	/* Arrange */
	char text[TEXT_SIZE] = "";
	const char *hex;

	/* Act */
	handle("qRcmd,7374617473");

	/* Assert */
	hex = core_spy_last_payload();
	gdb_ascii_to_hex(hex, strlen(hex), (uint8_t *)text);
	TEST_ASSERT_NOT_NULL(strstr(text, "threads=1"));
}

void test_GIVEN_unknown_monitor_command_WHEN_requested_THEN_empty_reply(void)
{
	/* Arrange */

	/* Act */
	handle("qRcmd,6e6f7065");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("", core_spy_last_payload());
}

void test_GIVEN_debug_monitor_WHEN_vcont_actions_queried_THEN_continue_step_and_stop_listed(void)
{
	/* Arrange */

	/* Act */
	handle("vCont?");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("vCont;c;s;t;C;S", core_spy_last_payload());
}
