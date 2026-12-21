#include "kernel_spy.h"
#include <gdb_arch_cortexm.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
	uint32_t id;
	gdb_thread_info_t info;
	uint32_t regs[GDB_CORTEXM_NUM_REGS];
	bool has_regs;
} spy_thread_t;

typedef struct {
	spy_thread_t threads[KERNEL_SPY_MAX_THREADS];
	int count;
	uint32_t current;
} kernel_spy_state_t;

static kernel_spy_state_t state;

static int enumerate(uint32_t *ids, int max);
static int info(uint32_t id, gdb_thread_info_t *out);
static uint32_t current(void);
static int read_regs(uint32_t id, uint32_t *regs, size_t count);

static const gdb_kernel_ops_t ops = {
	.enumerate = enumerate,
	.info = info,
	.current = current,
	.read_regs = read_regs,
};

static spy_thread_t *find(uint32_t id)
{
	for (int i = 0; i < state.count; i++) {
		if (state.threads[i].id == id) {
			return &state.threads[i];
		}
	}
	return NULL;
}

static int enumerate(uint32_t *ids, int max)
{
	int n = (state.count < max) ? state.count : max;

	for (int i = 0; i < n; i++) {
		ids[i] = state.threads[i].id;
	}
	return n;
}

static int info(uint32_t id, gdb_thread_info_t *out)
{
	const spy_thread_t *thread = find(id);

	if (thread == NULL) {
		return -1;
	}
	*out = thread->info;
	return 0;
}

static uint32_t current(void)
{
	return state.current;
}

static int read_regs(uint32_t id, uint32_t *regs, size_t count)
{
	const spy_thread_t *thread = find(id);

	if (thread == NULL || !thread->has_regs || count < GDB_CORTEXM_NUM_REGS) {
		return -1;
	}
	memcpy(regs, thread->regs, sizeof(thread->regs));
	return 0;
}

const gdb_kernel_ops_t *kernel_spy_ops(void)
{
	return &ops;
}

void kernel_spy_init(void)
{
	memset(&state, 0, sizeof(state));
}

void kernel_spy_arrange_thread(uint32_t id, const char *name, int priority, gdb_thread_state_t thread_state)
{
	spy_thread_t *thread = &state.threads[state.count++];

	thread->id = id;
	thread->info = (gdb_thread_info_t){ name, priority, thread_state };
}

void kernel_spy_arrange_current(uint32_t id)
{
	state.current = id;
}

void kernel_spy_arrange_registers(uint32_t id, const uint32_t *regs, size_t count)
{
	spy_thread_t *thread = find(id);

	memcpy(thread->regs, regs, count * sizeof(uint32_t));
	thread->has_regs = true;
}
