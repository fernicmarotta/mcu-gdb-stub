#include "memory_spy.h"
#include <stdbool.h>

typedef struct {
	uint32_t base;
	uint32_t size;
} memory_spy_state_t;

static memory_spy_state_t state;

static int fake_mem_allowed(uint32_t addr, size_t len, int write, int num_calls)
{
	(void)write;
	(void)num_calls;
	bool inside = addr >= state.base && (uint64_t)addr + len <= (uint64_t)state.base + state.size;

	return inside ? 1 : 0;
}

void memory_spy_init(void)
{
	state.base = 0U;
	state.size = 0U;
	gdb_mem_allowed_Stub(fake_mem_allowed);
}

void memory_spy_arrange_readable(const void *base, size_t size)
{
	state.base = (uint32_t)(uintptr_t)base;
	state.size = (uint32_t)size;
}
