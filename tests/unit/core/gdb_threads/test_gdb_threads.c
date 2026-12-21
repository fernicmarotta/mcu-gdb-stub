#include "unity.h"
#include "gdb_threads.h"
#include "gdb_utils.h"
#include "gdb_packet_size.h"
#include "mock_gdb_core.h"
#include "core_spy.h"
#include "kernel_spy.h"
#include "rsp_text.h"
#include <stdio.h>
#include <string.h>

#define RSP_FD          0
#define PACKET_SIZE     128U
#define TEXT_SIZE       128U
#define MAIN_ID         0x24001000U
#define NET_ID          0x24002000U
#define UNKNOWN_ID      0x1234U
#define MAIN_PRIORITY   24
#define NET_PRIORITY    8
#define NO_THREAD       0U

static char packet[PACKET_SIZE];

static int handle(const char *payload)
{
	rsp_text_frame(payload, packet, sizeof(packet));
	return gdb_threads_handle_packet(RSP_FD, packet, (int)strlen(packet));
}

static const char *decoded_reply(char *text, size_t size)
{
	const char *hex = core_spy_last_payload();
	size_t length = strlen(hex) / 2U;

	TEST_ASSERT_TRUE(length < size);
	gdb_ascii_to_hex(hex, length * 2U, (uint8_t *)text);
	text[length] = '\0';
	return text;
}

static void given_two_threads(void)
{
	kernel_spy_arrange_thread(MAIN_ID, "main", MAIN_PRIORITY, GDB_THREAD_STATE_RUNNING);
	kernel_spy_arrange_thread(NET_ID, "net<rx>&\"q\"", NET_PRIORITY, GDB_THREAD_STATE_BLOCKED);
	kernel_spy_arrange_current(MAIN_ID);
	core_spy_arrange_kernel(kernel_spy_ops());
}

void setUp(void)
{
	core_spy_init();
	kernel_spy_init();
	gdb_threads_set_general_thread(NO_THREAD);
}

void tearDown(void)
{
}

void test_GIVEN_no_kernel_WHEN_thread_list_requested_THEN_single_thread_reported(void)
{
	/* Arrange */

	/* Act */
	handle("qfThreadInfo");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("m1", core_spy_last_payload());
}

void test_GIVEN_no_kernel_WHEN_current_thread_queried_THEN_thread_one(void)
{
	/* Arrange */

	/* Act */
	handle("qC");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("QC1", core_spy_last_payload());
}

void test_GIVEN_two_threads_WHEN_thread_list_requested_THEN_both_ids_reported(void)
{
	/* Arrange */
	char expected[TEXT_SIZE];
	given_two_threads();
	snprintf(expected, sizeof(expected), "m%x,%x", MAIN_ID, NET_ID);

	/* Act */
	handle("qfThreadInfo");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING(expected, core_spy_last_payload());
}

void test_GIVEN_two_threads_WHEN_list_continued_THEN_end_of_list(void)
{
	/* Arrange */
	given_two_threads();

	/* Act */
	handle("qsThreadInfo");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("l", core_spy_last_payload());
}

void test_GIVEN_two_threads_WHEN_current_thread_queried_THEN_running_thread_reported(void)
{
	/* Arrange */
	char expected[TEXT_SIZE];
	given_two_threads();
	snprintf(expected, sizeof(expected), "QC%x", MAIN_ID);

	/* Act */
	handle("qC");

	/* Assert */
	TEST_ASSERT_EQUAL_STRING(expected, core_spy_last_payload());
}

void test_GIVEN_known_thread_WHEN_alive_queried_THEN_ok(void)
{
	/* Arrange */
	char query[TEXT_SIZE];
	given_two_threads();
	snprintf(query, sizeof(query), "T%x", NET_ID);

	/* Act */
	handle(query);

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("OK", core_spy_last_payload());
}

void test_GIVEN_unknown_thread_WHEN_alive_queried_THEN_error(void)
{
	/* Arrange */
	char query[TEXT_SIZE];
	given_two_threads();
	snprintf(query, sizeof(query), "T%x", UNKNOWN_ID);

	/* Act */
	handle(query);

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("E01", core_spy_last_payload());
}

void test_GIVEN_thread_name_with_xml_characters_WHEN_thread_xml_requested_THEN_name_escaped(void)
{
	/* Arrange */
	given_two_threads();

	/* Act */
	handle("qXfer:threads:read::0,fff");

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), "name=\"net&lt;rx&gt;&amp;&quot;q&quot;\""));
}

void test_GIVEN_two_threads_WHEN_thread_xml_requested_THEN_states_and_priorities_listed(void)
{
	/* Arrange */
	given_two_threads();

	/* Act */
	handle("qXfer:threads:read::0,fff");

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), ">running prio=24</thread>"));
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), ">blocked prio=8</thread>"));
}

void test_GIVEN_blocked_thread_WHEN_extra_info_requested_THEN_state_and_priority_in_hex(void)
{
	/* Arrange */
	char query[TEXT_SIZE];
	char text[TEXT_SIZE];
	given_two_threads();
	snprintf(query, sizeof(query), "qThreadExtraInfo,%x", NET_ID);

	/* Act */
	handle(query);

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("blocked prio=8", decoded_reply(text, sizeof(text)));
}

void test_GIVEN_no_thread_selected_WHEN_general_thread_asked_THEN_current_thread(void)
{
	/* Arrange */
	given_two_threads();

	/* Act */
	uint32_t thread = gdb_threads_get_general_thread();

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(MAIN_ID, thread);
}

void test_GIVEN_kernel_WHEN_features_listed_THEN_thread_xml_advertised(void)
{
	/* Arrange */
	char features[TEXT_SIZE] = "";
	given_two_threads();

	/* Act */
	gdb_threads_add_features(features, sizeof(features), 0);

	/* Assert */
	TEST_ASSERT_EQUAL_STRING(";qXfer:threads:read+", features);
}
