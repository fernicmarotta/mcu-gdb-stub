#ifndef MEMORY_SPY_H
#define MEMORY_SPY_H

#include "mock_gdb_memory_policy.h"
#include <stdint.h>

void memory_spy_init(void);
void memory_spy_arrange_readable(const void *base, size_t size);

#endif
