#include "unity.h"
#include "gdb_memory_policy.h"
#include "mock_gdb_core.h"
#include "core_spy.h"
#include "target_spy.h"

#define WORD_SIZE        4U
#define ACCESS_READ      0
#define ACCESS_WRITE     1
#define WRAPPING_ADDRESS 0xFFFFFFF0U
#define WRAPPING_LENGTH  0x20U

void setUp(void)
{
	core_spy_init();
	target_spy_init();
	core_spy_arrange_target(target_spy_config());
}

void tearDown(void)
{
}

void test_GIVEN_ram_region_WHEN_word_read_inside_THEN_allowed(void)
{
	/* Arrange */
	uint32_t address = target_spy_ram_address(0U);

	/* Act */
	int allowed = gdb_mem_allowed(address, WORD_SIZE, ACCESS_READ);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(1, allowed);
}

void test_GIVEN_ram_region_WHEN_word_written_inside_THEN_allowed(void)
{
	/* Arrange */
	uint32_t address = target_spy_ram_address(WORD_SIZE);

	/* Act */
	int allowed = gdb_mem_allowed(address, WORD_SIZE, ACCESS_WRITE);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(1, allowed);
}

void test_GIVEN_flash_region_WHEN_read_THEN_allowed(void)
{
	/* Arrange */
	uint32_t address = target_spy_flash_address(0U);

	/* Act */
	int allowed = gdb_mem_allowed(address, WORD_SIZE, ACCESS_READ);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(1, allowed);
}

void test_GIVEN_flash_region_WHEN_written_THEN_refused(void)
{
	/* Arrange */
	uint32_t address = target_spy_flash_address(0U);

	/* Act */
	int allowed = gdb_mem_allowed(address, WORD_SIZE, ACCESS_WRITE);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(0, allowed);
}

void test_GIVEN_ram_region_WHEN_access_crosses_its_end_THEN_refused(void)
{
	/* Arrange */
	uint32_t address = target_spy_ram_address(TARGET_SPY_RAM_SIZE - WORD_SIZE / 2U);

	/* Act */
	int allowed = gdb_mem_allowed(address, WORD_SIZE, ACCESS_READ);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(0, allowed);
}

void test_GIVEN_any_target_WHEN_range_wraps_the_address_space_THEN_refused(void)
{
	/* Arrange */

	/* Act */
	int allowed = gdb_mem_allowed(WRAPPING_ADDRESS, WRAPPING_LENGTH, ACCESS_READ);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(0, allowed);
}

void test_GIVEN_no_target_WHEN_read_THEN_refused(void)
{
	/* Arrange */
	core_spy_arrange_target(NULL);

	/* Act */
	int allowed = gdb_mem_allowed(target_spy_ram_address(0U), WORD_SIZE, ACCESS_READ);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(0, allowed);
}
