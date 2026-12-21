#include "journal.h"
#include "unity.h"
#include <stddef.h>

#define JOURNAL_CAPACITY  32
#define JOURNAL_NOT_FOUND (-1)

typedef struct {
	journal_event_t event;
	uint32_t argument;
} journal_entry_t;

static journal_entry_t journal[JOURNAL_CAPACITY];
static size_t journal_length;

static int journal_index_of(journal_event_t event)
{
	for (size_t i = 0; i < journal_length; i++) {
		if (journal[i].event == event) {
			return (int)i;
		}
	}
	return JOURNAL_NOT_FOUND;
}

void journal_reset(void)
{
	journal_length = 0;
}

void journal_record(journal_event_t event, uint32_t argument)
{
	TEST_ASSERT_TRUE_MESSAGE(journal_length < JOURNAL_CAPACITY, "journal full");
	journal[journal_length].event = event;
	journal[journal_length].argument = argument;
	journal_length++;
}

bool journal_contains(journal_event_t event)
{
	return journal_index_of(event) != JOURNAL_NOT_FOUND;
}

uint32_t journal_argument_of(journal_event_t event)
{
	const int index = journal_index_of(event);

	TEST_ASSERT_NOT_EQUAL(JOURNAL_NOT_FOUND, index);
	return journal[index].argument;
}

void journal_assert_before(journal_event_t first, journal_event_t second)
{
	const int first_index = journal_index_of(first);
	const int second_index = journal_index_of(second);

	TEST_ASSERT_NOT_EQUAL(JOURNAL_NOT_FOUND, first_index);
	TEST_ASSERT_NOT_EQUAL(JOURNAL_NOT_FOUND, second_index);
	TEST_ASSERT_TRUE(first_index < second_index);
}
