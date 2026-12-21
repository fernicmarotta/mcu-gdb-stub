#ifndef DEBUGMON_SPY_H
#define DEBUGMON_SPY_H

#include "mock_gdb_debugmon.h"
#include <stdint.h>

void debugmon_spy_init(void);
void debugmon_spy_arrange_halted_at(uint32_t pc);
void debugmon_spy_arrange_probe_attached(void);
/* Halt requests enter DebugMonitor at once and run its halt loop body once */
void debugmon_spy_arrange_entry(void (*halt_loop_body)(void));

#endif
