#include "unity.h"
#include "gdb_memory_map.h"
#include "gdb_utils.h"
#include "gdb_packet_size.h"
#include "mock_gdb_core.h"
#include "core_spy.h"
#include "target_spy.h"
#include <stdio.h>
#include <string.h>

#define RSP_FD          0
#define WHOLE_MAP       0xFFFU
#define FIRST_CHUNK     16U
#define MAP_TEXT_SIZE   160U

void setUp(void)
{
	core_spy_init();
	target_spy_init();
	core_spy_arrange_target(target_spy_config());
}

void tearDown(void)
{
}

void test_GIVEN_flash_region_WHEN_map_requested_THEN_listed_with_its_block_size(void)
{
	/* Arrange */
	char expected[MAP_TEXT_SIZE];
	snprintf(expected, sizeof(expected),
		 "<memory type=\"flash\" start=\"0x%08x\" length=\"0x%08x\"><property name=\"blocksize\">0x400</property></memory>",
		 (unsigned)target_spy_flash_address(0U), TARGET_SPY_FLASH_SIZE);

	/* Act */
	gdb_target_send_memory_map(RSP_FD, 0U, WHOLE_MAP);

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), expected));
}

void test_GIVEN_ram_region_WHEN_map_requested_THEN_listed_as_ram(void)
{
	/* Arrange */
	char expected[MAP_TEXT_SIZE];
	snprintf(expected, sizeof(expected), "<memory type=\"ram\" start=\"0x%08x\" length=\"0x%08x\"/>",
		 (unsigned)target_spy_ram_address(0U), TARGET_SPY_RAM_SIZE);

	/* Act */
	gdb_target_send_memory_map(RSP_FD, 0U, WHOLE_MAP);

	/* Assert */
	TEST_ASSERT_NOT_NULL(strstr(core_spy_last_payload(), expected));
}

void test_GIVEN_short_read_WHEN_first_chunk_requested_THEN_more_data_marked(void)
{
	/* Arrange */

	/* Act */
	gdb_target_send_memory_map(RSP_FD, 0U, FIRST_CHUNK);

	/* Assert */
	TEST_ASSERT_EQUAL_CHAR('m', core_spy_last_payload()[0]);
}

void test_GIVEN_no_target_WHEN_map_requested_THEN_error_reply(void)
{
	/* Arrange */
	core_spy_arrange_target(NULL);

	/* Act */
	gdb_target_send_memory_map(RSP_FD, 0U, WHOLE_MAP);

	/* Assert */
	TEST_ASSERT_EQUAL_STRING("E01", core_spy_last_payload());
}
