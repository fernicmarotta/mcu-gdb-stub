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
#include "link_spy.h"
#include "target_spy.h"

void setUp(void)
{
	link_spy_init();
	target_spy_init();
	gdb_set_noack_mode(0);
	gdb_stub_cfg_t cfg = { .link = link_spy_ops(), .target = target_spy_config() };
	TEST_ASSERT_EQUAL_INT(0, gdb_stub_init(&cfg));
}

void tearDown(void)
{
}

void test_GIVEN_no_debug_monitor_WHEN_halt_reason_queried_THEN_plain_stop_reply(void)
{
	/* Arrange */
	link_spy_arrange_packet("?");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("S05", link_spy_last_payload());
}

void test_GIVEN_no_debug_monitor_WHEN_step_requested_THEN_unsupported(void)
{
	/* Arrange */
	link_spy_arrange_packet("s");

	/* Act */
	gdb_stub_poll();

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("", link_spy_last_payload());
}
