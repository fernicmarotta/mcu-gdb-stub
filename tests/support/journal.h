#ifndef JOURNAL_H
#define JOURNAL_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
	EV_HALT_REQUESTED,
	EV_DEBUGMON_HALT,
	EV_DEBUGMON_RESUME,
	EV_DEBUGMON_STEP,
	EV_LINK_FLUSH,
	EV_SYSTEM_RESET,
} journal_event_t;

void journal_reset(void);
void journal_record(journal_event_t event, uint32_t argument);
bool journal_contains(journal_event_t event);
uint32_t journal_argument_of(journal_event_t event);
void journal_assert_before(journal_event_t first, journal_event_t second);

#endif
